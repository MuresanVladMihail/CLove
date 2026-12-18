/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#include "../include/gltools.h"

#include "backend/backend.h"

const graphics_Filter graphics_Texture_newFilter = {
    .maxAnisotropy = 1.0f,
    .mipmapLodBias = 0.0f,
    .minMode = graphics_FilterMode_linear,
    .magMode = graphics_FilterMode_linear,
    .mipmapMode = graphics_FilterMode_none,
};

static uint32_t graphics_Texture_caps(clove_gfx_caps *caps) {
    if (!clove_gfx) {
        caps->max_anisotropy = 1.0f;
        caps->flags = 0;
        return 0;
    }
    clove_gfx->caps(caps);
    return caps->flags;
}

float graphics_Texture_getMaxAnisotropy(void) {
    clove_gfx_caps caps;
    graphics_Texture_caps(&caps);
    return (caps.flags & CLOVE_GFX_CAP_ANISOTROPY) ? caps.max_anisotropy : 1.0f;
}

/* What master's graphics_Texture_getFilter() read back from GL after its
 * setFilter(filter): the modes as GL's filters name them (min "none" is
 * nearest, any mip mode but none and nearest is linear), the LOD bias only
 * with a mip filter on a GL that has it (desktop), the anisotropy as GL
 * clamped it, 1 without the extension. A NaN anisotropy leaves it as it was:
 * what a GL does with one differs (Mesa stores its largest), the backend
 * sends none (docs 5.14). */
static graphics_Filter graphics_Texture_stored(const graphics_Filter *previous,
                                               const graphics_Filter *filter) {
    clove_gfx_caps caps;
    uint32_t flags = graphics_Texture_caps(&caps);
    graphics_Filter stored;
    stored.minMode = filter->minMode == graphics_FilterMode_linear ? graphics_FilterMode_linear
                                                                   : graphics_FilterMode_nearest;
    stored.magMode = filter->magMode == graphics_FilterMode_linear ? graphics_FilterMode_linear
                                                                   : graphics_FilterMode_nearest;
    stored.mipmapMode = filter->mipmapMode == graphics_FilterMode_none ? graphics_FilterMode_none
                        : filter->mipmapMode == graphics_FilterMode_nearest
                            ? graphics_FilterMode_nearest
                            : graphics_FilterMode_linear;
    bool bias = stored.mipmapMode != graphics_FilterMode_none && (flags & CLOVE_GFX_CAP_LOD_BIAS);
    stored.mipmapLodBias = bias ? filter->mipmapLodBias : 0.0f;
    float wanted = filter->maxAnisotropy;
    if (!(flags & CLOVE_GFX_CAP_ANISOTROPY)) {
        stored.maxAnisotropy = 1.0f;
    } else if (wanted != wanted) {
        stored.maxAnisotropy = previous->maxAnisotropy;
    } else {
        float clamped = caps.max_anisotropy < wanted ? caps.max_anisotropy : wanted;
        stored.maxAnisotropy = 1.0f > clamped ? 1.0f : clamped;
    }
    return stored;
}

static clove_gfx_sampler graphics_Texture_sampler(const graphics_Filter *stored,
                                                  const graphics_Wrap *wrap, float anisotropy,
                                                  float lodBias) {
    clove_gfx_sampler sampler;
    sampler.min = stored->minMode == graphics_FilterMode_linear ? CLOVE_GFX_FILTER_LINEAR
                                                                : CLOVE_GFX_FILTER_NEAREST;
    sampler.mag = stored->magMode == graphics_FilterMode_linear ? CLOVE_GFX_FILTER_LINEAR
                                                                : CLOVE_GFX_FILTER_NEAREST;
    sampler.mip = stored->mipmapMode == graphics_FilterMode_none      ? CLOVE_GFX_MIP_NONE
                  : stored->mipmapMode == graphics_FilterMode_nearest ? CLOVE_GFX_MIP_NEAREST
                                                                      : CLOVE_GFX_MIP_LINEAR;
    sampler.wrap_u =
        wrap->horMode == graphics_WrapMode_repeat ? CLOVE_GFX_WRAP_REPEAT : CLOVE_GFX_WRAP_CLAMP;
    sampler.wrap_v =
        wrap->verMode == graphics_WrapMode_repeat ? CLOVE_GFX_WRAP_REPEAT : CLOVE_GFX_WRAP_CLAMP;
    sampler.max_anisotropy = anisotropy;
    sampler.lod_bias = lodBias;
    return sampler;
}

void graphics_Texture_setFilter(struct clove_gfx_texture *texture, const graphics_Filter *filter,
                                graphics_Filter *stored, graphics_Wrap *wrap) {
    *stored = graphics_Texture_stored(stored, filter);
    if (!texture) {
        /* No level 0 (an image the backend could not make: 0 x 0, past the
         * largest texture): master then set no mip filter, and read back
         * none with no bias. */
        stored->mipmapMode = graphics_FilterMode_none;
        stored->mipmapLodBias = 0.0f;
    }
    wrap->horMode = graphics_WrapMode_clamp;
    wrap->verMode = graphics_WrapMode_clamp;
    if (!clove_gfx || !texture) {
        return;
    }
    /* The anisotropy and bias as asked: the backend clamps them as GL did. */
    const clove_gfx_sampler sampler =
        graphics_Texture_sampler(stored, wrap, filter->maxAnisotropy, filter->mipmapLodBias);
    clove_gfx->texture_sampler(texture, &sampler);
    if (sampler.mip != CLOVE_GFX_MIP_NONE) {
        clove_gfx->texture_mipmaps(texture);
    }
}

void graphics_Texture_setWrap(struct clove_gfx_texture *texture, const graphics_Filter *stored,
                              const graphics_Wrap *wrap) {
    if (!clove_gfx || !texture) {
        return;
    }
    const clove_gfx_sampler sampler =
        graphics_Texture_sampler(stored, wrap, stored->maxAnisotropy, stored->mipmapLodBias);
    clove_gfx->texture_sampler(texture, &sampler);
}

void graphics_Texture_refreshMipmaps(struct clove_gfx_texture *texture,
                                     const graphics_Filter *stored) {
    if (clove_gfx && texture && stored->mipmapMode != graphics_FilterMode_none) {
        clove_gfx->texture_mipmaps(texture);
    }
}
