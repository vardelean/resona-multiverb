// SPDX-License-Identifier: GPL-3.0-or-later
// dsp.h: what the algorithm remembers, and the entry points main.cpp calls.
#ifndef DSP_H
#define DSP_H

#include <stdint.h>

#include <resona/module.h>

#include "params.h"
#include "reverb.h"

// The delay memory the host allocates before init (see dsp.cpp).
extern const resona_memory_profile kMemory;

struct Dsp {
    mv::Reverb verb;
    float dry_gain, wet_gain;          // targets, from MIX
    float dry_cur, wet_cur, smooth;    // smoothed per sample
    float decay, hf, lf;               // knob values (DECAY, HF DAMP, LF DAMP)
    uint32_t mode, mode_tgt;           // the running mode, and the one MODE asks for
    float xfade, xstep;                // wet fade for a mode change: 1 = full, steps per sample
    bool clearing;                     // mode change: delay memory being cleared, block by block
};

void dsp_init(Dsp &d, const resona_host *host);         // once, when the module loads
void dsp_reset(Dsp &d);                                 // clear the signal history, keep the settings
void dsp_param(Dsp &d, uint32_t index, float value);    // a parameter changed (also once at start)
void dsp_process(Dsp &d, const float *in, float *out, uint32_t frames);

#endif
