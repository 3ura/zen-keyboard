// SPDX-License-Identifier: GPL-2.0-or-later
//
// The seam between the ZEN1 bridge and whatever carries its bytes.
//
// The framing and the command handling in zen_config_serial_bridge.c do not
// care how a request arrived; they only need to know where to send the one
// response that goes with it. USB-serial was the only carrier for a long
// time, so that knowledge was simply the file-static UART device. A second
// carrier (BLE GATT) makes it a parameter.
//
// Two things have to be per-carrier, and getting either wrong is a bug that
// only shows up when both are in use at once:
//
//   - The receive buffer. A half-received frame on one link must never be
//     completed by bytes from the other. Hence struct zen_config_rx, one per
//     carrier, rather than the single file-static pair it replaced.
//   - The reply route. The response has to go back to whoever asked, not to
//     whichever link spoke most recently.

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <zephyr/sys/util.h>

#include "zen_config_wire.h"

/* Commands that only exist in a build that can serve them still have to be
 * sized here: the request buffer is one buffer for every command, so the
 * largest payload any enabled command can carry sets its size. A disabled
 * feature contributes nothing. */
#if IS_ENABLED(CONFIG_ZEN_RUNTIME_COMBO)
#define ZEN_CONFIG_COMBO_REQUEST_PAYLOAD ZEN_CONFIG_WIRE_COMBO_PAYLOAD_SIZE
#else
#define ZEN_CONFIG_COMBO_REQUEST_PAYLOAD 0u
#endif

#if IS_ENABLED(CONFIG_ZEN_RUNTIME_MACRO)
#define ZEN_CONFIG_MACRO_REQUEST_PAYLOAD ZEN_CONFIG_WIRE_MACRO_PAYLOAD_SIZE
#else
#define ZEN_CONFIG_MACRO_REQUEST_PAYLOAD 0u
#endif

#define ZEN_CONFIG_MAX_REQUEST_PAYLOAD                                                            \
    MAX(MAX(ZEN_CONFIG_WIRE_POINTER_PAYLOAD_SIZE, 1u + 2u + ZEN_CONFIG_WIRE_BINDING_SIZE),        \
        MAX(MAX((size_t)ZEN_CONFIG_WIRE_AUTO_MOUSE_PAYLOAD_SIZE,                                 \
                ZEN_CONFIG_COMBO_REQUEST_PAYLOAD),                                               \
            ZEN_CONFIG_MACRO_REQUEST_PAYLOAD))

/** Where one carrier's replies go.
 *
 * @p send is handed one complete ZEN1 frame, header included, and is
 * responsible for getting all of it to the host. It may block. It is called
 * from the thread that fed the request in, never from an interrupt. */
struct zen_config_transport {
    void (*send)(const uint8_t *frame, size_t len);

    /** True for a carrier that must be unlocked before it may change
     * anything. Reads are always allowed.
     *
     * The cable sets this false, and that is not an oversight. Plugging one
     * in already proves the thing the unlock key exists to prove -- that
     * whoever is asking can reach the keyboard. Over BLE nothing proves it:
     * a host that paired once can write from another room, months later,
     * with the keyboard in a bag. */
    bool requires_unlock;
};

/** One carrier's half-assembled request.
 *
 * Zero-initialised static storage is a valid empty state, so a carrier needs
 * no init call -- just a struct of its own. */
struct zen_config_rx {
    uint8_t buf[ZEN_CONFIG_WIRE_HEADER_SIZE + ZEN_CONFIG_MAX_REQUEST_PAYLOAD];
    size_t pos;
};

/** Throw away whatever is half-received on this carrier.
 *
 * Worth calling when a link drops, so the next host does not inherit a
 * fragment from the last one. */
void zen_config_bridge_rx_reset(struct zen_config_rx *rx);

/** Feed received bytes in, and answer any complete frames among them.
 *
 * Whole frames are dispatched as they complete, each one answered on @p tp
 * before the next byte is looked at. Handling is serialised across carriers,
 * so this may block while the other link's command finishes. */
void zen_config_bridge_feed(struct zen_config_rx *rx, const struct zen_config_transport *tp,
                            const uint8_t *data, size_t len);

/** Allow writes on carriers that need unlocking, until something locks them
 * again. Called from the unlock behavior, so from a key press on the
 * keyboard itself -- which is the point, and the only way in. */
void zen_config_bridge_unlock(void);

/** Refuse writes again on carriers that need unlocking.
 *
 * Called when a BLE link drops: finishing an editing session should not leave
 * the door open for the next host that connects. */
void zen_config_bridge_lock(void);

/** Whether @p tp would be refused a write right now. */
bool zen_config_bridge_is_locked(const struct zen_config_transport *tp);

/** What the unlock key does: permit writes, and make the keyboard findable.
 *
 * The second half is not a convenience. A keyboard in use is not advertising,
 * and a browser cannot open GATT to one it has not discovered, so without a
 * window there is no way to reach a keyboard that is working normally. The
 * window closes on its own; see CONFIG_ZEN_CONFIG_UNLOCK_WINDOW_SECONDS.
 *
 * Present only in a build with the GATT carrier. */
void zen_config_open_unlock_window(void);
