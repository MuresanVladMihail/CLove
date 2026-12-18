/*
 * stb_vorbis's declarations. stb_vorbis is one file, src/include/stb_vorbis.c,
 * vendored exactly as upstream ships it (https://github.com/nothings/stb).
 * CMake compiles it as its own source; everything else gets its header part
 * from here, which is what STB_VORBIS_HEADER_ONLY is for.
 */
#pragma once

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#undef STB_VORBIS_HEADER_ONLY
