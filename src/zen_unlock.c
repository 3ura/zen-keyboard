// SPDX-License-Identifier: GPL-2.0-or-later
//
// &zen_unlock -- the key that lets the Configurator change things over
// Bluetooth.
//
// The whole mechanism is this one press. Over USB the bridge was always
// safe without it, because plugging a cable in is itself proof that whoever
// is asking is standing next to the keyboard. Bluetooth removes that proof
// and gives nothing back: a host that paired once keeps its bond, and can
// reconnect and write months later from another room with the keyboard shut
// in a bag. Requiring a press puts the proof back, and it is the one thing
// that cannot be done remotely.
//
// It deliberately does nothing else -- no layer, no keycode, no toggle. A key
// whose whole job is to say "I am here" should not also be doing something
// someone might want to undo.

#define DT_DRV_COMPAT zen_behavior_unlock

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <drivers/behavior.h>

#include "zen_config_bridge.h"

LOG_MODULE_DECLARE(zen_config_serial_bridge, CONFIG_ZMK_LOG_LEVEL);

static int on_keymap_binding_pressed(struct zmk_behavior_binding *binding,
                                     struct zmk_behavior_binding_event event) {
    ARG_UNUSED(binding);
    ARG_UNUSED(event);

    /* Permits writes and opens the advertising window: a keyboard in use is
     * silent, so without the window there is nothing for a browser to find. */
    zen_config_open_unlock_window();

    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_keymap_binding_released(struct zmk_behavior_binding *binding,
                                      struct zmk_behavior_binding_event event) {
    ARG_UNUSED(binding);
    ARG_UNUSED(event);

    /* Unlocking lasts until the link drops, not until the key comes back up.
     * Holding a key down for the length of an editing session is not a thing
     * anyone would want to do. */
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api zen_unlock_driver_api = {
    .binding_pressed = on_keymap_binding_pressed,
    .binding_released = on_keymap_binding_released,
};

static int zen_unlock_init(const struct device *dev) {
    ARG_UNUSED(dev);
    return 0;
}

#define ZEN_UNLOCK_INST(n)                                                                         \
    BEHAVIOR_DT_INST_DEFINE(n, zen_unlock_init, NULL, NULL, NULL, POST_KERNEL,                     \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &zen_unlock_driver_api);

DT_INST_FOREACH_STATUS_OKAY(ZEN_UNLOCK_INST)
