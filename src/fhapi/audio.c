/*
#   clove
#
#   Copyright (C) 2019-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#include "audio.h"

#include "../3rdparty/FH/src/value.h"

#include "../include/vector.h" // for CLAMP
#include "../include/audio.h"
#include "../include/audiooutput.h"
#include "../include/staticsource.h"
#include "../include/streamsource.h"

static void gcStaticSource(void *ptr) {
    audio_StaticSource *source = ptr;
    audio_SourceCommon_free(&source->common);
    audio_StaticSource_free(source);
    free(source);
}


static void gcStreamSource(void *ptr) {
    audio_StreamSource *source = ptr;
    audio_StreamSource_free(source);
    free(source);
}

static int fn_love_audio_newSource(struct fh_program *prog,
                                   struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args < 1)
        return fh_set_error(prog, "love.audio.newSource(): expected at least 1 argument, got %d",
                            n_args);

    if (!fh_is_string(&args[0]))
        return fh_set_error(prog, "Expected string as filename");

    const char *filename = fh_get_string(&args[0]);
    const char *type = fh_optstring(args, n_args, 1, "static");
    int err = 1;
    audio_StaticSource *staticSource = NULL;
    audio_StreamSource *streamSource = NULL;
    if (strcmp(type, "static") == 0) {

        staticSource = malloc(sizeof(audio_StaticSource));
        err = audio_loadStatic(staticSource, filename);
        if (err == 1) {
            *ret = fh_new_c_obj(prog, staticSource, gcStaticSource, FH_AUDIO_STATIC_SOURCE_TYPE);
        } else {
            free(staticSource);
        }
    } else if (strcmp(type, "stream") == 0) {

        streamSource = malloc(sizeof(audio_StreamSource));
        err = audio_loadStream(streamSource, filename);
        if (err == 1) {
            *ret = fh_new_c_obj(prog, streamSource, gcStreamSource, FH_AUDIO_STREAM_SOURCE_TYPE);
        } else {
            free(streamSource);
        }
    }
    if (err != 1) {
        if (err == 0) {
            return fh_set_error(prog, "Could not load sound file %s, file does not exist", filename);
        }
        return fh_set_error(prog, "Could not load sound file %s, reason: unknown file type", filename);
    }
    return 0;
}

static int fn_love_audio_play(struct fh_program *prog,
                              struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.audio.play(): expected 1 argument, got %d", n_args);

    if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STATIC_SOURCE_TYPE)) {
        audio_StaticSource *source = fh_get_c_obj_value(&args[0]);
        audio_StaticSource_play(source);
    } else if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STREAM_SOURCE_TYPE)) {
        audio_StreamSource *source = fh_get_c_obj_value(&args[0]);
        audio_StreamSource_play(source);
    }
    else
        return fh_set_error(prog, "Expected stream or static audio source");

    *ret = fh_new_null();
    return 0;
}

static int fn_love_audio_getType(struct fh_program *prog,
                                 struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.audio.getType(): expected 1 argument, got %d", n_args);

    if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STATIC_SOURCE_TYPE)) {
        *ret = fh_new_string(prog, "static");
    } else if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STREAM_SOURCE_TYPE)) {
        *ret = fh_new_string(prog, "stream");
    }
    else
        return fh_set_error(prog, "Expected audio source object");

    return 0;
}

static int fn_love_audio_stop(struct fh_program *prog,
                              struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.audio.stop(): expected 1 argument, got %d", n_args);

    if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STATIC_SOURCE_TYPE)) {
        audio_StaticSource *source = fh_get_c_obj_value(&args[0]);
        audio_StaticSource_stop(source);
    } else if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STREAM_SOURCE_TYPE)) {
        audio_StreamSource *source = fh_get_c_obj_value(&args[0]);
        audio_StreamSource_stop(source);
    }
    else
        return fh_set_error(prog, "Expected stream or static audio source");

    *ret = fh_new_null();
    return 0;
}

static int fn_love_audio_pause(struct fh_program *prog,
                               struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.audio.pause(): expected 1 argument, got %d", n_args);

    if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STATIC_SOURCE_TYPE)) {
        audio_StaticSource *source = fh_get_c_obj_value(&args[0]);
        audio_StaticSource_pause(source);
    } else if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STREAM_SOURCE_TYPE)) {
        audio_StreamSource *source = fh_get_c_obj_value(&args[0]);
        audio_StreamSource_pause(source);
    }
    else
        return fh_set_error(prog, "Expected stream or static audio source");

    *ret = fh_new_null();
    return 0;
}


static int fn_love_audio_resume(struct fh_program *prog,
                                struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.audio.resume(): expected 1 argument, got %d", n_args);

    if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STATIC_SOURCE_TYPE)) {
        audio_StaticSource *source = fh_get_c_obj_value(&args[0]);
        audio_StaticSource_play(source);
    } else if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STREAM_SOURCE_TYPE)) {
        audio_StreamSource *source = fh_get_c_obj_value(&args[0]);
        audio_StreamSource_play(source);
    }
    else
        return fh_set_error(prog, "Expected stream or static audio source");

    *ret = fh_new_null();
    return 0;
}


static int fn_love_audio_isStopped(struct fh_program *prog,
                                   struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.audio.isStopped(): expected 1 argument, got %d", n_args);

    if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STATIC_SOURCE_TYPE)) {
        audio_StaticSource *source = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_bool(audio_SourceCommon_isStopped(&source->common));
    } else if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STREAM_SOURCE_TYPE)) {
        audio_StreamSource *source = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_bool(audio_StreamSource_isStopped(source));
    }
    else
        return fh_set_error(prog, "Expected stream or static audio source");
    return 0;
}

static int fn_love_audio_isPlaying(struct fh_program *prog,
                                   struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.audio.isPlaying(): expected 1 argument, got %d", n_args);

    if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STATIC_SOURCE_TYPE)) {
        audio_StaticSource *source = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_bool(audio_SourceCommon_isPlaying(&source->common));
    } else if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STREAM_SOURCE_TYPE)) {
        audio_StreamSource *source = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_bool(audio_StreamSource_isPlaying(source));
    }
    else
        return fh_set_error(prog, "Expected stream or static audio source");
    return 0;
}


static int fn_love_audio_isPaused(struct fh_program *prog,
                                  struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.audio.isPaused(): expected 1 argument, got %d", n_args);

    if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STATIC_SOURCE_TYPE)) {
        audio_StaticSource *source = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_bool(audio_SourceCommon_isPaused(&source->common));
    } else if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STREAM_SOURCE_TYPE)) {
        audio_StreamSource *source = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_bool(audio_StreamSource_isPaused(source));
    }
    else
        return fh_set_error(prog, "Expected stream or static audio source");
    return 0;
}


static int fn_love_audio_setVolume(struct fh_program *prog,
                                   struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 2)
        return fh_set_error(prog, "Illegal number of arguments, expected two arguments");

    if (!fh_is_number(&args[1]))
        return fh_set_error(prog, "Expected volume:number for the seecond argument");

    float volume = (float)fh_get_number(&args[1]);

    if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STATIC_SOURCE_TYPE)) {
        audio_StaticSource *source = fh_get_c_obj_value(&args[0]);
        audio_SourceCommon_setVolume(&source->common, volume);
    } else if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STREAM_SOURCE_TYPE)) {
        audio_StreamSource *source = fh_get_c_obj_value(&args[0]);
        audio_StreamSource_setVolume(source, volume);
    }
    else
        return fh_set_error(prog, "Expected stream or static audio source");
    *ret = fh_new_null();
    return 0;
}

static int fn_love_audio_getVolume(struct fh_program *prog,
                                   struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.audio.getVolume(): expected 1 argument, got %d", n_args);

    if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STATIC_SOURCE_TYPE)) {
        audio_StaticSource *source = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_number(audio_SourceCommon_getVolume(&source->common));
    } else if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STREAM_SOURCE_TYPE)) {
        audio_StreamSource *source = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_number(audio_StreamSource_getVolume(source));
    }
    else
        return fh_set_error(prog, "Expected stream or static audio source");

    return 0;
}

static int fn_love_audio_setPitch(struct fh_program *prog,
                                  struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 2)
        return fh_set_error(prog, "Illegal number of arguments, expected two arguments");

    if (!fh_is_number(&args[1]))
        return fh_set_error(prog, "Expected pitch:number for the seecond argument");

    float pitch = (float)fh_get_number(&args[1]);

    if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STATIC_SOURCE_TYPE)) {
        audio_StaticSource *source = fh_get_c_obj_value(&args[0]);
        audio_SourceCommon_setPitch(&source->common, pitch);
    } else if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STREAM_SOURCE_TYPE)) {
        audio_StreamSource *source = fh_get_c_obj_value(&args[0]);
        audio_StreamSource_setPitch(source, pitch);
    }
    else
        return fh_set_error(prog, "Expected stream or static audio source");
    *ret = fh_new_null();
    return 0;
}

static int fn_love_audio_getPitch(struct fh_program *prog,
                                  struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.audio.getPitch(): expected 1 argument, got %d", n_args);

    if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STATIC_SOURCE_TYPE)) {
        audio_StaticSource *source = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_number(audio_SourceCommon_getPitch(&source->common));
    } else if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STREAM_SOURCE_TYPE)) {
        audio_StreamSource *source = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_number(audio_StreamSource_getPitch(source));
    }
    else
        return fh_set_error(prog, "Expected stream or static audio source");

    return 0;
}

static int fn_love_audio_setLooping(struct fh_program *prog,
                                    struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 2)
        return fh_set_error(prog, "Illegal number of arguments, expected two arguments");

    if (!fh_is_bool(&args[1]))
        return fh_set_error(prog, "Expected looping:bool for the seecond argument");

    bool looping = fh_get_bool(&args[1]);

    if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STATIC_SOURCE_TYPE)) {
        audio_StaticSource *source = fh_get_c_obj_value(&args[0]);
        audio_SourceCommon_setLooping(&source->common, looping);
    } else if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STREAM_SOURCE_TYPE)) {
        audio_StreamSource *source = fh_get_c_obj_value(&args[0]);
        audio_StreamSource_setLooping(source, looping);
    }
    else
        return fh_set_error(prog, "Expected stream or static audio source");
    *ret = fh_new_null();
    return 0;
}

static int fn_love_audio_isLooping(struct fh_program *prog,
                                   struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.audio.isLooping(): expected 1 argument, got %d", n_args);

    if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STATIC_SOURCE_TYPE)) {
        audio_StaticSource *source = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_bool(audio_SourceCommon_isLooping(&source->common));
    } else if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STREAM_SOURCE_TYPE)) {
        audio_StreamSource *source = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_bool(audio_StreamSource_isLooping(source));
    }
    else
        return fh_set_error(prog, "Expected stream or static audio source");

    return 0;
}

static int fn_love_audio_setVelocity(struct fh_program *prog,
                                     struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 4)
        return fh_set_error(prog, "Illegal number of arguments, expected four arguments");

    if (!fh_is_number(&args[1]) || !fh_is_number(&args[2]) || !fh_is_number(&args[3]))
        return fh_set_error(prog, "Expected three numbers, x, y and z");

    float x = (float)fh_get_number(&args[1]);
    float y = (float)fh_get_number(&args[2]);
    float z = (float)fh_get_number(&args[3]);

    if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STATIC_SOURCE_TYPE)) {
        audio_StaticSource *source = fh_get_c_obj_value(&args[0]);
        audio_SourceCommon_setVelocity(&source->common, x, y, z);
    } else if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STREAM_SOURCE_TYPE)) {
        audio_StreamSource *source = fh_get_c_obj_value(&args[0]);
        audio_StreamSource_setVelocity(source, x, y, z);
    }
    else
        return fh_set_error(prog, "Expected stream or static audio source");
    *ret = fh_new_null();
    return 0;
}

static int fn_love_audio_setPosition(struct fh_program *prog,
                                     struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 4)
        return fh_set_error(prog, "Illegal number of arguments, expected four arguments");

    if (!fh_is_number(&args[1]) || !fh_is_number(&args[2]) || !fh_is_number(&args[3]))
        return fh_set_error(prog, "Expected three numbers, x, y and z");

    float x = (float)fh_get_number(&args[1]);
    float y = (float)fh_get_number(&args[2]);
    float z = (float)fh_get_number(&args[3]);

    if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STATIC_SOURCE_TYPE)) {
        audio_StaticSource *source = fh_get_c_obj_value(&args[0]);
        audio_SourceCommon_setPosition(&source->common, x, y, z);
    } else if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STREAM_SOURCE_TYPE)) {
        audio_StreamSource *source = fh_get_c_obj_value(&args[0]);
        audio_StreamSource_setPosition(source, x, y, z);
    }
    else
        return fh_set_error(prog, "Expected stream or static audio source");
    *ret = fh_new_null();
    return 0;
}

static int fn_love_audio_setGlobalVolume(struct fh_program *prog,
                                         struct fh_value *ret, struct fh_value *args, int n_args) {
    // This sets the engine-wide volume, not a per-source one - there's no
    // source object to skip past, so the single argument is args[0], not
    // args[1] (which previously made a correct 1-argument call fail with
    // "expected 2 arguments" and required a bogus leading argument).
    if (n_args != 1)
        return fh_set_error(prog, "love.audio.setGlobalVolume(): expected 1 argument, got %d",
                            n_args);

    if (!fh_is_number(&args[0]))
        return fh_set_error(prog, "Expected volume:number");

    float volume = (float)fh_get_number(&args[0]);

    audio_setVolume(CLAMP(volume, 0.0f, 1.0f));
    *ret = fh_new_null();
    return 0;
}

/* love.audio.getDuration(source) -> seconds
 * love.audio.tell(source)        -> seconds played so far
 * love.audio.seek(source, secs)
 *
 * A source had no notion of position at all before this, which ruled out
 * anything that has to line up with the music -- a rhythm game most obviously,
 * but also a cutscene, a replay, or a loop point.
 *
 * A static source asks OpenAL, which owns the whole buffer. A stream knows
 * which part of the file each queued buffer holds, because the decoder runs
 * ahead of the speaker by whatever is still queued. */
