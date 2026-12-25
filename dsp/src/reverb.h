// SPDX-License-Identifier: GPL-3.0-or-later
// reverb.h: the shared reverb engine. Every mode (kModes) uses it with its own Voicing.
//
// Signal path (mono):
//
//   in -> pre-delay -> early taps ---------------------------------> wet
//                         |  (and/or the pre-delayed input)
//                         +-> spring loop ------------------------------> wet
//                         |      |
//                         +------+-> 4 series all-pass diffusers -> 8-line FDN -> wet
//
// The early taps (Early): up to 8 delayed copies of the pre-delayed input, the early
// reflections of the rooms and halls, low-passed, sent to the output and/or into the FDN
// (through the diffusers, which smear them into a dense build-up). The plates have none.
//
// The spring loop (Spring, only in the Spring mode): a delay and a chain of "stretched"
// all-passes (z^-K in place of z^-1) in a feedback loop. Each pass returns an echo whose
// high frequencies arrive later, up to about rate / (2K) (4 kHz): the chirp of a real spring.
// The echoes go to the output; the FDN gets the input through late early taps.
//
// The shimmer (Shim, only in the Shimmer mode): the FDN output, pitch-shifted by two
// crossfaded grains, low-passed and fed back into the pre-delay input.
//
// The FDN: 8 delay lines, a Hadamard feedback matrix, and in each line a loop filter that
// sets the decay per band (Jot): low (below f_low), mid, high (above f_high), plus a
// 2nd-order high-pass for the steep bass roll-off under ~80 Hz. Each line's band gains come
// from its own length, so every line decays at the same rate in each band. Decay is set as
// a loss per pass, like a real plate: the rates are given at Size x1 and every decay time
// grows with Size (fewer passes per second). Four slow
// LFOs at unrelated rates move the line lengths a little (modulation), which smears the tail.
//
// No heap: the delay memory is given by the host (memory_profile in dsp.cpp) and handed in
// with attach(). Everything else is plain values; the host gives zeroed memory.
#ifndef REVERB_H
#define REVERB_H

#include <stdint.h>

#include <resona/math.h>

namespace mv {

constexpr uint32_t kLines = 8;
constexpr uint32_t kDiffusers = 4;
constexpr float kRefRate = 48000.0f;    // the base lengths below are in samples at this rate
constexpr float kSizeMax = 2.25f;       // largest Size x size_mul the buffers allow
constexpr float kModMaxMs = 1.0f;       // largest modulation depth the buffers allow
constexpr float kPreDelayMaxMs = 300.0f;
constexpr float kModePreMaxMs = 80.0f;  // largest built-in pre-delay of a mode
constexpr uint32_t kTaps = 8;
constexpr float kTapMaxMs = 120.0f;     // latest early tap at the default Size; taps scale with Size
constexpr float kTapSize = 1.34f;       // the default Size, at which the tap times are given
constexpr uint32_t kSpringStages = 16;  // most stretched all-passes in the spring chain
constexpr uint32_t kSpringKMax = 8;     // their stretch at the most (6 at 48 kHz)
constexpr float kSpringMaxMs = 20.0f;   // longest spring loop delay at the default Size
constexpr float kShimMaxMs = 220.0f;    // longest pitch-shifter grain, with the vibrato's swing
constexpr float kShimRefRt = 1.85f;     // mid decay time (s) at which Shim::gain applies
constexpr float kAirBoost = 2.0f;      // shimmer feedback x (1 + this) at AIR 10
constexpr float kShimGainMax = 1.4f;    // most shimmer feedback gain, any knobs

// FDN line lengths at Size x1, samples at 48 kHz (16.4 to 49.8 ms; no common factors).
constexpr float kLineLen[kLines] = {787, 1009, 1213, 1453, 1667, 1879, 2113, 2389};
// Input diffuser lengths at Size x1 (2.4 to 7.6 ms).
constexpr float kDiffLen[kDiffusers] = {113, 173, 241, 367};

// Buffer capacity in samples for a base length: room for Size x2, the modulation swing and
// interpolation.
constexpr uint32_t capacity(float base)
{
    return (uint32_t)(base * kSizeMax) + (uint32_t)(2.0f * kModMaxMs * kRefRate / 1000.0f) + 8u;
}
constexpr uint32_t kEarlySamples = (uint32_t)(kTapMaxMs * (2.0f / kTapSize) * kRefRate / 1000.0f) + 8u;
constexpr uint32_t kSpringSamples =
    (uint32_t)(kSpringMaxMs * (2.0f / kTapSize) * kRefRate / 1000.0f) +
    (uint32_t)(2.0f * kModMaxMs * kRefRate / 1000.0f) + 8u;
constexpr uint32_t kShimSamples = (uint32_t)(kShimMaxMs * kRefRate / 1000.0f) + 8u;
constexpr uint32_t line_capacity()
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < kLines; ++i) n += capacity(kLineLen[i]);
    return n;
}
constexpr uint32_t diffuser_capacity()
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < kDiffusers; ++i) n += capacity(kDiffLen[i]);
    return n;
}
constexpr uint32_t kPreSamples =
    (uint32_t)((kPreDelayMaxMs + kModePreMaxMs) * kRefRate / 1000.0f) + 8u;
// Fast SRAM holds only the FDN lines (read 32 times a sample). The rest is in PSRAM: on the box
// a pack is refused unless its fast memory fits beside the chain it replaces (about 166 KiB
// free next to the factory chain), so the fast part must stay small.
constexpr uint32_t kTankSamples = line_capacity();                                      // fast SRAM
constexpr uint32_t kSlowSamples =
    kPreSamples + kEarlySamples + kSpringSamples + diffuser_capacity() + kShimSamples; // PSRAM

