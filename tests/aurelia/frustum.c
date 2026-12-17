#include "../../src/scene3d/frustum.h"
#include <assert.h>

int main(void) {
    b3Vec3 right = {1, 0, 0}, up = {0, 1, 0}, forward = {0, 0, -1}, eye = {0, 0, 0};
    SceneFrustum view = scene_frustum(eye, right, up, forward, 1, 2);
    assert(!scene_outside(&view, (b3Vec3){1, 0, -1}, 0));
    assert(!scene_outside(&view, (b3Vec3){0, 1, -2}, 0));
    assert(scene_outside(&view, (b3Vec3){0, -1, -1}, 0));
    assert(scene_outside(&view, (b3Vec3){-2, 0, -1}, 0));
    assert(!scene_outside(&view, (b3Vec3){-2, 0, -1}, 1));
    assert(!scene_outside(&view, (b3Vec3){0, -1, -1}, 1));
    assert(scene_outside(&view, (b3Vec3){0, 0, 2}, 1));
    assert(!scene_outside(&view, (b3Vec3){0, 0, 1}, 2));
    view = scene_frustum(right, (b3Vec3){0, 0, 1}, up, right, 2, 1);
    assert(!scene_outside(&view, (b3Vec3){2, 0, 0}, 0));
    assert(scene_outside(&view, eye, 0));
    return 0;
}