static int fn_love_audio_getDuration(struct fh_program *prog,
                                     struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.audio.getDuration(): expected 1 argument, got %d", n_args);

    if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STATIC_SOURCE_TYPE)) {
        audio_StaticSource *src = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_number((double) audio_StaticSource_getDuration(src));
    } else if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STREAM_SOURCE_TYPE)) {
        audio_StreamSource *src = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_number((double) audio_StreamSource_getDuration(src));
    } else {
        return fh_set_error(prog, "Expected stream or static audio source");
    }
    return 0;
}

static int fn_love_audio_tell(struct fh_program *prog,
                              struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.audio.tell(): expected 1 argument, got %d", n_args);

    if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STATIC_SOURCE_TYPE)) {
        audio_StaticSource *src = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_number((double) audio_StaticSource_tell(src));
    } else if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STREAM_SOURCE_TYPE)) {
        audio_StreamSource *src = fh_get_c_obj_value(&args[0]);
        *ret = fh_new_number((double) audio_StreamSource_tell(src));
    } else {
        return fh_set_error(prog, "Expected stream or static audio source");
    }
    return 0;
}

static int fn_love_audio_seek(struct fh_program *prog,
                              struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 2)
        return fh_set_error(
            prog, "love.audio.seek(): expected 2 arguments (source, seconds), got %d", n_args);
    if (!fh_is_number(&args[1]))
        return fh_set_error(prog, "love.audio.seek(): the position must be a number of seconds");

    float secs = (float) fh_get_number(&args[1]);

    if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STATIC_SOURCE_TYPE)) {
        audio_StaticSource *src = fh_get_c_obj_value(&args[0]);
        audio_StaticSource_seek(src, secs);
    } else if (fh_is_c_obj_of_type(&args[0], FH_AUDIO_STREAM_SOURCE_TYPE)) {
        audio_StreamSource *src = fh_get_c_obj_value(&args[0]);
        audio_StreamSource_seek(src, secs);
    } else {
        return fh_set_error(prog, "Expected stream or static audio source");
    }

    *ret = fh_new_null();
    return 0;
}

