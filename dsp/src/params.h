// SPDX-License-Identifier: GPL-3.0-or-later
// params.h: the parameters of Multiverb, in one place.
//
// One name in the enum and one line in kParams per parameter, in the same order (at most 12).
// Page 1: MODE, PRE-DELAY, DECAY, SIZE; page 2: MIX, HF DAMP, LF DAMP, MOTION; page 3: RATE.
#ifndef PARAMS_H
#define PARAMS_H

#include <stdint.h>

#include <resona/module.h>

// One name per parameter, in the order of kParams. Keep P_COUNT last.
enum Param : uint32_t {
    P_MODE,
    P_PREDELAY,
    P_DECAY,
    P_SIZE,
    P_MIX,
    P_HF_DAMP,
    P_LF_DAMP,
    P_MOTION,
    P_RATE,
    P_COUNT,
};

// name (12 characters at most), minimum, maximum, default, unit
const resona_param kParams[P_COUNT] = {
    {"MODE", 0.0f, 13.0f, 0.0f, ""},         // a choice: names in reverb.h (kModeNames)
    {"PRE-DELAY", 0.0f, 300.0f, 0.0f, "ms"},
    {"DECAY", 0.0f, 10.0f, 7.1f, ""},
    {"SIZE", 0.5f, 2.0f, 1.34f, "x"},
    {"MIX", 0.0f, 100.0f, 20.0f, "%"},
    {"HF DAMP", 0.0f, 10.0f, 4.8f, ""},      // AIR in Shimmer (our screen says so)
    {"LF DAMP", 0.0f, 10.0f, 7.7f, ""},      // SHIMMER in Shimmer
    {"MOTION", 0.0f, 10.0f, 6.7f, ""},
    {"RATE", 0.25f, 4.0f, 1.0f, "x"},         // modulation rate, x the mode's own
};

#endif
