// SPDX-License-Identifier: GPL-3.0-or-later

#include <linux/input-event-codes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wayland-client.h>

#include "wlr-layer-shell-unstable-v1-client-protocol.h"
#include "wlr-virtual-pointer-unstable-v1-client-protocol.h"

#define CHECK(condition)                                                      \
    do {                                                                      \
        if (!(condition)) {                                                   \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);   \
            exit(EXIT_FAILURE);                                               \
        }                                                                     \
    } while (0)

static struct wl_display *display;
static struct wl_compositor *compositor;
static struct wl_shm *shm;
static struct wl_seat *seat;
static struct zwlr_layer_shell_v1 *shell;
static struct zwlr_virtual_pointer_manager_v1 *manager;
static struct zwlr_virtual_pointer_v1 *mouse;
static bool configured, entered, pressed;
static unsigned releases;
static uint32_t timestamp = 100;
static wl_fixed_t sx, sy;

static void global(void *data, struct wl_registry *registry, uint32_t id, const char *name,
                   uint32_t version)
{
    if (!strcmp(name, wl_compositor_interface.name)) {
        compositor = wl_registry_bind(registry, id, &wl_compositor_interface, 1);
    } else if (!strcmp(name, wl_shm_interface.name)) {
        shm = wl_registry_bind(registry, id, &wl_shm_interface, 1);
    } else if (!strcmp(name, wl_seat_interface.name)) {
        seat = wl_registry_bind(registry, id, &wl_seat_interface, 1);
    } else if (!strcmp(name, zwlr_layer_shell_v1_interface.name)) {
        shell = wl_registry_bind(registry, id, &zwlr_layer_shell_v1_interface, 3);
    } else if (!strcmp(name, zwlr_virtual_pointer_manager_v1_interface.name)) {
        manager = wl_registry_bind(registry, id, &zwlr_virtual_pointer_manager_v1_interface, 1);
    }
}

static void configure(void *data, struct zwlr_layer_surface_v1 *layer, uint32_t serial,
                      uint32_t width, uint32_t height)
{
    zwlr_layer_surface_v1_ack_configure(layer, serial);
    configured = true;
}

static void enter(void *data, struct wl_pointer *pointer, uint32_t serial,
                  struct wl_surface *surface, wl_fixed_t x, wl_fixed_t y)
{
    entered = true;
    sx = x;
    sy = y;
}

static void leave(void *data, struct wl_pointer *pointer, uint32_t serial,
                  struct wl_surface *surface)
{
    CHECK(!pressed);
    entered = false;
}

static void motion(void *data, struct wl_pointer *pointer, uint32_t time, wl_fixed_t x, wl_fixed_t y)
{
    sx = x;
    sy = y;
}

static void button(void *data, struct wl_pointer *pointer, uint32_t serial, uint32_t time,
                   uint32_t key, uint32_t state)
{
    CHECK(entered && key == BTN_LEFT);
    CHECK(pressed != (state == WL_POINTER_BUTTON_STATE_PRESSED));
    pressed = !pressed;
    if (!pressed) {
        releases++;
    }
}

static void move_to(uint32_t x, uint32_t y)
{
    zwlr_virtual_pointer_v1_motion_absolute(mouse, timestamp++, x, y, 1280, 720);
    zwlr_virtual_pointer_v1_frame(mouse);
    CHECK(wl_display_roundtrip(display) >= 0);
    /* The 400x200 panel is anchored at (880, 100) on the headless output. */
    CHECK(entered && sx == wl_fixed_from_int((int)x - 880));
    CHECK(sy == wl_fixed_from_int((int)y - 100));
}

static void click(uint32_t state)
{
    zwlr_virtual_pointer_v1_button(mouse, timestamp++, BTN_LEFT, state);
    zwlr_virtual_pointer_v1_frame(mouse);
    CHECK(wl_display_roundtrip(display) >= 0);
    CHECK(pressed == (state == WL_POINTER_BUTTON_STATE_PRESSED));
}

int main(void)
{
    const struct wl_registry_listener globals = { .global = global };
    const struct zwlr_layer_surface_v1_listener events = { .configure = configure };
    const struct wl_pointer_listener input = {
        .enter = enter, .leave = leave, .motion = motion, .button = button,
    };
    display = wl_display_connect(NULL);
    CHECK(display);
    struct wl_registry *registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &globals, NULL);
    CHECK(wl_display_roundtrip(display) >= 0);
    CHECK(compositor && shm && seat && shell && manager);
    mouse = zwlr_virtual_pointer_manager_v1_create_virtual_pointer(manager, NULL);
    struct wl_pointer *pointer = wl_seat_get_pointer(seat);
    wl_pointer_add_listener(pointer, &input, NULL);

    struct wl_surface *surface = wl_compositor_create_surface(compositor);
    struct zwlr_layer_surface_v1 *layer = zwlr_layer_shell_v1_get_layer_surface(
        shell, surface, NULL, ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, "test-drag");
    zwlr_layer_surface_v1_add_listener(layer, &events, NULL);
    zwlr_layer_surface_v1_set_anchor(layer, ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP |
                                               ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
    zwlr_layer_surface_v1_set_size(layer, 400, 200);
    zwlr_layer_surface_v1_set_margin(layer, 100, 0, 0, 0);
    wl_surface_commit(surface);
    CHECK(wl_display_roundtrip(display) >= 0 && configured);
    FILE *file = tmpfile();
    CHECK(file && ftruncate(fileno(file), 400 * 200 * 4) == 0);
    struct wl_shm_pool *pool = wl_shm_create_pool(shm, fileno(file), 400 * 200 * 4);
    fclose(file);
    struct wl_buffer *buffer = wl_shm_pool_create_buffer(pool, 0, 400, 200, 400 * 4,
                                                        WL_SHM_FORMAT_XRGB8888);
    wl_shm_pool_destroy(pool);
    /* The control center excludes its 20-pixel left shadow from input. */
    struct wl_region *region = wl_compositor_create_region(compositor);
    wl_region_add(region, 20, 0, 380, 200);
    wl_surface_set_input_region(surface, region);
    wl_region_destroy(region);
    wl_surface_attach(surface, buffer, 0, 0);
    wl_surface_damage(surface, 0, 0, 400, 200);
    wl_surface_commit(surface);
    CHECK(wl_display_roundtrip(display) >= 0);

    move_to(1100, 200);
    click(WL_POINTER_BUTTON_STATE_PRESSED);
    move_to(890, 200);
    move_to(850, 195);
    move_to(700, 80);
    click(WL_POINTER_BUTTON_STATE_RELEASED);
    CHECK(!entered && releases == 1);
    move_to(990, 200);
    CHECK(!pressed);

    /* Re-entering before release must also preserve the grab. */
    click(WL_POINTER_BUTTON_STATE_PRESSED);
    move_to(810, 230);
    move_to(950, 160);
    click(WL_POINTER_BUTTON_STATE_RELEASED);
    CHECK(entered && releases == 2);

    zwlr_layer_surface_v1_destroy(layer);
    wl_surface_destroy(surface);
    wl_buffer_destroy(buffer);
    wl_pointer_destroy(pointer);
    zwlr_virtual_pointer_v1_destroy(mouse);
    zwlr_virtual_pointer_manager_v1_destroy(manager);
    wl_seat_destroy(seat);
    zwlr_layer_shell_v1_destroy(shell);
    wl_shm_destroy(shm);
    wl_compositor_destroy(compositor);
    wl_registry_destroy(registry);
    wl_display_disconnect(display);
    return EXIT_SUCCESS;
}
