// SPDX-License-Identifier: GPL-2.0-or-later
//
// The ZEN1 config bridge over BLE, as a GATT service.
//
// Same protocol as the USB-serial bridge, same handlers, same framing -- only
// the carrier differs. See zen_config_bridge.h for the seam; everything that
// decides what a command means lives in zen_config_serial_bridge.c and is
// shared.
//
// Why this is worth having at all: the browser can reach it. A keyboard that
// is already paired as a HID device can carry this service on the very same
// connection, so someone can type on the keyboard while the Configurator is
// editing it -- verified on macOS with Chrome before any of this was written.
//
// Two things about the shape of the code are not free choices:
//
//   - The GATT write callback does not handle the command. It copies bytes
//     into a ring buffer and returns. Handling has to happen somewhere else
//     because a handler may block on a settings write and then wait for an
//     indication to be confirmed, and waiting for a Bluetooth event on the
//     Bluetooth RX thread deadlocks it.
//   - Responses go out as a series of indications, each confirmed before the
//     next is sent. A keymap response is far larger than any ATT MTU, and an
//     indication is one-at-a-time by definition.
//
// The host reassembles by reading the ZEN1 length header, exactly as it does
// over the serial port. The chunking is invisible above this file.

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/ring_buffer.h>
#include <zephyr/sys/util.h>

#include "zen_config_bridge.h"

LOG_MODULE_REGISTER(zen_config_gatt_bridge, CONFIG_ZMK_LOG_LEVEL);

/* Generated for ZEN. Deliberately not ZMK Studio's pair: this speaks ZEN1,
 * not Studio's RPC, and a host that found Studio's UUID here would be lied
 * to about what it had found. The low 96 bits are shared between the two so
 * they read as one family, with the first word numbering them. */
#define ZEN_CONFIG_BT_SERVICE_UUID                                                                \
    BT_UUID_128_ENCODE(0x00000000, 0x55a1, 0x42d7, 0x82b0, 0x5415b1f58764)
#define ZEN_CONFIG_BT_RPC_CHRC_UUID                                                               \
    BT_UUID_128_ENCODE(0x00000001, 0x55a1, 0x42d7, 0x82b0, 0x5415b1f58764)

static const struct bt_uuid_128 zen_config_svc_uuid = BT_UUID_INIT_128(ZEN_CONFIG_BT_SERVICE_UUID);
static const struct bt_uuid_128 zen_config_chrc_uuid =
    BT_UUID_INIT_128(ZEN_CONFIG_BT_RPC_CHRC_UUID);

/* Sized for several requests in flight rather than one: the writes that carry
 * a single request can land back-to-back, and dropping half of one leaves the
 * parser to resynchronise on the magic, which costs a round trip. */
RING_BUF_DECLARE(gatt_rx_ring, 256);
static K_SEM_DEFINE(gatt_rx_ready, 0, 1);

static struct zen_config_rx gatt_rx;

/* The connection the current conversation is with. Written on the Bluetooth
 * RX thread, read on the bridge thread; a pointer write is single-instruction
 * on this architecture, and a stale read can only cost one dropped response,
 * never a wrong destination -- the reference below keeps the object alive
 * either way. */
static struct bt_conn *rpc_conn;

static void rpc_conn_set(struct bt_conn *conn) {
    struct bt_conn *old = rpc_conn;

    if (old == conn) {
        return;
    }

    rpc_conn = conn ? bt_conn_ref(conn) : NULL;

    if (old) {
        bt_conn_unref(old);
    }
}

/* --- receive -------------------------------------------------------------- */

/* Defined with the rest of the advertising window further down; the write
 * callback needs it as soon as a host arrives. */
static void stop_window_advertising(void);

static ssize_t zen_config_gatt_write(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                                     const void *buf, uint16_t len, uint16_t offset,
                                     uint8_t flags) {
    ARG_UNUSED(attr);
    ARG_UNUSED(flags);

    if (offset != 0) {
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
    }

    rpc_conn_set(conn);

    /* Someone arrived, so stop inviting. The window's timer stays armed only
     * to re-lock if this host never writes again; the unlock itself now ends
     * with the link, in on_disconnected(). */
    stop_window_advertising();

    uint32_t put = ring_buf_put(&gatt_rx_ring, buf, len);
    if (put < len) {
        /* The bridge thread is behind. Resynchronising costs a round trip,
         * which is cheaper than silently answering a frame that lost its
         * middle. */
        LOG_WRN("Config GATT ring full, dropped %u bytes", (unsigned)(len - put));
    }

    k_sem_give(&gatt_rx_ready);

    return len;
}

