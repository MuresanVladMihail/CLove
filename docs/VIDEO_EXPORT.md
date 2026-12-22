# Writing a video from a game

`love.video` writes an `.mp4` (H.264 and AAC) from the canvases a game draws
and the sounds it plays, on iOS and macOS, for example a finished piece to
hand to `love.system.share()`. How to use it is in `SKILLS.md`, *Video files*;
here is how it works and why.

It renders offline, it does not record the screen: the game replays the piece
at a fixed step into a canvas, and each frame goes to Apple's `AVAssetWriter`
with exactly the sound that belongs to it. No dependency, no permission
prompt.

    canvas --read back--> CVPixelBuffer --> AVAssetWriterInput (H.264)  \
                                                                         > .mp4
    mojoAL mix + limiter --pull N samples--> queue --> input (AAC)      /

| Part | Where |
|---|---|
| the functions scripts call | `src/fhapi/video.c` |
| one writer at a time, file names, ending in every way there is | `src/platform/video.c` |
| the encoder | `src/platform/video_apple.m`; `video_none.c` elsewhere; what both are, `video_encoder.h` |
| the sound hand-over | `src/audio/recording.c`, and the diverted output in `src/audio/output.c` |

## Sound

While a video is written the device stays open and plays silence (so the audio
session, and another app's music, are left alone), and the mix advances only
when the writer asks for it. Each frame gets `48000 / fps` samples, with the
remainder carried to the next frame, so the sound never drifts from the
picture. They come through the same mixer and limiter as what is played;
mojoAL is unpatched. Streams are refilled once per video frame.

`newWriter` notes every source that plays or is paused (position, volume,
pitch, looping) and stops it, so the video starts in silence. When the writing
ends, by `finish`, `cancel`, a failure, the background, a collected writer or
the end of the game, whatever the video started is stopped and those sources
carry on from where they were. The master volume (`setGlobalVolume`) applies
to the video as well, and is not put back: a player who has the game muted
gets a silent video unless the game sets it.

A sound begins 3 to 4 ms after its frame does: the limiter looks 128 samples
ahead, and the mixer runs in steps of 64.

With no audio device the video has a silent track.

## Picture

The canvas is read back with the backend's `read_pixels`, the same for GL,
OpenGL ES and Metal, and copied into a BGRA buffer from the encoder's pool.
Alpha is dropped.

`expectsMediaDataInRealTime` is `YES`, against what Apple advises for work
that is not. With `NO` the writer refuses the input that runs ahead until the
other has caught up, and with frames that are all alike it at times (4 runs of
36, macOS 27.2) refused the picture for up to 23 frames, waiting for sound of
frames the game had not drawn yet. With `YES`: none of 36. The sound goes
through a queue for the same reason, and only the picture is waited for, 10
seconds at most.

## Files

The file is written as `<name>.part` and renamed when it is whole; an older
file of that name is replaced only then. Every way of not finishing deletes
the partial one, except a crash or being killed by the system, after which the
next video of that name does.

Going to the background fails a video that is being written: iOS forbids GL
there and may take the encoder away. One that is being completed gets two
seconds, and so it does when the game ends.

## Measured

On an Apple M3 Max, **which is not a phone**: 450 frames of 1080 x 1920 at 30
frames a second, from the GL canvas to the complete file.

| | |
|---|---|
| whole file, 15 s of video | 4.3 s |
| of that, reading the canvas back (GL), a frame | 2.4 ms |
| copying, encoding and sound, a frame | 6.4 ms |
| reading a canvas back with Metal, a frame | 1.2 ms |

**No iPhone has run this yet.** Measure it on the oldest one the game supports
before promising the player a duration; do a few frames per `love_update` and
draw a progress bar, as iOS ends an app that does not answer. If the read-back
is what costs there, the way out is to draw straight into the pixel buffer
(`CVMetalTextureCache` with the Metal backend).

clove does not draw with the Metal backend yet: `tests/video/run_metal.sh`
feeds the encoder from it directly.

## What else was considered

| Way | Why not |
|---|---|
| ReplayKit (screen recording) | asks the player, records in real time at the screen's shape, with every notification sound and stutter in it |
| A bundled encoder (x264, OpenH264, a WebM one) | a dependency, a licence and patents to check, slow and hot on a phone |
| A GIF or a sequence of PNGs | no sound; large |
| Windows and Linux | no such encoder in the system to rely on: `isSupported()` is false |

LÖVE uses the name `love.video` for playback, which CLove does not have.
