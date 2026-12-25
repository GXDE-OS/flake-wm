// SPDX-License-Identifier: GPL-1.0-or-later
#include "../src/effect/blur.c"
#include <assert.h>

static void bounds(struct ky_scene_node *node, struct wlr_box *box)
{
    struct ky_scene_rect *rect = ky_scene_rect_from_node(node);
    *box = (struct wlr_box){ .width = rect->width, .height = rect->height };
}

static void check_chain(bool reverse, float scale, bool mixed)
{
    struct ky_scene_tree tree = { .node = { .enabled = true, .type = KY_SCENE_NODE_TREE } };
    wl_list_init(&tree.children);
    struct blur_output_data output = { 0 };
    struct blur_data data = { .current_output_data = &output };
    pixman_region32_init(&output.damage_blur_region);
    struct ky_scene_render_target target = { .logical = { 0, 0, 640, 240 }, .scale = scale };
    struct ky_scene_rect windows[5] = { 0 };
    // Three connected blur windows, an unrelated one, and one on the next output.
    const int x[] = { 0, 96, 192, 450, 640 };
    for (int i = 0; i < 5; ++i) {
        struct ky_scene_rect *rect = &windows[i];
        rect->width = rect->height = 100;
        rect->color[3] = 0.5f;
        struct ky_scene_node *node = &rect->node;
        node->type = KY_SCENE_NODE_RECT;
        node->enabled = node->has_blur = true;
        node->x = x[i];
        node->impl.get_bounding_box = bounds;
        node->blur.iterations = mixed && i == 0 ? 1 : 2;
        node->blur.offset = mixed && i == 0 ? 1.5f : 3.0f;
        pixman_region32_init(&node->blur.region);
        pixman_region32_init(&node->clip_region);
        pixman_region32_init_rect(&node->visible_region, x[i], 0, 100, 100);
        wl_list_insert(reverse ? &tree.children : tree.children.prev, &node->link);
    }
    for (int frame = 0; frame < 120; ++frame) {
        pixman_region32_t present;
        pixman_region32_init_rect(&target.damage, frame % 80, 50, 1, 1);
        pixman_region32_init(&present);
        pixman_region32_copy(&present, &target.damage);
        expand_blur_damage(&tree.node, &target, &data, &present);
        for (int i = 0; i < 5; ++i) {
            pixman_box32_t box = { x[i], 0, x[i] + 100, 100 };
            assert(pixman_region32_contains_rectangle(&present, &box) ==
                   (i < 3 ? PIXMAN_REGION_IN : PIXMAN_REGION_OUT));
        }
        pixman_region32_fini(&present);
        pixman_region32_fini(&target.damage);
    }
    for (int i = 0; i < 5; ++i) {
        pixman_region32_fini(&windows[i].node.blur.region);
        pixman_region32_fini(&windows[i].node.clip_region);
        pixman_region32_fini(&windows[i].node.visible_region);
    }
    pixman_region32_fini(&output.damage_blur_region);
}

int main(void)
{
    for (int mixed = 0; mixed <= 1; ++mixed) {
        check_chain(false, 1, mixed);
        check_chain(true, 1, mixed);
        check_chain(false, 1.5f, mixed);
        check_chain(true, 1.5f, mixed);
    }
    puts("blur damage: 960 frames passed");
}
