/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
/* The video encoder of iOS and macOS (video_encoder.h): AVAssetWriter with a
 * picture input and a sound input.
 *
 * Both inputs say that they are fed in real time, which they are not. With
 * NO, the writer refuses the input that runs ahead until the other one has
 * caught up, and where many frames are alike it could hold back the picture
 * for up to 23 frames, waiting for sound that belongs to frames not drawn yet
 * (macOS 27, about one run in ten): both sides would wait for ever. With YES
 * it refuses only while it is busy. No frame is lost by it, a refused one is
 * offered again. For the same reason the sound goes through a queue and only
 * the picture is waited for. */

#import <AVFoundation/AVFoundation.h>

#include <stdatomic.h>

#include "video_encoder.h"

enum { CHANNELS = 2, AUDIO_BITRATE = 160000, RGBA_BYTES = 4 };

/* A key frame at least this often, so that a player can seek. */
static const int KEY_FRAME_SECONDS = 2;
/* How long an encoder that takes no more frames counts as busy, not stuck. */
static const NSTimeInterval READY_TIMEOUT = 10.0;
static const NSTimeInterval READY_POLL = 0.0005;

@interface CloveVideoEncoder : NSObject {
  @public
    _Atomic(int) state; /* video_EncoderState; the completion handler sets it too */
    char error[VIDEO_ERROR_SIZE];
}
@property(nonatomic) AVAssetWriter *writer;
@property(nonatomic) AVAssetWriterInput *picture;
@property(nonatomic) AVAssetWriterInput *sound;
@property(nonatomic) AVAssetWriterInputPixelBufferAdaptor *adaptor;
@property(nonatomic) video_Settings settings;
@property(nonatomic) int rate;
@property(nonatomic) int64_t frames;
@property(nonatomic) int64_t samples;      /* sample frames given to the writer */
@property(nonatomic) NSMutableData *queue; /* and those still to give */
@end

@implementation CloveVideoEncoder {
    CMAudioFormatDescriptionRef _format;
}

- (void)dealloc {
    if (_format) {
        CFRelease(_format);
    }
}

/* Always false, to return it. */
- (BOOL)fail:(NSString *)message {
    if (atomic_load(&state) != VIDEO_ENCODER_FAILED) {
        strlcpy(error, message.UTF8String, sizeof error);
        atomic_store(&state, VIDEO_ENCODER_FAILED);
    }
    return NO;
}

- (BOOL)failFromWriter:(NSString *)doing {
    NSError *why = self.writer.error;
    /* AVFoundation's own text is "The operation could not be completed" more
     * often than not; what it wraps names the disk that is full. */
    NSError *cause = why.userInfo[NSUnderlyingErrorKey];
    NSString *reason = why.localizedFailureReason ?: why.localizedDescription;
    return [self fail:[NSString stringWithFormat:@"%@: %@ (%@ %ld, %@ %ld)", doing,
                                                 reason ?: @"no reason given", why.domain,
                                                 (long)why.code, cause.domain, (long)cause.code]];
}

- (AVAssetWriterInput *)makePicture {
    const video_Settings s = self.settings;
    NSDictionary *output = @{
        AVVideoCodecKey : AVVideoCodecTypeH264,
        AVVideoWidthKey : @(s.width),
        AVVideoHeightKey : @(s.height),
        AVVideoColorPropertiesKey : @{
            AVVideoColorPrimariesKey : AVVideoColorPrimaries_ITU_R_709_2,
            AVVideoTransferFunctionKey : AVVideoTransferFunction_ITU_R_709_2,
            AVVideoYCbCrMatrixKey : AVVideoYCbCrMatrix_ITU_R_709_2,
        },
        AVVideoCompressionPropertiesKey : @{
            AVVideoAverageBitRateKey : @(s.bitrate),
            AVVideoExpectedSourceFrameRateKey : @(s.fps),
            AVVideoMaxKeyFrameIntervalKey : @(s.fps * KEY_FRAME_SECONDS),
            AVVideoProfileLevelKey : AVVideoProfileLevelH264HighAutoLevel,
        },
    };
    if (![self.writer canApplyOutputSettings:output forMediaType:AVMediaTypeVideo]) {
        return nil;
    }
    return [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeVideo
                                              outputSettings:output];
}

- (AVAssetWriterInput *)makeSound {
    NSDictionary *output = @{
        AVFormatIDKey : @(kAudioFormatMPEG4AAC),
        AVSampleRateKey : @(self.rate),
        AVNumberOfChannelsKey : @(CHANNELS),
        AVEncoderBitRateKey : @(AUDIO_BITRATE),
    };
    if (![self.writer canApplyOutputSettings:output forMediaType:AVMediaTypeAudio]) {
        return nil;
    }
    return [AVAssetWriterInput assetWriterInputWithMediaType:AVMediaTypeAudio
                                              outputSettings:output];
}

