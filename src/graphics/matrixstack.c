/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#include <math.h>

#include "../include/matrixstack.h"

enum { STACK_CAPACITY = 32 };

static mat4x4 stack[STACK_CAPACITY];
static int head;

mat4x4 *matrixstack_head(void) {
    return &stack[head];
}

void matrixstack_init(void) {
    head = 0;
    matrixstack_origin();
}

void matrixstack_origin(void) {
    m4x4_newIdentity(matrixstack_head());
}

int matrixstack_push(void) {
    if (head == STACK_CAPACITY - 1)
        return 1;
    stack[head + 1] = stack[head];
    ++head;
    return 0;
}

int matrixstack_pop(void) {
    if (head == 0)
        return 1;
    --head;
    return 0;
}

void matrixstack_translate(float x, float y, float z) {
    m4x4_translate(matrixstack_head(), x, y, z);
}

void matrixstack_scale(float x, float y, float z) {
    m4x4_scalexyz(matrixstack_head(), x, y, z);
}

// Compose each local transform with the current matrix. No state lives
// outside the stack, so push, pop and origin also restore rotation and scale.
void matrixstack_multiply(mat4x4 const *matrix) {
    mat4x4 product;
    m4x4_mulM4x4(&product, matrixstack_head(), matrix);
    stack[head] = product;
}

void matrixstack_rotate(float angle) {
    mat4x4 rotation;
    m4x4_newTransform2d(&rotation, 0, 0, angle, 1, 1, 0, 0, 0, 0);
    matrixstack_multiply(&rotation);
}

void matrixstack_rotate_3d(float angle, float x, float y, float z) {
    float length = hypotf(hypotf(x, y), z);
    if (length == 0)
        return;
    x /= length;
    y /= length;
    z /= length;
    float c = cosf(angle), s = sinf(angle), t = 1 - c;
    // Rodrigues' rotation formula, stored in column-major order.
    mat4x4 rotation;
    m4x4_set(&rotation,
             t*x*x + c,   t*x*y + s*z, t*x*z - s*y, 0,
             t*x*y - s*z, t*y*y + c,   t*y*z + s*x, 0,
             t*x*z + s*y, t*y*z - s*x, t*z*z + c,   0,
             0,           0,           0,           1);
    matrixstack_multiply(&rotation);
}

void matrixstack_shear_2d(float x, float y) {
    mat4x4 shear;
    m4x4_newIdentity(&shear);
    shear.m[0][1] = y;
    shear.m[1][0] = x;
    matrixstack_multiply(&shear);
}