/* love.audio.setLimiterEnabled(enabled)
 * love.audio.isLimiterEnabled() -> bool
 *
 * Sounds that add up to more than full scale are turned down, all together,
 * for as long as they do, rather than clipped by the device. */
static int fn_love_audio_setLimiterEnabled(struct fh_program *prog, struct fh_value *ret,
                                           struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.audio.setLimiterEnabled(): expected 1 argument, got %d",
                            n_args);
    if (!fh_is_bool(&args[0]))
        return fh_set_error(prog, "love.audio.setLimiterEnabled(): expected a bool");

    audio_setLimiterEnabled(fh_get_bool(&args[0]));
    *ret = fh_new_null();
    return 0;
}

static int fn_love_audio_isLimiterEnabled(struct fh_program *prog, struct fh_value *ret,
                                          struct fh_value *args, int n_args) {
    (void)args;
    if (n_args != 0)
        return fh_set_error(prog, "love.audio.isLimiterEnabled(): expected no arguments, got %d",
                            n_args);

    *ret = fh_new_bool(audio_isLimiterEnabled());
    return 0;
}

/* love.audio.getPeaks() -> [mixed, output]
 *
 * The loudest sample since the last call, 1 being full scale: as the sources
 * added up, and as it went to the device. Above 1 the first one says how far
 * over the mix goes; the second is what a level meter shows. */