// How the DECAY, HF DAMP and LF DAMP knobs set the loop's decay rates (1 / RT60 per second,
// at Size x1) (dsp.cpp applies them):
//   d    = dec * ln((10 + dec_off) / (DECAY + dec_off))   the part Decay sets
//   mid  = d + mid_c
//   low  = d * (low_k - low_lf * LF) + low_c + low_c_lf * LF
//                                                   LF Damp lengthens (low_lf > 0) the low band;
//                                                   low_c_lf > 0 shortens it at every Decay
//   high = mid + hf_c + hf * HF
//   loop high-pass at cut_hz * (LF / 5)^cut_exp
// dec_off 0 (the plates): endless at DECAY 0; > 0 keeps DECAY 0 finite.
// The values are our band settings, not octave decay rates: the octaves see a mix of bands.
struct Law {
    float dec, mid_c, low_k, low_lf, low_c, hf_c, hf, cut_hz, cut_exp;
    float dec_off;
    float low_c_lf;      // 0 except Cloud
};

// A mode's built-in pre-delay and early reflections.
struct Early {
    float pre_ms;        // built-in pre-delay, added to PRE-DELAY (at most kModePreMaxMs)
    uint32_t n;          // taps in use (0: none)
    float ms[kTaps];     // tap times after the pre-delay at the default Size (at most kTapMaxMs)
    float g[kTaps];      // tap gains (signs alternate for a less coloured sum)
    float out;           // taps into the wet output
    float feed;          // taps into the FDN (through the diffusers)
    float direct;        // the pre-delayed input into the FDN (1 when there are no taps)
    float lp_hz;         // one-pole low-pass on the tap sum
};
constexpr Early kNoEarly = {0.0f, 0u, {}, {}, 0.0f, 0.0f, 1.0f, 20000.0f};

// A mode's spring loop (n = 0: none).
struct Spring {
    uint32_t n;          // stretched all-passes in the chain (at most kSpringStages)
    float a;             // their coefficient
    float loop_ms;       // loop delay besides the chain, at the default Size (at most kSpringMaxMs)
    float g;             // loop gain per pass
    float out;           // spring echoes into the wet output
    float feed;          // spring echoes into the FDN (through the diffusers)
    float direct;        // the pre-delayed input into the FDN
};

// What makes a mode sound like itself, apart from the knobs.
// A mode's shimmer: the reverb's output, pitch-shifted, back into its input (ratio 0: none).
// The amount is set per mode by a knob (dsp.cpp), 0..1, times `gain`.
struct Shim {
    float ratio;         // pitch ratio (2: an octave up)
    float grain_ms;      // shifter grain (at most kShimMaxMs - 2 x vib_ms)
    float lp_hz;         // low-pass in the feedback path at AIR 0
    float gain;          // feedback gain at amount 1
    float vib_ms;        // vibrato on the shifted path at Motion 6.7: peak read-delay swing, ms
    float vib_hz;        // its rate at RATE x1
};

struct Voicing {
    float diff_gain;     // input diffuser all-pass coefficient
    float f_low;         // Hz, top of the low band
    float f_high;        // Hz, bottom of the high band
    float mod_ms;        // modulation depth (peak line-length swing) at Motion 6.7, ms
    float mod_rate[4];   // Hz, four slow LFOs at unrelated rates
    float wet_gain;      // output level of the wet signal
    float size_mul;      // delay lengths (and so decay times) x this; Size x size_mul <= kSizeMax
    float dm_low, dm_mid, dm_high;   // decay times per band x this, on top of Size and the law
                                     // (applied in dsp.cpp)
    float wet_cut;       // Hz, high-pass on the wet output (0: none)
    Law law;
    Early er;
    float wet_lp;        // Hz, low-pass on the wet output (0: none)
    Spring sp;           // spring loop (none if left out)
    Shim sh;             // shimmer (none if left out)
};

// Warm Plate's knob laws. The treble term is 0.133 per HF step in the 8 kHz octave, which
// sees about 0.68 of the high band.
constexpr Law kWarmLaw = {1.72f, 0.075f, 0.889f, 0.01775f, 0.09f, 0.0f, 0.1955f, 55.0f, 0.5f};
constexpr Law kLongLaw = {1.72f, 0.075f, 0.889f, 0.01775f, 0.09f, 0.0f, 0.176f, 55.0f, 0.5f};
// Silver Plate's: treble loss from about 2 kHz; LF Damp lengthens 250 Hz-1 kHz (a resonant
// hump) and raises a steeper loop high-pass.
constexpr Law kSilverLaw = {1.5f, 0.06f, 1.15f, 0.075f, 0.12f, 0.0f, 0.30f, 100.0f, 0.7f};

// The rooms and halls use Warm Plate's knob laws, with their own loop high-pass corner (at
// LF 5) and per-band decay multipliers.
constexpr Law warm_law(float cut_hz)
{
    return {1.72f, 0.075f, 0.889f, 0.01775f, 0.09f, 0.0f, 0.1955f, cut_hz, 0.5f};
}

// Early reflections of the rooms and halls.
constexpr Early kSmallRoomER = {0.0f, 8u, {11.5f, 19.1f, 22.9f, 28.6f, 36.4f, 41.7f, 45.3f, 65.5f},
    {0.62f, -0.62f, 0.61f, -0.8f, 1.0f, -0.7f, 0.68f, -0.62f}, 0.3f, 1.0f, 0.0f, 7000.0f};