- (BOOL)makeSoundFormat {
    const UInt32 frameBytes = CHANNELS * sizeof(float);
    const AudioStreamBasicDescription description = {
        .mSampleRate = self.rate,
        .mFormatID = kAudioFormatLinearPCM,
        .mFormatFlags = kAudioFormatFlagsNativeFloatPacked,
        .mBytesPerPacket = frameBytes,
        .mFramesPerPacket = 1,
        .mBytesPerFrame = frameBytes,
        .mChannelsPerFrame = CHANNELS,
        .mBitsPerChannel = CHAR_BIT * sizeof(float),
    };
    return CMAudioFormatDescriptionCreate(NULL, &description, 0, NULL, 0, NULL, NULL, &_format) ==
           noErr;
}

- (BOOL)openPath:(NSString *)path {
    NSError *why = nil;
    self.writer = [AVAssetWriter assetWriterWithURL:[NSURL fileURLWithPath:path]
                                           fileType:AVFileTypeMPEG4
                                              error:&why];
    if (!self.writer) {
        return [self fail:why.localizedDescription ?: @"cannot make the file"];
    }
    self.queue = [NSMutableData data];
    self.picture = [self makePicture];
    self.sound = [self makeSound];
    if (!self.picture || !self.sound || ![self makeSoundFormat]) {
        return [self fail:@"the encoder does not take these settings"];
    }
    self.picture.expectsMediaDataInRealTime = YES; /* see the top */
    self.sound.expectsMediaDataInRealTime = YES;
    self.adaptor = [AVAssetWriterInputPixelBufferAdaptor
        assetWriterInputPixelBufferAdaptorWithAssetWriterInput:self.picture
                                   sourcePixelBufferAttributes:@{
                                       (id)kCVPixelBufferPixelFormatTypeKey :
                                           @(kCVPixelFormatType_32BGRA),
                                       (id)kCVPixelBufferWidthKey : @(self.settings.width),
                                       (id)kCVPixelBufferHeightKey : @(self.settings.height),
                                   }];
    if (![self.writer canAddInput:self.picture] || ![self.writer canAddInput:self.sound]) {
        return [self fail:@"the encoder does not take these settings"];
    }
    [self.writer addInput:self.picture];
    [self.writer addInput:self.sound];
    if (![self.writer startWriting]) {
        return [self failFromWriter:@"cannot start the file"];
    }
    [self.writer startSessionAtSourceTime:kCMTimeZero];
    return YES;
}

/* NULL when memory runs out. The caller releases it. */
- (CMSampleBufferRef)newSound CF_RETURNS_RETAINED {
    const size_t bytes = self.queue.length;
    const CMItemCount count = (CMItemCount)(bytes / (CHANNELS * sizeof(float)));
    CMBlockBufferRef block = NULL;
    CMSampleBufferRef sound = NULL;
    if (CMBlockBufferCreateWithMemoryBlock(NULL, NULL, bytes, NULL, NULL, 0, bytes,
                                           kCMBlockBufferAssureMemoryNowFlag, &block) != noErr) {
        return NULL;
    }
    if (CMBlockBufferReplaceDataBytes(self.queue.bytes, block, 0, bytes) == noErr &&
        CMAudioSampleBufferCreateReadyWithPacketDescriptions(NULL, block, _format, count,
                                                             CMTimeMake(self.samples, self.rate),
                                                             NULL, &sound) == noErr) {
        self.samples += count;
        self.queue.length = 0;
    }
    CFRelease(block);
    return sound;
}

/* Gives the writer the sound there is, if it takes any now. */
- (BOOL)feedSound {
    if (self.queue.length == 0 || !self.sound.readyForMoreMediaData) {
        return YES;
    }
    CMSampleBufferRef sound = [self newSound];
    if (!sound) {
        return [self fail:@"no memory for the sound"];
    }
    const BOOL ok = [self.sound appendSampleBuffer:sound];
    CFRelease(sound);
    return ok || [self failFromWriter:@"cannot write the sound"];
}

/* Feeds the sound until the condition holds; fails when it takes too long. */
- (BOOL)feedUntil:(BOOL (^)(void))condition {
    NSDate *limit = [NSDate dateWithTimeIntervalSinceNow:READY_TIMEOUT];
    while (self.writer.status == AVAssetWriterStatusWriting) {
        if (![self feedSound]) {
            return NO;
        }
        if (condition()) {
            return YES;
        }
        if (limit.timeIntervalSinceNow < 0) {
            return [self fail:@"the encoder has stopped taking frames"];
        }
        [NSThread sleepForTimeInterval:READY_POLL];
    }
    return [self failFromWriter:@"cannot write the file"];
}