static int fn_love_audio_getPeaks(struct fh_program *prog, struct fh_value *ret,
                                  struct fh_value *args, int n_args) {
    (void)args;
    if (n_args != 0)
        return fh_set_error(prog, "love.audio.getPeaks(): expected no arguments, got %d", n_args);

    int pin_state = fh_get_pin_state(prog);
    struct fh_array *arr = fh_make_array(prog, true);
    if (!fh_grow_array_object(prog, arr, 2))
        return fh_set_error(prog, "out of memory");

    float mixed, output;
    audio_takePeaks(&mixed, &output);
    arr->items[0] = fh_new_number((double)mixed);
    arr->items[1] = fh_new_number((double)output);

    struct fh_value peaks = fh_new_array(prog);
    fh_restore_pin_state(prog, pin_state);
    peaks.data.obj = arr;
    *ret = peaks;
    return 0;
}

#define DEF_FN(name) { #name, fn_##name }
static const struct fh_named_c_func c_funcs[] = {
    DEF_FN(love_audio_newSource),
    DEF_FN(love_audio_setGlobalVolume),
    DEF_FN(love_audio_setLimiterEnabled),
    DEF_FN(love_audio_isLimiterEnabled),
    DEF_FN(love_audio_getPeaks),
    DEF_FN(love_audio_play),
    DEF_FN(love_audio_pause),
    DEF_FN(love_audio_stop),
    DEF_FN(love_audio_resume),
    DEF_FN(love_audio_getType),
    DEF_FN(love_audio_getDuration),
    DEF_FN(love_audio_tell),
    DEF_FN(love_audio_seek),
    DEF_FN(love_audio_isStopped),
    DEF_FN(love_audio_isPlaying),
    DEF_FN(love_audio_isPaused),
    DEF_FN(love_audio_isLooping),
    DEF_FN(love_audio_setVolume),
    DEF_FN(love_audio_getVolume),
    DEF_FN(love_audio_setPitch),
    DEF_FN(love_audio_getPitch),
    DEF_FN(love_audio_setLooping),
    DEF_FN(love_audio_setVelocity),
    DEF_FN(love_audio_setPosition),

};

void fh_audio_register(struct fh_program *prog) {
    fh_add_c_funcs(prog, c_funcs, sizeof(c_funcs)/sizeof(c_funcs[0]));
}