constexpr Early kLargeRoomER = {0.0f, 8u, {8.0f, 15.0f, 23.0f, 31.0f, 41.0f, 58.3f, 67.0f, 77.8f},
    {0.3f, -0.4f, 0.5f, -0.6f, 1.0f, -0.73f, 0.65f, -0.73f}, 0.25f, 1.0f, 0.0f, 6000.0f};
constexpr Early kStudioER = {60.4f, 8u, {0.0f, 8.6f, 16.2f, 28.0f, 37.0f, 42.6f, 50.3f, 106.1f},
    {0.79f, -0.71f, 0.56f, -0.4f, 0.35f, -0.4f, 0.4f, -1.0f}, 0.6f, 0.3f, 1.0f, 9000.0f};
constexpr Early kHallER = {8.0f, 8u, {0.0f, 2.0f, 4.0f, 6.0f, 27.0f, 29.0f, 31.6f, 34.3f},
    {1.0f, -0.5f, 0.5f, -0.4f, 0.5f, -0.5f, 0.45f, -0.35f}, 0.5f, 0.3f, 1.0f, 8000.0f};
constexpr Early kLargeHallER = {47.7f, 8u, {0.0f, 6.5f, 18.0f, 21.0f, 39.5f, 44.4f, 61.9f, 71.5f},
    {1.0f, -0.89f, 0.89f, -0.89f, 0.79f, -1.0f, 0.79f, -0.63f}, 0.18f, 0.0f, 1.0f, 12000.0f};
constexpr Early kCavernER = {53.0f, 2u, {0.0f, 2.9f}, {1.0f, -0.45f}, 1.0f, 0.0f, 1.0f, 12000.0f};
constexpr Early kSlapbackER = {0.0f, 8u, {9.1f, 20.5f, 28.6f, 36.7f, 45.2f, 52.0f, 54.3f, 81.8f},
    {0.56f, -0.35f, 0.28f, -0.71f, 1.0f, -0.35f, 0.45f, -0.45f}, 0.45f, 0.15f, 0.6f, 8000.0f};

// The Spring mode's knob laws: DECAY from about 1 s (flat) to 4 s, the mids longest; LF DAMP
// shortens the bass, HF DAMP the treble, both mildly.
constexpr Law kSpringLaw = {0.2f, 0.245f, 0.53f, -0.094f, 0.517f, 0.107f, 0.0117f, 55.0f, 0.0f, 0.3f};
// The spring itself: 16 stretched all-passes (K = 6: the chirps reach up to 4 kHz), a 0.6, an
// echo about every 14 ms, each 1.4 dB weaker (gain 0.85), so they ring on under the tail.
constexpr Spring kSpring = {16u, 0.6f, 13.32f, 0.85f, 0.75f, 0.0f, 0.0f};
// The tail is not dispersed: it starts as clicks about 100 ms after the input, getting denser,
// while the spring echoes die away. So the FDN gets the input through late taps.
constexpr Early kSpringER = {0.0f, 6u, {97.5f, 102.4f, 106.3f, 111.1f, 114.6f, 118.5f},
    {0.3f, 1.0f, -0.45f, 0.5f, -0.4f, 0.6f}, 0.25f, 0.8f, 0.0f, 9000.0f};

// The Cloud mode's knob laws, at the mode's own Size (x1.5 at the default): DECAY about
// 1.3 s / 3.7 s / 12 s at the mids
// (min / mid / max); HF DAMP and LF DAMP each add a fixed loss in their band at every Decay.
constexpr Law kCloudLaw = {0.484f, 0.112f, 1.0f, 0.0f, 0.20f, 0.27f, 0.155f, 55.0f, 0.2f, 1.35f, 0.08f};
// A slow swell: a built-in pre-delay and eight taps in the first 25 ms, all into the
// diffusers, so the tail builds up for about 60-80 ms before it decays.
constexpr Early kCloudER = {33.0f, 8u, {0.0f, 2.1f, 4.2f, 6.4f, 16.3f, 18.9f, 23.5f, 25.4f},
    {1.0f, 0.79f, -0.62f, 0.49f, -0.16f, 0.12f, -0.07f, 0.06f}, 0.0f, 1.0f, 0.0f, 12000.0f};

// The Shimmer mode: Cloud's swell and laws, shorter (about 1.8 s at mid Decay), with an
// octave-up shifter in the feedback; LF DAMP sets the shimmer amount and HF DAMP is AIR.
constexpr Early kShimmerER = {63.0f, 8u, {0.0f, 2.1f, 4.2f, 6.4f, 16.3f, 18.9f, 23.5f, 25.4f},
    {1.0f, 0.79f, -0.62f, 0.49f, -0.16f, 0.12f, -0.07f, 0.06f}, 0.0f, 1.0f, 0.0f, 12000.0f};
constexpr Shim kShimmer = {2.0f, 200.0f, 5000.0f, 0.33f, 1.5f, 0.61f};
// Cloud's Decay law, but flat at HF 0 and a flat bass (the bass follows LF 5 here, as LF DAMP
// sets the shimmer).
constexpr Law kShimmerLaw = {0.484f, 0.112f, 1.0f, 0.0f, 0.112f, 0.02f, 0.155f, 20.0f, 0.2f, 1.35f, 0.0f};

