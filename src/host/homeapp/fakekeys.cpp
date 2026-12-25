// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Shift+Insert into whatever has the keyboard, for the clipboard reel's
// paste (clipboardservice.h): KWin's fake input (org_kde_kwin_fake_input,
// plasma-wayland-protocols), which KWin offers to clients that are not
// sandboxed. On a Wayland connection of its own, opened for the keys and
// closed after, so nothing of it waits on Qt's event queue.

#include "clipboardservice.h"

#ifdef TICKTOCK_HOME_HAS_FAKE_INPUT
#include "wayland-fake-input-client-protocol.h"

#include <wayland-client.h>

#include <cstring>

namespace
{
constexpr uint32_t keyLeftShift = 42; // evdev KEY_LEFTSHIFT
constexpr uint32_t keyInsert = 110; // evdev KEY_INSERT

struct Found {
    org_kde_kwin_fake_input *fake = nullptr;
    uint32_t version = 0;
};

void global(void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t version)
{
    auto *found = static_cast<Found *>(data);
    if (std::strcmp(interface, org_kde_kwin_fake_input_interface.name) == 0 && version >= 4 && !found->fake) {
        found->version = version < 5 ? version : 5; // keyboard_key since 4, destroy since 5
        found->fake = static_cast<org_kde_kwin_fake_input *>(wl_registry_bind(registry, name, &org_kde_kwin_fake_input_interface, found->version));
    }
}

void globalRemove(void *, wl_registry *, uint32_t)
{
}

const wl_registry_listener listener = {global, globalRemove};
} // namespace

bool sendPasteKeys()
{
    wl_display *display = wl_display_connect(nullptr);
    if (!display) {
        return false;
    }
    Found found;
    wl_registry *registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &listener, &found);
    wl_display_roundtrip(display);
    const bool ok = found.fake != nullptr;
    if (ok) {
        org_kde_kwin_fake_input_authenticate(found.fake, "Tick-Tock", "Paste from the clipboard history");
        org_kde_kwin_fake_input_keyboard_key(found.fake, keyLeftShift, WL_KEYBOARD_KEY_STATE_PRESSED);
        org_kde_kwin_fake_input_keyboard_key(found.fake, keyInsert, WL_KEYBOARD_KEY_STATE_PRESSED);
        org_kde_kwin_fake_input_keyboard_key(found.fake, keyInsert, WL_KEYBOARD_KEY_STATE_RELEASED);
        org_kde_kwin_fake_input_keyboard_key(found.fake, keyLeftShift, WL_KEYBOARD_KEY_STATE_RELEASED);
        wl_display_roundtrip(display);
        if (found.version >= 5) {
            org_kde_kwin_fake_input_destroy(found.fake);
        } else {
            wl_proxy_destroy(reinterpret_cast<wl_proxy *>(found.fake));
        }
    }
    wl_registry_destroy(registry);
    wl_display_flush(display);
    wl_display_disconnect(display);
    return ok;
}
#else
bool sendPasteKeys()
{
    return false; // built without plasma-wayland-protocols: the reel only offers the copy
}
#endif