static void zen_config_ccc_changed(const struct bt_gatt_attr *attr, uint16_t value) {
    ARG_UNUSED(attr);
    LOG_DBG("Config GATT indications %s", value == BT_GATT_CCC_INDICATE ? "on" : "off");
}

BT_GATT_SERVICE_DEFINE(zen_config_gatt_svc, BT_GATT_PRIMARY_SERVICE(&zen_config_svc_uuid),
                       BT_GATT_CHARACTERISTIC(&zen_config_chrc_uuid.uuid,
                                              BT_GATT_CHRC_WRITE | BT_GATT_CHRC_INDICATE,
                                              BT_GATT_PERM_WRITE_ENCRYPT, NULL,
                                              zen_config_gatt_write, NULL),
                       BT_GATT_CCC(zen_config_ccc_changed,
                                   BT_GATT_PERM_READ_ENCRYPT | BT_GATT_PERM_WRITE_ENCRYPT));

/* --- send ----------------------------------------------------------------- */

static K_SEM_DEFINE(indicate_done, 0, 1);
static struct bt_gatt_indicate_params indicate_params;

static void indicate_cb(struct bt_conn *conn, struct bt_gatt_indicate_params *params,
                        uint8_t err) {
    ARG_UNUSED(conn);
    ARG_UNUSED(params);

    if (err) {
        LOG_WRN("Config GATT indication failed: %u", err);
    }

    k_sem_give(&indicate_done);
}

static void gatt_send(const uint8_t *frame, size_t len) {
    struct bt_conn *conn = rpc_conn;

    if (!conn) {
        return;
    }

    /* Three bytes of the MTU are the ATT opcode and handle. Below the point
     * where that leaves anything worth sending, fall back to the smallest
     * payload every link is required to carry. */
    uint16_t mtu = bt_gatt_get_mtu(conn);
    size_t chunk = (mtu > 3u + 1u) ? (size_t)(mtu - 3u) : 20u;

    for (size_t offset = 0; offset < len; offset += chunk) {
        size_t n = MIN(chunk, len - offset);

        indicate_params.attr = &zen_config_gatt_svc.attrs[1];
        indicate_params.func = indicate_cb;
        indicate_params.destroy = NULL;
        indicate_params.data = frame + offset;
        indicate_params.len = n;

        k_sem_reset(&indicate_done);

        int err = bt_gatt_indicate(conn, &indicate_params);
        if (err) {
            LOG_WRN("Config GATT indicate returned %d, dropping the rest", err);
            return;
        }

        /* A confirmation that never comes must not wedge the bridge thread
         * for good: the USB carrier shares it. */
        if (k_sem_take(&indicate_done, K_SECONDS(2)) != 0) {
            LOG_WRN("Config GATT indication was not confirmed, dropping the rest");
            return;
        }
    }
}

/* Locked until someone presses the unlock key on the keyboard. Nothing about
 * being connected over BLE says the person asking is anywhere near it. */
static const struct zen_config_transport gatt_transport = {.send = gatt_send,
                                                           .requires_unlock = true};

/* --- the advertising window ----------------------------------------------- */

/* Why a keyboard in daily use has to be made findable on purpose.
 *
 * ZMK advertises only while the selected profile is open or disconnected
 * (update_advertising() in zmk/app/src/ble.c). A keyboard someone is typing
 * on is therefore silent, and a browser's device chooser has nothing to
 * scan. It will happily list the same keyboard from the OS pairing record,
 * but Chrome on macOS refuses to open GATT to an entry that came from there
 * -- "NetworkError / Unsupported device." -- so being listed is not enough.
 * It has to be discovered as a live LE peripheral, which means advertising.
 *
 * So the unlock key does two things at once, and they are the same thing
 * seen from two sides: it says "I am standing at this keyboard", which both
 * permits writes and makes the keyboard findable for as long as that claim
 * is fresh. */