constexpr uint32_t kModeCount = 14;
// The modes in MODE order. Long and Short Plate are variations of Warm Plate.
constexpr Voicing kModes[kModeCount] = {
    // diff   f_low   f_high   mod   LFO rates                    wet   size  dm_low dm_mid dm_high wet_cut law, early
    {0.62f, 300.0f, 4000.0f, 0.2f, {0.73f, 1.07f, 1.41f, 1.93f}, 0.800f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, kWarmLaw, kNoEarly},     // Warm Plate
    {0.62f, 300.0f, 4000.0f, 0.24f, {0.61f, 0.89f, 1.23f, 1.67f}, 0.530f, 1.0f, 1.7f, 1.7f, 1.7f, 0.0f, kLongLaw, kNoEarly},    // Long Plate
    {0.66f, 300.0f, 4000.0f, 0.15f, {0.83f, 1.21f, 1.59f, 2.17f}, 1.525f, 0.7f, 0.6f, 0.6f, 0.6f, 0.0f, kWarmLaw, kNoEarly},    // Short Plate
    {0.60f, 800.0f, 4000.0f, 0.24f, {0.79f, 1.13f, 1.51f, 2.03f}, 1.254f, 1.0f, 1.0f, 1.0f, 1.0f, 95.0f, kSilverLaw, kNoEarly}, // Silver Plate
    {0.70f, 300.0f, 4000.0f, 0.1f, {0.71f, 1.03f, 1.37f, 1.87f}, 0.709f, 0.5f, 0.64f, 0.87f, 1.63f, 0.0f, warm_law(25.0f), kSmallRoomER},  // Small Room
    {0.72f, 300.0f, 4000.0f, 0.12f, {0.67f, 0.97f, 1.31f, 1.79f}, 0.670f, 1.0f, 0.85f, 1.73f, 1.06f, 0.0f, warm_law(35.0f), kLargeRoomER}, // Large Room
    {0.65f, 300.0f, 4000.0f, 0.12f, {0.77f, 1.11f, 1.47f, 1.97f}, 0.709f, 0.8f, 0.80f, 0.97f, 1.75f, 0.0f, warm_law(20.0f), kStudioER},    // Studio
    {0.68f, 300.0f, 4000.0f, 0.15f, {0.63f, 0.93f, 1.27f, 1.73f}, 0.443f, 1.0f, 0.98f, 1.46f, 2.15f, 0.0f, warm_law(30.0f), kHallER},      // Hall
    {0.62f, 300.0f, 6000.0f, 0.15f, {0.59f, 0.83f, 1.19f, 1.61f}, 0.909f, 1.125f, 3.2f, 3.8f, 1.04f, 0.0f, warm_law(20.0f), kLargeHallER}, // Large Hall
    {0.70f, 300.0f, 5000.0f, 0.1f, {0.53f, 0.79f, 1.09f, 1.53f}, 0.568f, 1.125f, 7.467f, 4.4f, 1.067f, 0.0f, warm_law(15.0f), kCavernER},      // Cavern
    {0.35f, 300.0f, 4000.0f, 0.1f, {0.81f, 1.17f, 1.53f, 2.07f}, 1.039f, 0.6f, 1.15f, 1.40f, 1.94f, 0.0f, warm_law(30.0f), kSlapbackER},   // Slapback
    {0.6f, 250.0f, 3000.0f, 0.22f, {0.69f, 1.01f, 1.33f, 1.81f}, 0.876f, 0.746f, 0.95f, 1.22f, 0.86f, 300.0f, kSpringLaw, kSpringER, 2200.0f, kSpring},   // Spring
    {0.72f, 200.0f, 4500.0f, 0.25f, {0.37f, 0.53f, 0.79f, 1.13f}, 0.888f, 1.125f, 1.13f, 1.13f, 1.13f, 80.0f, kCloudLaw, kCloudER, 9000.0f},   // Cloud
    {0.72f, 200.0f, 4500.0f, 0.45f, {0.43f, 0.61f, 0.89f, 1.27f}, 0.862f, 1.125f, 0.515f, 0.515f, 0.515f, 80.0f, kShimmerLaw, kShimmerER, 9000.0f, {}, kShimmer},   // Shimmer
};
constexpr const char *const kModeNames[kModeCount] = {
    "WARM PLATE", "LONG PLATE", "SHORT PLATE", "SILVER PLATE", "SMALL ROOM", "LARGE ROOM",
    "STUDIO", "HALL", "LARGE HALL", "CAVERN", "SLAPBACK", "SPRING", "CLOUD", "SHIMMER"};
constexpr float kRefCutLen = 1564.0f;   // mean line length at Size x1, for the loop high-pass

inline float flush(float x) { return resona_fabsf(x) < 1.0e-20f ? 0.0f : x; }
inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }

// One-pole low-pass coefficient for y += a * (x - y).
inline float onepole_coef(float fc, float rate)
{
    return 1.0f - resona_expf(-6.28318531f * fc / rate);
}

// A ring buffer with a fractional read. read(d) is the input of d samples ago (d >= 1),
// taken before this sample's write().
struct Ring {
    float *buf;
    uint32_t size;
    uint32_t w;

    void attach(float *b, uint32_t n) { buf = b; size = n; w = 0; }
    void clear()
    {
        for (uint32_t i = 0; i < size; ++i) buf[i] = 0.0f;
        w = 0;
    }
    void write(float x)
    {
        buf[w] = x;
        if (++w >= size) w = 0;
    }
    float read(float d) const
    {
        float pos = (float)w - d;
        if (pos < 0.0f) pos += (float)size;
        uint32_t i = (uint32_t)pos;
        const float fr = pos - (float)i;
        if (i >= size) i -= size;
        uint32_t j = i + 1u;
        if (j >= size) j = 0;
        return buf[i] + (buf[j] - buf[i]) * fr;
    }
    // The input of k samples ago, k >= 1, whole samples.
    float at(uint32_t k) const { return buf[w >= k ? w - k : w + size - k]; }
    // Fractional read, 4-point Catmull-Rom (Hermite): stateless, so the modulation can move
    // it freely, and about -0.2 dB at 8 kHz in the worst case (linear interpolation: -1.25 dB,
    // which round the feedback loop shortens the treble decay). d >= 2.
    float read_hermite(float d) const
    {
        const uint32_t whole = (uint32_t)d;
        const float t = d - (float)whole;
        const float ym = at(whole - 1u), y0 = at(whole), y1 = at(whole + 1u), y2 = at(whole + 2u);
        const float c1 = 0.5f * (y1 - ym);
        const float c2 = ym - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
        const float c3 = 0.5f * (y2 - ym) + 1.5f * (y0 - y1);
        return ((c3 * t + c2) * t + c1) * t + y0;
    }
};

