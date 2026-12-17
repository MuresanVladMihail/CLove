#pragma once

#include <box3d/box3d.h>
#include <math.h>

typedef struct {
    b3Vec3 eye;
    b3Vec3 right, up, forward;
    float lensX, lensY, marginX, marginY;
} SceneFrustum;

// The two pairs of clip planes are z +/- lens*x and z +/- lens*y.
// Scale the sphere by each plane's length. Reject only fully outside bounds.
static inline SceneFrustum scene_frustum(b3Vec3 eye, b3Vec3 right, b3Vec3 up, b3Vec3 forward,
                                         float lensX, float lensY) {
    return (SceneFrustum){
        eye, right, up, forward, lensX, lensY, hypotf(1, lensX), hypotf(1, lensY)};
}

static inline bool scene_outside(const SceneFrustum *view, b3Vec3 position, float radius) {
    b3Vec3 delta = b3Sub(position, view->eye);
    float z = b3Dot(view->forward, delta);
    if (z < -radius)
        return true;
    float x = fabsf(b3Dot(view->right, delta)) * view->lensX;
    float y = fabsf(b3Dot(view->up, delta)) * view->lensY;
    return x > z + radius * view->marginX || y > z + radius * view->marginY;
}
