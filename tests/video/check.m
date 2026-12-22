/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* Reads a video back with AVFoundation and compares it with what was asked
 * for (tests/video/run.sh builds and runs it):
 *
 *   check_video FILE WIDTH HEIGHT FRAMES FPS [first=RRGGBB] [last=RRGGBB]
 *               [flash=N] [sound=click|always|never]
 *
 * first and last are the colours in the middle of the first and last frame;
 * the band on top is blue in every one, so a flipped picture shows. flash is
 * the only white frame, and with sound=click the sound has to begin within
 * one frame of it. */

#import <AVFoundation/AVFoundation.h>

/* The calls that wait: simple, and right for a program that only reads. */
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

enum { COLOUR_TOLERANCE = 24, CHANNELS = 2, RATE = 48000 };
static const float QUIET = 0.02f;
static const float LOUD = 0.2f;

static int failures;

static void expect(BOOL ok, NSString *what) {
    if (!ok) {
        fprintf(stderr, "FAIL: %s\n", what.UTF8String);
        failures++;
    }
}

typedef struct {
    int r, g, b;
} Colour;

static Colour pixel(CVPixelBufferRef image, size_t x, size_t y) {
    const unsigned char *base = CVPixelBufferGetBaseAddress(image);
    const unsigned char *p = base + y * CVPixelBufferGetBytesPerRow(image) + x * 4;
    return (Colour){p[2], p[1], p[0]};
}

static BOOL same(Colour a, unsigned int rgb) {
    return abs(a.r - (int)(rgb >> 16 & 255)) <= COLOUR_TOLERANCE &&
           abs(a.g - (int)(rgb >> 8 & 255)) <= COLOUR_TOLERANCE &&
           abs(a.b - (int)(rgb & 255)) <= COLOUR_TOLERANCE;
}

static AVAssetReaderTrackOutput *output(AVAssetReader *reader, AVAssetTrack *track,
                                        NSDictionary *settings) {
    AVAssetReaderTrackOutput *out =
        [AVAssetReaderTrackOutput assetReaderTrackOutputWithTrack:track outputSettings:settings];
    [reader addOutput:out];
    return out;
}

/* Returns the time of the white frame, or -1. */
static double check_picture(AVAsset *asset, NSDictionary<NSString *, NSString *> *want, int frames,
                            int fps) {
    AVAssetReader *reader = [AVAssetReader assetReaderWithAsset:asset error:NULL];
    AVAssetTrack *track = [asset tracksWithMediaType:AVMediaTypeVideo].firstObject;
    AVAssetReaderTrackOutput *out =
        output(reader, track, @{(id)kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_32BGRA)});
    [reader startReading];
    double flash = -1;
    int count = 0;
    CMSampleBufferRef sample;
    while ((sample = [out copyNextSampleBuffer])) {
        CVPixelBufferRef image = CMSampleBufferGetImageBuffer(sample);
        if (image) {
            const double at = CMTimeGetSeconds(CMSampleBufferGetPresentationTimeStamp(sample));
            CVPixelBufferLockBaseAddress(image, kCVPixelBufferLock_ReadOnly);
            const size_t w = CVPixelBufferGetWidth(image), h = CVPixelBufferGetHeight(image);
            const Colour middle = pixel(image, w / 2, h / 2), top = pixel(image, w / 2, h / 8);
            CVPixelBufferUnlockBaseAddress(image, kCVPixelBufferLock_ReadOnly);
            expect(fabs(at - (double)count / fps) < 0.001,
                   [NSString stringWithFormat:@"frame %d is at %f", count, at]);
            if (want[@"first"] || want[@"last"]) {
                expect(same(top, 0x0000ff), [NSString stringWithFormat:@"frame %d top %d,%d,%d",
                                                                       count, top.r, top.g, top.b]);
            }
            for (NSString *which in @[ @"first", @"last" ]) {
                const int index = [which isEqual:@"first"] ? 0 : frames - 1;
                if (want[which] && count == index) {
                    unsigned int rgb = (unsigned int)strtoul(want[which].UTF8String, NULL, 16);
                    printf("  %s frame: %d,%d,%d\n", which.UTF8String, middle.r, middle.g, middle.b);
                    expect(same(middle, rgb), [which stringByAppendingString:@" frame's colour"]);
                }
            }
            if (same(middle, 0xffffff)) {
                expect(flash < 0, @"one white frame");
                flash = at;
            }
            count++;
        }
        CFRelease(sample);
    }
    expect(reader.status == AVAssetReaderStatusCompleted, @"the picture reads to its end");
    expect(count == frames, [NSString stringWithFormat:@"%d frames, not %d", count, frames]);
    if (want[@"flash"]) {
        expect(fabs(flash - want[@"flash"].doubleValue / fps) < 0.001, @"the white frame's time");
    }
    return flash;
}