// Per-line loop filter: three bands from two one-pole splits; with all gains equal it is
// exactly that gain, and it never exceeds its largest band gain (checked numerically).
struct BandDamp {
    float a_low, a_high;   // one-pole coefficients
    float s_low, s_high;   // states
    float g_mid, k_low, k_high;

    void clear() { s_low = s_high = 0.0f; }
    void set(float g_low, float g_m, float g_high)
    {
        g_mid = g_m;
        k_low = g_low - g_m;
        k_high = g_high - g_m;
    }
    float process(float x)
    {
        s_low = flush(s_low + a_low * (x - s_low));
        s_high = flush(s_high + a_high * (x - s_high));
        return g_mid * x + k_low * s_low + k_high * (x - s_high);
    }
};

// 2nd-order Butterworth high-pass (gain never above 1), transposed direct form II. In the
// loop it shortens the decay below about 80 Hz much more than at 125 Hz.
struct HighPass {
    float b0, b1, b2, a1, a2, z1, z2;
    void clear() { z1 = z2 = 0.0f; }
    void set(float fc, float rate)
    {
        const float w = 6.28318531f * clampf(fc, 5.0f, 0.2f * rate) / rate;
        const float cw = resona_cosf(w), alpha = resona_sinf(w) * 0.707106781f;   // Q = 1/sqrt(2)
        const float inv = 1.0f / (1.0f + alpha);
        b0 = 0.5f * (1.0f + cw) * inv;
        b1 = -(1.0f + cw) * inv;
        b2 = b0;
        a1 = -2.0f * cw * inv;
        a2 = (1.0f - alpha) * inv;
    }
    float process(float x)
    {
        const float y = b0 * x + z1;
        z1 = flush(b1 * x - a1 * y + z2);
        z2 = flush(b2 * x - a2 * y);
        return y;
    }
};

// 2nd-order Butterworth low-pass, transposed direct form II.
struct LowPass {
    float b0, b1, b2, a1, a2, z1, z2;
    void clear() { z1 = z2 = 0.0f; }
    void set(float fc, float rate)
    {
        const float w = 6.28318531f * clampf(fc, 20.0f, 0.45f * rate) / rate;
        const float cw = resona_cosf(w), alpha = resona_sinf(w) * 0.707106781f;
        const float inv = 1.0f / (1.0f + alpha);
        b0 = 0.5f * (1.0f - cw) * inv;
        b1 = (1.0f - cw) * inv;
        b2 = b0;
        a1 = -2.0f * cw * inv;
        a2 = (1.0f - alpha) * inv;
    }
    float process(float x)
    {
        const float y = b0 * x + z1;
        z1 = flush(b1 * x - a1 * y + z2);
        z2 = flush(b2 * x - a2 * y);
        return y;
    }
};

// A slow sine/cosine pair from a rotating phasor.
struct Rotor {
    float c, s, rc, rs;
    void set_rate(float hz, float rate)
    {
        const float w = 6.28318531f * hz / rate;
        rc = resona_cosf(w);
        rs = resona_sinf(w);
    }
    void start(float phase) { c = resona_cosf(phase); s = resona_sinf(phase); }
    void step()
    {
        const float c2 = c * rc - s * rs;
        s = s * rc + c * rs;
        c = c2;
    }
    void renormalise()
    {
        const float k = 1.5f - 0.5f * (c * c + s * s);
        c *= k;
        s *= k;
    }
};

// In-place 8-point Hadamard transform, scaled to be orthonormal.
inline void hadamard8(float *x)
{
    for (uint32_t h = 1; h < 8u; h <<= 1) {
        for (uint32_t i = 0; i < 8u; i += h << 1) {
            for (uint32_t j = i; j < i + h; ++j) {
                const float a = x[j], b = x[j + h];
                x[j] = a + b;
                x[j + h] = a - b;
            }
        }
    }
    for (uint32_t i = 0; i < 8u; ++i) x[i] *= 0.353553391f;
}

struct Reverb {
    Voicing v;
    float rate, rate_scale;    // host rate, rate / 48 kHz
    bool ready;                // false if the host gave no delay memory: the wet path is silent

    Ring pre;
    Ring early;                // pre-delayed input, for the early taps
    Ring diff[kDiffusers];
    Ring line[kLines];
    BandDamp damp[kLines];
    HighPass cut[kLines];
    HighPass wet_hp;           // v.wet_cut, if set
    LowPass wet_lp;            // v.wet_lp, if set
    Ring spring;               // the spring loop's delay
    float ap[kSpringStages][kSpringKMax];   // the stretched all-passes' states
    uint32_t ap_k, ap_i;       // their stretch K, and the shared read/write slot (0..K-1)
    float sp_fb;               // the spring loop's last output
    Ring shift;                // the pitch shifter's delay
    LowPass sh_lp;             // low-pass in the shimmer feedback (AIR)
    Rotor sh_lfo;              // vibrato on the shifted path
    float sh_air;              // AIR knob, 0..10
    float sh_airg;             // feedback gain from AIR: 1 up to 5, more above
    float sh_szk;              // AIR's boost x this: (Size / 1.34)^2 below the default Size
    float sh_phase;            // grain phase, 0..1
    float sh_fb;               // the shifted output, into the input on the next sample
    float sh_amount;           // 0..1, from the mode's shimmer knob
    float sh_comp;             // sqrt(kShimRefRt / mid RT): the same loss per pass at any decay
    Rotor lfo[4];
    float rate_mul;            // RATE knob: every LFO's rate x this