/* ZMK's own advertisement, minus the appearance. Battery and HID are the
 * 16-bit UUIDs a browser can filter on; the config service's 128-bit UUID
 * would not leave room for the name. */
static const struct bt_data zen_config_adv[] = {
    BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
    BT_DATA_BYTES(BT_DATA_UUID16_SOME, 0x12, 0x18, /* HID */
                  0x0f, 0x18                       /* Battery */
                  ),
};

/* ZMK's, so the keyboard can be put back the way it wants to be. Not in any
 * ZMK header, but a global symbol all the same. */
extern int update_advertising(void);

static bool window_adv_started;

static void close_unlock_window(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(unlock_window_work, close_unlock_window);

static void stop_window_advertising(void) {
    if (!window_adv_started) {
        return;
    }
    window_adv_started = false;

    int err = bt_le_adv_stop();
    if (err && err != -EALREADY) {
        LOG_WRN("Could not stop the unlock advertisement (err %d)", err);
    }

    /* ZMK believes it owns the advertiser. Hand it back rather than leaving
     * its idea of the state and the radio disagreeing. */
    update_advertising();
}

static void close_unlock_window(struct k_work *work) {
    ARG_UNUSED(work);

    stop_window_advertising();

    /* Nobody arrived. The press has gone stale, so it should not still be
     * granting anything. A host that did connect keeps its unlock until it
     * disconnects -- see on_disconnected(). */
    if (!rpc_conn) {
        zen_config_bridge_lock();
        LOG_INF("Unlock window closed with no host");
    }
}

void zen_config_open_unlock_window(void) {
    zen_config_bridge_unlock();

    if (!window_adv_started) {
        /* -EALREADY means ZMK is advertising for its own reasons, which is
         * just as discoverable; leave it alone, and leave window_adv_started
         * false so the close does not stop an advertisement it did not
         * start. */
        int err = bt_le_adv_start(BT_LE_ADV_CONN_NAME, zen_config_adv,
                                  ARRAY_SIZE(zen_config_adv), NULL, 0);
        if (err == -EALREADY) {
            LOG_DBG("Already advertising; unlock window needs no advertisement");
        } else if (err) {
            LOG_WRN("Unlock advertisement failed to start (err %d)", err);
        } else {
            window_adv_started = true;
            LOG_INF("Advertising for the unlock window");
        }
    }

    /* Pressing again while a window is open simply extends it. */
    k_work_reschedule(&unlock_window_work,
                      K_SECONDS(CONFIG_ZEN_CONFIG_UNLOCK_WINDOW_SECONDS));
}

/* --- connection lifetime -------------------------------------------------- */

static void on_disconnected(struct bt_conn *conn, uint8_t reason) {
    ARG_UNUSED(reason);

    if (conn != rpc_conn) {
        return;
    }

    /* Whatever was half-received belonged to the host that just left. Leaving
     * it in place would let the next one complete a frame it never started. */
    zen_config_bridge_rx_reset(&gatt_rx);
    ring_buf_reset(&gatt_rx_ring);
    rpc_conn_set(NULL);

    /* An editing session is over. Leaving it unlocked would hand the next
     * host that connects everything the last one had to press a key for. */
    k_work_cancel_delayable(&unlock_window_work);
    stop_window_advertising();
    zen_config_bridge_lock();
}

BT_CONN_CB_DEFINE(zen_config_gatt_conn_cb) = {.disconnected = on_disconnected};

/* --- the thread ----------------------------------------------------------- */

static void zen_config_gatt_bridge_thread(void) {
    LOG_INF("Config GATT bridge listening");

    while (true) {
        k_sem_take(&gatt_rx_ready, K_FOREVER);

        uint8_t buf[64];
        uint32_t n;

        while ((n = ring_buf_get(&gatt_rx_ring, buf, sizeof(buf))) > 0) {
            zen_config_bridge_feed(&gatt_rx, &gatt_transport, buf, n);
        }
    }
}

/* The same stack as the serial bridge thread, and for the same reason: the
 * handlers it calls reach into ZMK's keymap and the settings subsystem. */
K_THREAD_DEFINE(zen_config_gatt_bridge_tid, 2048, zen_config_gatt_bridge_thread, NULL, NULL, NULL,
                K_LOWEST_APPLICATION_THREAD_PRIO, 0, 800);