/* Decoded sound, mixed to RATE and interleaved, from time 0. */
static NSData *read_sound(AVAsset *asset) {
    AVAssetReader *reader = [AVAssetReader assetReaderWithAsset:asset error:NULL];
    AVAssetTrack *track = [asset tracksWithMediaType:AVMediaTypeAudio].firstObject;
    AVAssetReaderTrackOutput *out = output(reader, track, @{
        AVFormatIDKey : @(kAudioFormatLinearPCM),
        AVSampleRateKey : @(RATE),
        AVNumberOfChannelsKey : @(CHANNELS),
        AVLinearPCMBitDepthKey : @32,
        AVLinearPCMIsFloatKey : @YES,
        AVLinearPCMIsNonInterleaved : @NO,
    });
    [reader startReading];
    NSMutableData *all = [NSMutableData data];
    CMSampleBufferRef sample;
    while ((sample = [out copyNextSampleBuffer])) {
        const double at = CMTimeGetSeconds(CMSampleBufferGetPresentationTimeStamp(sample));
        const long due = lround(at * RATE) * CHANNELS * (long)sizeof(float);
        if (due > (long)all.length) {
            all.length = due;
        }
        CMBlockBufferRef block = CMSampleBufferGetDataBuffer(sample);
        const size_t bytes = block ? CMBlockBufferGetDataLength(block) : 0;
        NSMutableData *part = [NSMutableData dataWithLength:bytes];
        if (bytes) {
            CMBlockBufferCopyDataBytes(block, 0, bytes, part.mutableBytes);
        }
        [all appendData:part];
        CFRelease(sample);
    }
    expect(reader.status == AVAssetReaderStatusCompleted, @"the sound reads to its end");
    return all;
}

static float window_peak(const float *s, long from, long to) {
    float peak = 0;
    for (long i = from * CHANNELS; i < to * CHANNELS; i++) {
        peak = fmaxf(peak, fabsf(s[i]));
    }
    return peak;
}

static void check_sound(NSData *sound, NSString *want, double flash, int frames, int fps) {
    const float *s = sound.bytes;
    const long count = (long)(sound.length / sizeof(float) / CHANNELS);
    const double seconds = (double)count / RATE;
    printf("  sound: %.4f s, peak %.3f\n", seconds, window_peak(s, 0, count));
    expect(fabs(seconds - (double)frames / fps) < 0.03, @"the sound is as long as the picture");
    if ([want isEqual:@"never"]) {
        expect(window_peak(s, 0, count) < 0.001, @"the sound is silent");
    } else if ([want isEqual:@"always"]) {
        /* From a tenth of a second on, in every window of 20 ms. */
        const long window = RATE / 50;
        for (long i = RATE / 10; i + window < count - RATE / 10; i += window) {
            if (window_peak(s, i, i + window) < LOUD / 2) {
                expect(NO, [NSString stringWithFormat:@"a gap at %.3f s", (double)i / RATE]);
                break;
            }
        }
    } else if ([want isEqual:@"click"]) {
        long first = 0;
        while (first < count && window_peak(s, first, first + 1) < LOUD) {
            first++;
        }
        const double at = (double)first / RATE;
        const long end = first + RATE / 20;
        printf("  click at %.4f s, its frame at %.4f s: %+.1f ms\n", at, flash, (at - flash) * 1000);
        expect(first < count && fabs(at - flash) < 1.0 / fps, @"the click is in its frame");
        expect(window_peak(s, 0, MAX(0, first - RATE / 50)) < QUIET, @"silence before the click");
        expect(end >= count || window_peak(s, end, count) < QUIET, @"silence after the click");
    }
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 6) {
            fprintf(stderr, "usage: check_video FILE WIDTH HEIGHT FRAMES FPS [key=value ...]\n");
            return 2;
        }
        const int width = atoi(argv[2]), height = atoi(argv[3]);
        const int frames = atoi(argv[4]), fps = atoi(argv[5]);
        NSMutableDictionary<NSString *, NSString *> *want = [NSMutableDictionary dictionary];
        for (int i = 6; i < argc; i++) {
            NSArray<NSString *> *pair = [@(argv[i]) componentsSeparatedByString:@"="];
            want[pair[0]] = pair[1];
        }
        AVURLAsset *asset = [AVURLAsset assetWithURL:[NSURL fileURLWithPath:@(argv[1])]];
        AVAssetTrack *picture = [asset tracksWithMediaType:AVMediaTypeVideo].firstObject;
        AVAssetTrack *sound = [asset tracksWithMediaType:AVMediaTypeAudio].firstObject;
        const double seconds = CMTimeGetSeconds(asset.duration);
        printf("%s: %.4f s, %.0fx%.0f\n", argv[1], seconds, picture.naturalSize.width,
               picture.naturalSize.height);
        expect(picture && sound, @"a picture and a sound track");
        expect(fabs(seconds - (double)frames / fps) < 1.0 / fps, @"the duration");
        expect(picture.naturalSize.width == width && picture.naturalSize.height == height,
               @"the size");
        if (picture && sound) {
            const double flash = check_picture(asset, want, frames, fps);
            check_sound(read_sound(asset), want[@"sound"], flash, frames, fps);
        }
        puts(failures ? "CHECK_VIDEO_FAILED" : "CHECK_VIDEO_OK");
        return failures ? 1 : 0;
    }
}