    // settings (user units)
    float pre_ms, size;
    float r_low, r_mid, r_high;   // decay rates at Size x1: 1 / RT60, per second
    float cut_hz;                 // loop high-pass corner for a line of kRefCutLen samples
    // smoothed per sample
    float pre_cur, pre_tgt, size_cur, smooth;
    float motion;              // Motion knob as a factor on v.mod_ms (1 at Motion 6.7)
    float mod_depth, mod_cur;  // samples: target, and smoothed per sample
    float er_a, er_s;          // early taps' low-pass: coefficient, state

    void init(float host_rate, float *tank, float *pre_buf, const Voicing &voicing)
    {
        v = voicing;
        rate = host_rate > 0.0f ? host_rate : kRefRate;
        rate_scale = rate / kRefRate;
        ready = tank != nullptr && pre_buf != nullptr;
        if (ready) {
            float *p = tank;                      // fast SRAM
            for (uint32_t i = 0; i < kLines; ++i) {
                line[i].attach(p, capacity(kLineLen[i]));
                p += capacity(kLineLen[i]);
            }
            p = pre_buf;                          // PSRAM
            pre.attach(p, kPreSamples);
            p += kPreSamples;
            early.attach(p, kEarlySamples);
            p += kEarlySamples;
            spring.attach(p, kSpringSamples);
            p += kSpringSamples;
            for (uint32_t i = 0; i < kDiffusers; ++i) {
                diff[i].attach(p, capacity(kDiffLen[i]));
                p += capacity(kDiffLen[i]);
            }
            shift.attach(p, kShimSamples);
            p += kShimSamples;
        }
        smooth = onepole_coef(4.0f, rate);   // about 40 ms for Size and Pre-delay moves
        pre_ms = 0.0f;
        size = 1.0f;
        r_low = r_mid = r_high = 0.5f;
        cut_hz = 20.0f;
        motion = 1.0f;
        sh_amount = 0.0f;
        sh_comp = 1.0f;
        sh_air = 4.8f;
        sh_airg = 1.0f;
        sh_szk = 1.0f;
        rate_mul = 1.0f;
        set_voicing(voicing);
        mod_cur = mod_depth;
        set_pre_delay(0.0f);
        size_cur = size;
        pre_cur = pre_tgt;
        reset();
    }

    // Everything at once: for init and the host's reset, not for process() (clearing all the
    // delay memory takes far longer than one audio block on the box; see clear_step).
    void reset()
    {
        if (ready) {
            pre.clear();
            early.clear();
            spring.clear();
            shift.clear();
            for (uint32_t i = 0; i < kDiffusers; ++i) diff[i].clear();
            for (uint32_t i = 0; i < kLines; ++i) line[i].clear();
        }
        clear_state();
    }

    // The delay memory in pieces, for a mode change inside process(): clear_begin(), then
    // clear_step(n) once per block until it returns true (n samples per call). Do not call
    // process() in between.
    uint32_t clr_ring, clr_pos;
    Ring *ring_at(uint32_t k)
    {
        if (k == 0) return &pre;
        if (k == 1) return &early;
        if (k < 2u + kDiffusers) return &diff[k - 2u];
        if (k < 2u + kDiffusers + kLines) return &line[k - 2u - kDiffusers];
        if (k == 2u + kDiffusers + kLines) return &spring;
        if (k == 3u + kDiffusers + kLines) return &shift;
        return nullptr;
    }
    void clear_begin() { clr_ring = 0; clr_pos = 0; }
    bool clear_step(uint32_t n)
    {
        if (!ready) return true;
        while (n > 0u) {
            Ring *r = ring_at(clr_ring);
            if (!r) return true;
            const uint32_t left = r->size - clr_pos;
            const uint32_t m = left < n ? left : n;
            for (uint32_t i = 0; i < m; ++i) r->buf[clr_pos + i] = 0.0f;
            clr_pos += m;
            n -= m;
            if (clr_pos >= r->size) {
                r->w = 0;
                ++clr_ring;
                clr_pos = 0;
            }
        }
        return ring_at(clr_ring) == nullptr;
    }

    // The small state: filters, LFOs, smoothed values (cheap).
    void clear_state()
    {
        for (uint32_t i = 0; i < kLines; ++i) { damp[i].clear(); cut[i].clear(); }
        wet_hp.clear();
        wet_lp.clear();
        for (uint32_t i = 0; i < kSpringStages; ++i)
            for (uint32_t j = 0; j < kSpringKMax; ++j) ap[i][j] = 0.0f;
        ap_i = 0;
        sp_fb = 0.0f;
        sh_lp.clear();
        sh_phase = 0.0f;
        sh_fb = 0.0f;
        er_s = 0.0f;
        for (uint32_t k = 0; k < 4u; ++k) lfo[k].start(1.1f * (float)k);
        sh_lfo.start(0.0f);
        size_cur = size;
        mod_cur = mod_depth;
        pre_cur = pre_tgt;
    }

