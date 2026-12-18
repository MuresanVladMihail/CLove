/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* Compares two PNGs pixel by pixel, for tests/golden/run_golden.sh. It is C
 * so that the harness needs nothing but a C compiler where CLove runs (the CI
 * image has no python3).
 *
 *   golden-compare EXPECTED ACTUAL [DIFF.png] [TOLERANCE [PERCENT]]
 *
 * A pixel differs when any of its four channels is more than TOLERANCE apart
 * (0 by default: bit-exact). The pair matches when at most PERCENT of the
 * pixels differ (0 by default). Both are for a later Metal mode, where the
 * same scene drawn by another GPU API is expected to be close, not equal.
 *
 * DIFF.png, when named, is written only if the pair does not match: the
 * expected picture faded to grey, with every differing pixel in red, its
 * brightness the size of the largest channel difference.
 *
 * Exit status: 0 match, 1 no match, 2 an image could not be read or the
 * sizes differ. */

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "../../src/include/stb_image.c"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../../src/include/stb_image_write.h"

#include <stdio.h>
#include <stdlib.h>

enum { CHANNELS = 4, ALPHA = 3, CHANNEL_MAX = 255, FADE_DIVISOR = 3 };
enum { MATCH = 0, NO_MATCH = 1, BAD_INPUT = 2 };
static const double PERCENT = 100.0;

typedef struct {
    long differing;
    long total;
    int largest;
} Difference;

static int channelDistance(unsigned char a, unsigned char b) { return a > b ? a - b : b - a; }

static int pixelDistance(const unsigned char *a, const unsigned char *b) {
    int largest = 0;
    for (int c = 0; c < CHANNELS; c++) {
        int d = channelDistance(a[c], b[c]);
        if (d > largest) {
            largest = d;
        }
    }
    return largest;
}

static Difference measure(const unsigned char *expected, const unsigned char *actual, long pixels,
                          int tolerance) {
    Difference diff = {0, pixels, 0};
    for (long i = 0; i < pixels; i++) {
        int d = pixelDistance(expected + i * CHANNELS, actual + i * CHANNELS);
        if (d > diff.largest) {
            diff.largest = d;
        }
        if (d > tolerance) {
            diff.differing++;
        }
    }
    return diff;
}

static int writeDiff(const char *path, const unsigned char *expected, const unsigned char *actual,
                     int w, int h, int tolerance) {
    long pixels = (long)w * h;
    unsigned char *out = malloc((size_t)pixels * CHANNELS);
    if (!out) {
        return 0;
    }
    for (long i = 0; i < pixels; i++) {
        const unsigned char *e = expected + i * CHANNELS;
        unsigned char *o = out + i * CHANNELS;
        int d = pixelDistance(e, actual + i * CHANNELS);
        if (d > tolerance) {
            o[0] = (unsigned char)(d * 2 > CHANNEL_MAX ? CHANNEL_MAX : CHANNEL_MAX / 2 + d / 2);
            o[1] = 0;
            o[2] = 0;
        } else {
            unsigned char grey = (unsigned char)((e[0] + e[1] + e[2]) / CHANNELS / FADE_DIVISOR);
            o[0] = o[1] = o[2] = grey;
        }
        o[ALPHA] = CHANNEL_MAX;
    }
    int ok = stbi_write_png(path, w, h, CHANNELS, out, w * CHANNELS);
    free(out);
    return ok;
}

/* The command line, by position. */
enum { ARG_EXPECTED = 1, ARG_ACTUAL, ARG_DIFF, ARG_TOLERANCE, ARG_PERCENT, ARG_END };

typedef struct {
    const char *expected;
    const char *actual;
    const char *diff;
    int tolerance;
    double percent;
} Options;

static Options parseOptions(int argc, char **argv) {
    Options o = {argv[ARG_EXPECTED], argv[ARG_ACTUAL], NULL, 0, 0.0};
    if (argc > ARG_DIFF && argv[ARG_DIFF][0]) {
        o.diff = argv[ARG_DIFF];
    }
    if (argc > ARG_TOLERANCE) {
        o.tolerance = atoi(argv[ARG_TOLERANCE]);
    }
    if (argc > ARG_PERCENT) {
        o.percent = atof(argv[ARG_PERCENT]);
    }
    return o;
}

/* Prints what was found; returns MATCH or NO_MATCH. */
static int report(Difference diff, const Options *o) {
    double share = PERCENT * (double)diff.differing / (double)diff.total;
    if (diff.differing == 0) {
        printf("identical%s\n", diff.largest ? " within the tolerance" : "");
        return MATCH;
    }
    printf("%ld of %ld pixels differ by more than %d (%.3f%%), largest channel difference %d\n",
           diff.differing, diff.total, o->tolerance, share, diff.largest);
    return o->percent > 0.0 && share <= o->percent ? MATCH : NO_MATCH;
}

int main(int argc, char **argv) {
    if (argc <= ARG_ACTUAL || argc > ARG_END) {
        fprintf(stderr, "usage: %s EXPECTED ACTUAL [DIFF.png] [TOLERANCE [PERCENT]]\n", argv[0]);
        return BAD_INPUT;
    }
    Options o = parseOptions(argc, argv);
    int ew, eh, aw, ah, n;
    unsigned char *expected = stbi_load(o.expected, &ew, &eh, &n, CHANNELS);
    unsigned char *actual = stbi_load(o.actual, &aw, &ah, &n, CHANNELS);
    int status = BAD_INPUT;
    if (!expected || !actual) {
        printf("cannot read %s: %s\n", expected ? o.actual : o.expected, stbi_failure_reason());
    } else if (ew != aw || eh != ah) {
        printf("size %dx%d, expected %dx%d\n", aw, ah, ew, eh);
    } else {
        status = report(measure(expected, actual, (long)ew * eh, o.tolerance), &o);
        if (status != MATCH && o.diff &&
            !writeDiff(o.diff, expected, actual, ew, eh, o.tolerance)) {
            printf("could not write %s\n", o.diff);
        }
    }
    stbi_image_free(expected);
    stbi_image_free(actual);
    return status;
}
