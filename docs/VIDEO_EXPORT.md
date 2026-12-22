# Writing a video from a game (investigation)

**Nothing here is built.** This is what it would take for a game to write a
15 second, 1080 x 1920, H.264 video with sound from frames it draws, on iOS
and macOS, to hand to `love.system.share()`. Looked into on 2026-12-22.

## Answer

Render offline, not record the screen: the game replays the piece at a fixed
step into a canvas, and each frame goes to Apple's `AVAssetWriter` together
with exactly the sound that belongs to it. No new dependency (AVFoundation is
linked on iOS already), no permission prompt, no licence question for the
game (Apple's encoder), and one Objective-C file for both platforms.

    canvas (GL) --read back--> CVPixelBuffer --> AVAssetWriterInput (H.264)  \
                                                                              > .mp4
    mojoAL mix + limiter --pull N samples--> CMSampleBuffer --> input (AAC)  /

## Measured, and not

A throwaway program on the owner's Mac: 450 frames of 1080 x 1920 at 30 fps
from RGBA in ordinary memory, copied and swizzled to BGRA on the CPU, H.264
High at 12 Mbit/s, 48 kHz stereo AAC at 160 kbit/s:

| | |
|---|---|
| whole file, 15 s of video | 1.4 s |
| of that, copying and swizzling in plain loops | 0.9 s (1.9 ms a frame) |
| waiting for the encoder | 0.5 s |
| file (a moving gradient with noise) | 16.8 MB |

**Not measured:** any iPhone, the game's own drawing, and the read-back from
GL. A 1080 x 1920 frame is 8.3 MB, so 450 of them are 3.7 GB of read-back;
that, not the encoder, is the likely cost on a phone. Measure it on the oldest
iPhone the game supports before promising the player a duration.

## The parts

**Frames.** `gfx`'s existing read-back (what `captureScreenshot` uses) gives
RGBA. Copy it into a buffer from the adaptor's pool
(`AVAssetWriterInputPixelBufferAdaptor`, 32BGRA), respecting
`CVPixelBufferGetBytesPerRow`. Start with this: it is one code path for GL,
GL ES and Metal. Only if a phone is too slow, render straight into the pixel
buffer (`CVOpenGLESTextureCache` on iOS, deprecated with GL ES but present;
`CVMetalTextureCache` with the Metal backend).

**Sound.** This is the part that decides the design. Taking the live mix does
not work: rendering is not real time, so sound and picture drift apart. The
engine is already most of the way to the right thing: `src/audio/output.c`
has mojoAL mix into a stream of CLove's own and passes it through the limiter.
While a video is written, the device callback would play silence, and the
recorder would call the same code for exactly `rate / fps` sample frames a
picture (1600 at 48 kHz and 30 fps). Whatever the game plays with
`love.audio.play` in a frame is then heard in that frame, limiter included.
To settle when building it:

- mojoAL's mixer must be called with its stream locked, as SDL does
  (`audio_lockMixer`); mojoAL stays unpatched.
- Streaming sources refill in `audio_updateStreams()`, once a frame of the
  main loop; the recorder has to call it once a video frame too.
- Without an audio device there is no mixer: the video is silent, or refused.
- At 44.1 kHz and 60 fps the samples a frame are whole (735); keep a running
  remainder for rates where they are not.

**Time.** Frame `n` is at `n / fps`; the game's `dt` is `1 / fps`, never the
clock. The encoder may refuse a frame for a moment
(`isReadyForMoreMediaData`): wait, do not drop. Both inputs must be fed side
by side, a frame of each, or the writer waits for the one that lags.

**App.** Do a few frames per `love_update` and draw a progress bar: a loop of
seconds inside one callback looks like a hang, and iOS ends an app that does
not answer. In the background, GL is forbidden and the encoder may be taken
away: cancel, delete the file, and let the player start again. Write to a
temporary name and rename when finished. The dimensions must be even.

## Proposed API

```php
let v = love.video.newWriter("finished.mp4", {   # save directory
    "width": 1080, "height": 1920, "fps": 30, "bitrate": 12000000
});                                              # null where unsupported
if (v != null) {
    # each frame: play what sounds in it, draw it, hand it over
    love.audio.play(clink);
    v_canvas_draw();
    love.video.addFrame(v, canvas);              # false: failed, see getError
    ...
    love.video.finish(v);                        # starts closing the file
    # later frames:
    let state = love.video.getState(v);          # "writing", "finishing", "done", "failed"
    if (state == "done") { love.system.share("finished.mp4"); }
}
love.video.cancel(v);                            # and delete the file
love.video.isSupported();                        # iOS and macOS
```

Only one writer at a time, because it takes the sound over. `finish` does not
block. `love.video` is free in CLove today; LÖVE uses the name for playback,
so `love.recorder` is the alternative if playback is ever wanted.

## What else was considered

| Way | Why not |
|---|---|
| ReplayKit (screen recording) | asks the player, records in real time at the screen's shape, with every notification sound and stutter in it |
| A bundled encoder (x264, OpenH264, a WebM one) | a dependency, a licence and patents to check, slow and hot on a phone |
| A GIF or a sequence of PNGs | no sound; large |
| Windows and Linux | no such encoder in the system to rely on: `isSupported()` is false. A desktop build can pipe raw frames to an `ffmpeg` the developer has, for trailers only |

## Size of the work

One `src/platform/video_apple.m` (writer, two inputs), a stub, a binding, the
pull in `output.c`, and tests that write a one-second file and read its
duration, size and first frame back with AVFoundation. The sound hand-over is
the risky part and should be built and tested first.