    // A new mode. Call reset() as well unless the tail is silent: the old pattern would
    // otherwise ring on in the new delays.
    void set_voicing(const Voicing &voicing)
    {
        v = voicing;
        for (uint32_t i = 0; i < kLines; ++i) {
            damp[i].a_low = onepole_coef(v.f_low, rate);
            damp[i].a_high = onepole_coef(v.f_high, rate);
        }
        set_mod_rate(rate_mul);
        wet_hp.set(v.wet_cut > 0.0f ? v.wet_cut : 20.0f, rate);
        wet_lp.set(v.wet_lp > 0.0f ? v.wet_lp : 20000.0f, rate);
        set_air(sh_air);
        {
            const float k = 6.0f * rate_scale + 0.5f;
            ap_k = k < 1.0f ? 1u : (k > (float)kSpringKMax ? kSpringKMax : (uint32_t)k);
            if (ap_i >= ap_k) ap_i = 0;
        }
        er_a = onepole_coef(clampf(v.er.lp_hz, 100.0f, 0.4f * rate), rate);
        set_pre_delay(pre_ms);
        set_motion(motion);
    }
    void set_motion(float factor)
    {
        motion = clampf(factor, 0.0f, 4.0f);
        mod_depth = clampf(v.mod_ms * motion, 0.0f, kModMaxMs) * rate / 1000.0f;
        update_damping();
    }

    void set_shimmer(float amount) { sh_amount = clampf(amount, 0.0f, 1.0f); }

    // RATE: every modulation rate x k (the mode's own rates at 1).
    void set_mod_rate(float k)
    {
        rate_mul = clampf(k, 0.1f, 10.0f);
        for (uint32_t i = 0; i < 4u; ++i) lfo[i].set_rate(v.mod_rate[i] * rate_mul, rate);
        sh_lfo.set_rate(v.sh.vib_hz * rate_mul, rate);
    }

    // AIR (in a mode with a shimmer): the shimmer path's low-pass, the mode's lp_hz at 0 to
    // 3.2 x that at 10: the higher, the more of the upper octaves survive each pass.
    void set_air(float air)
    {
        sh_air = clampf(air, 0.0f, 10.0f);
        const float hz = v.sh.lp_hz > 0.0f ? v.sh.lp_hz * resona_exp2f(sh_air * 0.17f) : 20000.0f;
        sh_lp.set(clampf(hz, 800.0f, 18000.0f), rate);
        // It also opens the wet low-pass, an octave from 0 to 10.
        if (v.sh.ratio > 0.0f && v.wet_lp > 0.0f) {
            wet_lp.set(clampf(v.wet_lp * resona_exp2f(sh_air * 0.1f), 100.0f, 0.45f * rate), rate);
        }
        // Above 5 it also feeds the loop harder, with (AIR - 5)^2.
        const float a = sh_air > 5.0f ? (sh_air - 5.0f) * 0.2f : 0.0f;
        sh_airg = 1.0f + kAirBoost * a * a;
    }

    void set_pre_delay(float ms)
    {
        pre_ms = clampf(ms, 0.0f, kPreDelayMaxMs);
        const float total = pre_ms + clampf(v.er.pre_ms, 0.0f, kModePreMaxMs);
        pre_tgt = clampf(total * rate / 1000.0f, 1.0f, (float)kPreSamples - 4.0f);
    }
    void set_size(float x)
    {
        size = clampf(x, 0.25f, kSizeMax);
        update_damping();
    }
    // Decay rates (1 / RT60 in 1/s) at Size x1 for the low, mid and high bands.
    void set_rates(float low, float mid, float high)
    {
        r_low = clampf(low, 0.01f, 200.0f);
        r_mid = clampf(mid, 0.01f, 200.0f);
        r_high = clampf(high, 0.01f, 200.0f);
        update_damping();
    }
    void set_low_cut(float hz) { cut_hz = clampf(hz, 10.0f, 200.0f); update_damping(); }

    // Per-band gain of a line `len` samples long for decay time `rt` (s): -60 dB after rt.
    float band_gain(float len, float rt) const
    {
        const float t = clampf(rt, 0.01f, 60.0f);
        return clampf(resona_exp2f(-9.96578428f * len / (rate * t)), 0.0f, 0.9999f);  // 10^(-3 len / (rate t))
    }
    void update_damping()
    {
        const float sz = clampf(size * v.size_mul, 0.25f, kSizeMax);
        const float rt_low = sz / r_low;
        const float rt_mid = sz / r_mid;
        const float rt_high = sz / r_high;
        // A longer tail sends more energy around the shimmer loop on each pass (energy grows
        // with the decay time): scale the feedback so each octave keeps the same level step
        // (about -19 dB per pass at full shimmer) at any Decay.
        sh_comp = clampf(resona_sqrtf(kShimRefRt / rt_mid), 0.2f, 1.0f);
        // A smaller Size sends more around the loop at once: there AIR's boost would make it grow.
        {
            const float k = clampf(size / kTapSize, 0.0f, 1.0f);
            sh_szk = k * k;
        }
        for (uint32_t i = 0; i < kLines; ++i) {
            const float len = kLineLen[i] * sz * rate_scale + mod_depth;   // mean length
            damp[i].set(band_gain(len, rt_low), band_gain(len, rt_mid), band_gain(len, rt_high));
            // Its loss per pass (in dB, well below the corner) grows as fc^4, so fc scales with
            // the 4th root of the line's relative length: every line loses the same dB per
            // second. Not with Size: a loss per pass, like the band gains.
            const float r = kLineLen[i] / kRefCutLen;
            cut[i].set(cut_hz * resona_sqrtf(resona_sqrtf(r)), rate);
        }
    }

