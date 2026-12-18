/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* The screen of a hidden window (CLOVE_HIDDEN=1) whose own framebuffer does
 * not do.
 *
 * A window's own framebuffer holds only the pixels the window has on screen:
 * the rest fail OpenGL's pixel ownership test, and what is drawn there, or
 * read back, is undefined. A window that is never shown owns none. macOS and
 * Mesa keep its pixels all the same, and there a hidden run draws into the
 * window's framebuffer; graphics_initHiddenScreen() tries it at start-up. Where
 * it does not keep them, or with CLOVE_HIDDEN=offscreen, the run draws into
 * this framebuffer instead, built like the window's: RGBA at 8 bits a channel,
 * a depth and stencil buffer -- 24 and 8 bits, at least the 16 and 8
 * graphics_setGLAttributes() asks the window for -- and as many samples as the
 * window's pixel format has.
 *
 * Its frames are not quite the window's. A driver may draw a window upside
 * down underneath, and both macOS and Mesa do. Then a pixel exactly on a
 * triangle's edge can fall to the other triangle, and the samples along a
 * smoothed edge lie mirrored, so such a pixel can come out a sample's worth
 * apart: up to a quarter of full intensity with 4 samples (54/255 measured on
 * macOS), and with Mesa an odd pixel on an edge of a 3D frame. Every pixel a
 * shape covers whole comes out the same. tests/hidden/main.fh and
 * tests/hidden/compare.py measure it.
 *
 * A multisampled framebuffer cannot be read directly. The window's can, because
 * glReadPixels resolves it on the way out; here offscreen_readFramebuffer()
 * resolves the samples into a single-sampled copy first, and that is read. */

#include "../include/offscreen.h"

typedef struct {
    GLuint fbo; // what the game draws into
    GLuint color;
    GLuint depthStencil;
    GLuint resolveFbo; // the single-sampled copy, only when samples > 0
    GLuint resolveColor;
    int width;
    int height;
    int samples;
} Screen;

static Screen screen;

static void allocate(GLuint renderbuffer, int samples, GLenum format) {
    glBindRenderbuffer(GL_RENDERBUFFER, renderbuffer);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, format, screen.width, screen.height);
}

/* Renderbuffer storage, at the current size. A framebuffer keeps its
 * attachments through this; only their contents go. */
static void allocateAll(void) {
    allocate(screen.color, screen.samples, GL_RGBA8);
    allocate(screen.depthStencil, screen.samples, GL_DEPTH24_STENCIL8);
    if (screen.resolveColor) {
        allocate(screen.resolveColor, 0, GL_RGBA8);
    }
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
}

/* Attaches and checks, through the draw binding, which it puts back. */
static bool attach(GLuint fbo, GLuint color, GLuint depthStencil) {
    GLint previous = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &previous);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color);
    if (depthStencil) {
        glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER,
                                  depthStencil);
    }
    GLenum status = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)previous);
    return status == GL_FRAMEBUFFER_COMPLETE;
}

/* Calls into GL only when there is something to free: a run whose GL never
 * loaded (no OpenGL 3.3) shuts down through here too. */
void offscreen_free(void) {
    if (!screen.fbo && !screen.color && !screen.depthStencil) {
        return;
    }
    glDeleteFramebuffers(1, &screen.fbo);
    glDeleteFramebuffers(1, &screen.resolveFbo);
    glDeleteRenderbuffers(1, &screen.color);
    glDeleteRenderbuffers(1, &screen.depthStencil);
    glDeleteRenderbuffers(1, &screen.resolveColor);
    screen = (Screen){0};
}

static bool build(int width, int height, int samples) {
    screen.width = width;
    screen.height = height;
    screen.samples = samples;
    glGenFramebuffers(1, &screen.fbo);
    glGenRenderbuffers(1, &screen.color);
    glGenRenderbuffers(1, &screen.depthStencil);
    if (samples > 0) {
        glGenFramebuffers(1, &screen.resolveFbo);
        glGenRenderbuffers(1, &screen.resolveColor);
    }
    allocateAll();
    bool ok = attach(screen.fbo, screen.color, screen.depthStencil);
    if (ok && samples > 0) {
        ok = attach(screen.resolveFbo, screen.resolveColor, 0);
    }
    if (!ok) {
        offscreen_free();
    }
    return ok;
}

bool offscreen_create(int width, int height, int samples) {
    GLint most = 0;
    glGetIntegerv(GL_MAX_SAMPLES, &most);
    if (samples > most) {
        samples = most;
    }
    offscreen_free();
    return build(width, height, samples > 0 ? samples : 0);
}

bool offscreen_resize(int width, int height) {
    if (!screen.fbo || width <= 0 || height <= 0) {
        return false;
    }
    if (width != screen.width || height != screen.height) {
        screen.width = width;
        screen.height = height;
        allocateAll();
    }
    return true;
}

GLuint offscreen_drawFramebuffer(void) { return screen.fbo; }

enum { RGBA = 4 };

/* What the resolve changes and puts back. A blit is clipped by the scissor
 * test, and drivers differ on whether the colour mask applies to it, so both
 * are off for it. */
typedef struct {
    GLint draw;
    GLint read;
    GLboolean scissor;
    GLboolean mask[RGBA];
} State;

static State save(void) {
    State s;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &s.draw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &s.read);
    s.scissor = glIsEnabled(GL_SCISSOR_TEST);
    glGetBooleanv(GL_COLOR_WRITEMASK, s.mask);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    return s;
}

static void restore(const State *s) {
    if (s->scissor) {
        glEnable(GL_SCISSOR_TEST);
    }
    glColorMask(s->mask[0], s->mask[1], s->mask[2], s->mask[RGBA - 1]);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)s->read);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)s->draw);
}

static void resolve(void) {
    State s = save();
    glBindFramebuffer(GL_READ_FRAMEBUFFER, screen.fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, screen.resolveFbo);
    glBlitFramebuffer(0, 0, screen.width, screen.height, 0, 0, screen.width, screen.height,
                      GL_COLOR_BUFFER_BIT, GL_NEAREST);
    restore(&s);
}

GLuint offscreen_readFramebuffer(void) {
    if (!screen.resolveFbo) {
        return screen.fbo;
    }
    resolve();
    return screen.resolveFbo;
}

int offscreen_getWidth(void) { return screen.width; }

int offscreen_getHeight(void) { return screen.height; }