/* RGBA to the BGRA the encoder takes on every device, and its longer rows. */
static void copy_swizzled(CVPixelBufferRef buffer, const unsigned char *rgba, int width,
                          int height) {
    const size_t stride = CVPixelBufferGetBytesPerRow(buffer);
    unsigned char *to = CVPixelBufferGetBaseAddress(buffer);
    for (int y = 0; y < height; y++) {
        const unsigned char *from = rgba + (size_t)y * width * RGBA_BYTES;
        unsigned char *row = to + y * stride;
        for (int x = 0; x < width; x++, from += RGBA_BYTES, row += RGBA_BYTES) {
            row[0] = from[2];
            row[1] = from[1];
            row[2] = from[0];
            row[3] = UINT8_MAX;
        }
    }
}

- (BOOL)addPicture:(const unsigned char *)rgba {
    CVPixelBufferRef buffer = NULL;
    if (![self feedUntil:^{
          return self.picture.readyForMoreMediaData;
        }]) {
        return NO;
    }
    CVPixelBufferPoolRef pool = self.adaptor.pixelBufferPool;
    if (!pool || CVPixelBufferPoolCreatePixelBuffer(NULL, pool, &buffer) != kCVReturnSuccess) {
        return [self fail:@"no memory for a frame"];
    }
    BOOL ok = CVPixelBufferLockBaseAddress(buffer, 0) == kCVReturnSuccess;
    if (ok) {
        copy_swizzled(buffer, rgba, self.settings.width, self.settings.height);
        CVPixelBufferUnlockBaseAddress(buffer, 0);
        ok = [self.adaptor appendPixelBuffer:buffer
                        withPresentationTime:CMTimeMake(self.frames, self.settings.fps)];
    }
    CVPixelBufferRelease(buffer);
    self.frames++;
    return ok || [self failFromWriter:@"cannot write a frame"];
}

- (void)finish {
    if (self.writer.status != AVAssetWriterStatusWriting) {
        [self failFromWriter:@"cannot write the file"];
        return;
    }
    [self.picture markAsFinished]; /* so nothing holds the sound back any more */
    if (![self feedUntil:^{
          return (BOOL)(self.queue.length == 0);
        }]) {
        return;
    }
    [self.sound markAsFinished];
    atomic_store(&state, VIDEO_ENCODER_FINISHING);
    /* Runs on a thread of AVFoundation's and keeps self until then. */
    [self.writer finishWritingWithCompletionHandler:^{
      if (self.writer.status == AVAssetWriterStatusCompleted) {
          atomic_store(&self->state, VIDEO_ENCODER_FINISHED);
      } else {
          [self failFromWriter:@"cannot complete the file"];
      }
    }];
}

@end

static CloveVideoEncoder *object(const video_Encoder *encoder) {
    return (__bridge CloveVideoEncoder *)(const void *)encoder;
}

bool video_encoderSupported(void) { return true; }

video_Encoder *video_encoderOpen(const char *path, const video_Settings *settings, int rate,
                                 char error[VIDEO_ERROR_SIZE]) {
    @autoreleasepool {
        CloveVideoEncoder *encoder = [[CloveVideoEncoder alloc] init];
        encoder.settings = *settings;
        encoder.rate = rate;
        if (![encoder openPath:@(path)]) {
            strlcpy(error, encoder->error, VIDEO_ERROR_SIZE);
            [encoder.writer cancelWriting];
            return NULL;
        }
        return (video_Encoder *)CFBridgingRetain(encoder);
    }
}

bool video_encoderAdd(video_Encoder *encoder, const unsigned char *rgba, const float *samples,
                      int sampleFrames) {
    @autoreleasepool {
        CloveVideoEncoder *e = object(encoder);
        if (atomic_load(&e->state) != VIDEO_ENCODER_WRITING) {
            return false;
        }
        [e.queue appendBytes:samples length:sampleFrames * CHANNELS * sizeof *samples];
        return [e addPicture:rgba] && [e feedSound];
    }
}

void video_encoderFinish(video_Encoder *encoder) {
    @autoreleasepool {
        CloveVideoEncoder *e = object(encoder);
        if (atomic_load(&e->state) == VIDEO_ENCODER_WRITING) {
            [e finish];
        }
    }
}

video_EncoderState video_encoderState(const video_Encoder *encoder) {
    return (video_EncoderState)atomic_load(&object(encoder)->state);
}

const char *video_encoderError(const video_Encoder *encoder) { return object(encoder)->error; }

void video_encoderClose(video_Encoder *encoder) {
    @autoreleasepool {
        CloveVideoEncoder *e = CFBridgingRelease(encoder);
        if (e.writer.status == AVAssetWriterStatusWriting) {
            [e.writer cancelWriting];
        }
    }
}