    float process(float x)
    {
        if (!ready) return 0.0f;
        size_cur += smooth * (size - size_cur);
        pre_cur += smooth * (pre_tgt - pre_cur);
        mod_cur += smooth * (mod_depth - mod_cur);
        const float scale = clampf(size_cur * v.size_mul, 0.25f, kSizeMax) * rate_scale;

        // pre-delay
        float s = pre.read(pre_cur);
        pre.write(x + sh_fb);

        // spring loop: input plus feedback -> stretched all-passes -> delay -> feedback
        float sp = 0.0f;
        if (v.sp.n) {
            float u = s + v.sp.g * sp_fb;
            const float a = v.sp.a;
            const uint32_t n = v.sp.n < kSpringStages ? v.sp.n : kSpringStages;
            for (uint32_t k = 0; k < n; ++k) {
                const float old = ap[k][ap_i];          // v[t - K]
                const float vv = flush(u - a * old);
                ap[k][ap_i] = vv;
                u = a * vv + old;
            }
            if (++ap_i >= ap_k) ap_i = 0;
            spring.write(u);
            const float d = clampf(v.sp.loop_ms, 1.0f, kSpringMaxMs) * clampf(size_cur, 0.5f, 2.0f) *
                            (1.0f / kTapSize) * rate * 0.001f;
            sp = spring.read_hermite(d + mod_cur * (1.0f + lfo[0].s));
            sp_fb = sp;
        }

        // early taps, off the pre-delayed input
        float er = 0.0f;
        if (v.er.n) {
            const float ts = clampf(size_cur, 0.5f, 2.0f) * (1.0f / kTapSize) * rate * 0.001f;
            for (uint32_t k = 0; k < v.er.n && k < kTaps; ++k) {
                er += v.er.g[k] * early.read(clampf(v.er.ms[k], 0.0f, kTapMaxMs) * ts + 1.0f);
            }
            early.write(s);
            er_s = flush(er_s + er_a * (er - er_s));
        }

        // into the FDN
        if (v.sp.n) s = v.sp.direct * s + v.sp.feed * sp + v.er.feed * er_s;
        else if (v.er.n) s = v.er.direct * s + v.er.feed * er_s;

        // input diffusers (Schroeder all-passes)
        const float g = v.diff_gain;
        for (uint32_t k = 0; k < kDiffusers; ++k) {
            const float z = diff[k].at((uint32_t)(kDiffLen[k] * scale + 0.5f));   // whole samples: no low-pass
            const float w = s + g * z;
            diff[k].write(flush(w));
            s = z - g * w;
        }

        // FDN
        for (uint32_t k = 0; k < 4u; ++k) lfo[k].step();
        const float m[kLines] = {lfo[0].s, lfo[1].s, lfo[2].s, lfo[3].s,
                                 lfo[0].c, lfo[1].c, lfo[2].c, lfo[3].c};
        float o[kLines];
        float wet = 0.0f;
        for (uint32_t i = 0; i < kLines; ++i) {
            o[i] = line[i].read_hermite(kLineLen[i] * scale + mod_cur * (1.0f + m[i]));
            wet += (i & 1u) ? -o[i] : o[i];
            o[i] = cut[i].process(damp[i].process(o[i]));
        }
        hadamard8(o);
        const float in = s * 0.353553391f;
        for (uint32_t i = 0; i < kLines; ++i) {
            line[i].write(flush(o[i] + ((i & 2u) ? -in : in)));
        }
        wet = wet * 0.353553391f;

        // shimmer: two overlapping grains read the reverb's output faster (ratio > 1) or
        // slower, crossfaded with complementary Hann windows; low-passed, back to the input
        if (v.sh.ratio > 0.0f) {
            shift.write(wet);
            const float vib = clampf(v.sh.vib_ms * motion, 0.0f, 8.0f);
            const float D = clampf(v.sh.grain_ms, 5.0f, kShimMaxMs - 2.0f * vib - 2.0f) * rate * 0.001f;
            sh_lfo.step();
            const float base = 2.0f + vib * rate * 0.001f * (1.0f + sh_lfo.s);   // the vibrato
            sh_phase += (v.sh.ratio - 1.0f) / D;
            sh_phase -= (float)(int)sh_phase;          // wrap into [0, 1) (and (-1, 0) for < 1)
            if (sh_phase < 0.0f) sh_phase += 1.0f;
            float p2 = sh_phase + 0.5f;
            if (p2 >= 1.0f) p2 -= 1.0f;
            // sin^2(pi p), Bhaskara's approximation; the other grain gets 1 minus it
            const float u = sh_phase * (1.0f - sh_phase);
            const float sn = 16.0f * u / (5.0f - 4.0f * u);
            const float w1 = sn * sn;
            const float y = w1 * shift.read_hermite(base + D * (1.0f - sh_phase)) +
                            (1.0f - w1) * shift.read_hermite(base + D * (1.0f - p2));
            // the loop gain, capped: a small Size with everything at full would otherwise grow
            const float g = v.sh.gain * sh_amount * sh_comp * (1.0f + (sh_airg - 1.0f) * sh_szk);
            sh_fb = clampf(sh_lp.process(y) * (g < kShimGainMax ? g : kShimGainMax), -4.0f, 4.0f);
        }

        wet = (wet + v.er.out * er_s + v.sp.out * sp) * v.wet_gain;
        if (v.wet_cut > 0.0f) wet = wet_hp.process(wet);
        return v.wet_lp > 0.0f ? wet_lp.process(wet) : wet;
    }

    void block_end()   // once a block: keep the LFO phasors on the unit circle
    {
        for (uint32_t k = 0; k < 4u; ++k) lfo[k].renormalise();
        sh_lfo.renormalise();
    }
};

}  // namespace mv

#endif
