/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#ifdef EMSCRIPTEN
 #include <emscripten.h>
#endif

#include "../3rdparty/SDL3/include/SDL3/SDL.h"

#include "../include/timer.h"

static float const FpsUpdateTimeout = 1.0f;

static struct {
  float averageDeltaTime;
  float lastFpsUpdate;
  float currentTime;
  float deltaTime;
  float fps;
  int frames;
} moduleData;

void timer_init() {
  float now = timer_getTime();
  moduleData.averageDeltaTime = 0.0;
  moduleData.lastFpsUpdate = now;
  moduleData.currentTime = now;
  moduleData.deltaTime = 0.0f;
  moduleData.fps = 0.0f;
  moduleData.frames = 0;
}

float timer_getTime(void) {
#ifdef EMSCRIPTEN
  return emscripten_get_now() / 1000.0f;
#else
  return SDL_GetTicks() / 1000.0f;
#endif
}

void timer_step(void) {
  ++moduleData.frames;

  float last = moduleData.currentTime;
  moduleData.currentTime = timer_getTime();
  moduleData.deltaTime = moduleData.currentTime - last;

  float timeSinceLastUpdate = moduleData.currentTime - moduleData.lastFpsUpdate;
  if(timeSinceLastUpdate > FpsUpdateTimeout) {
    moduleData.averageDeltaTime = timeSinceLastUpdate / moduleData.frames;
    moduleData.fps = moduleData.frames / timeSinceLastUpdate;
    moduleData.lastFpsUpdate = moduleData.currentTime;
    moduleData.frames = 0;
  }
}

/* The app was away (iOS background) and the loop stood still. Without this
 * the first love_update after it comes back would get the whole time away as
 * its dt -- minutes, maybe -- and a game would move everything by that much
 * in one step. So the clock starts again as if one ordinary frame had just
 * gone by: the last frame's dt, or 1/60 s if there was none worth copying
 * (backgrounded before the first frame, or after a long load). Not 0 -- a
 * game may divide by dt. The FPS count starts a fresh second. */
void timer_resume(void) {
    /* A dt longer than this was not an ordinary frame. */
    static const float longest_frame = 0.25f;
    static const float default_frame = 1.0f / 60.0f;
    float now = timer_getTime();
    float frame = moduleData.deltaTime;
    if (!(frame > 0.0f && frame <= longest_frame)) {
        frame = default_frame;
    }
    moduleData.currentTime = now - frame;
    moduleData.lastFpsUpdate = now;
    moduleData.frames = 0;
}

void timer_sleep(uint32_t ms) {
    SDL_Delay(ms);
}

float timer_getFPS(void) {
  return moduleData.fps;
}

float timer_getDelta(void) {
  return moduleData.deltaTime;
}

float timer_getAverageDelta(void) {
  return moduleData.averageDeltaTime;
}


