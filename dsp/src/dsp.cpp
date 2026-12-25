// SPDX-License-Identifier: GPL-3.0-or-later
// dsp.cpp: Multiverb's knobs mapped onto the reverb engine (reverb.h), and the dry/wet mix.
//
// The reverb is a loop with a fixed loss per pass, set by Decay, plus HF and LF damping losses
// that add to it; every decay time scales with Size. In decay rates (1 / RT60, per second, at
// Size x1), with Warm Plate's coefficients:
//   d     = 1.72 ln(10 / DECAY)                 the part Decay sets (0 at 10, endless at 0)
//   mid   = d + 0.075                           0.78 s at 5, 13 s at 10
//   high  = mid + 0.133 HF                      HF 0 = no extra treble loss
//   low   = d (1 - 0.078 - 0.0125 LF) + 0.09    the low band a little longer as LF rises
//   LF also raises the loop high-pass, so the octave under 90 Hz decays faster.
//   SIZE x0.5..x2  scales every delay length and every decay time (RT60 x Size)
//   PRE-DELAY      added in front of the engine's own build-up
//   MOTION 0..10   modulation depth: the mode's depth x (MOTION / 6.7)^1.5
//   RATE x0.25..4  modulation rates: the mode's rates x RATE
//   In Shimmer, LF DAMP is the shimmer amount and HF DAMP is AIR (the shimmer path's tone).
//   MODE           a voicing from reverb.h (kModes). A change fades the wet signal out over
//                  30 ms, clears the tail, switches, and fades back in; the dry signal stays.
//   MIX 0..100 %   wet = MIX/100, dry = 1 - (MIX/100)^3.5
// Each mode has its own coefficients for these laws (reverb.h, Law), and decay times per band
// x dm_low, dm_mid, dm_high (and x size_mul with the delays). kCalMid and kOwnLoss correct for
// the loop's own losses.
#include "dsp.h"

#include <resona/math.h>

namespace {
// The loop decays at 0.903 x its set rate plus a fixed 0.023/s (Size x1) of its own loss
// (interpolation, modulation).
constexpr float kCalMid = 1.0f / 0.903f;
constexpr float kOwnLoss = 0.023f;
// The treble damping in a mode with a shimmer, where HF DAMP is AIR: none.
constexpr float kShimHf = 0.0f;

enum : uint32_t { kBufTank = 1, kBufPre = 2 };
const resona_buffer_request kRequests[] = {
    {kBufTank, RESONA_MEMORY_FAST, mv::kTankSamples * sizeof(float), 128},
    {kBufPre, RESONA_MEMORY_PSRAM, mv::kSlowSamples * sizeof(float), 128},
};

float *buffer(const resona_host *host, uint32_t id, uint32_t bytes)
{
    if (!host || host->struct_size < sizeof(resona_host) || !host->memory) return nullptr;
    const resona_buffer *b = resona_buffer_find(host->memory, id);
    return b && b->bytes >= bytes ? static_cast<float *>(b->data) : nullptr;
}
}  // namespace

const resona_memory_profile kMemory = {RESONA_MEMORY_VERSION, sizeof(resona_memory_profile), 2,
                                       kRequests};

static void update_decay(Dsp &d);

void dsp_init(Dsp &d, const resona_host *host)
{
    const float rate = host && host->sample_rate ? (float)host->sample_rate : mv::kRefRate;
    d.verb.init(rate, buffer(host, kBufTank, kRequests[0].bytes),
                buffer(host, kBufPre, kRequests[1].bytes), mv::kModes[0]);
    d.smooth = mv::onepole_coef(20.0f, rate);
    d.dry_gain = d.dry_cur = 1.0f;
    d.wet_gain = d.wet_cur = 0.0f;
    d.decay = 5.0f;
    d.hf = 5.0f;
    d.lf = 5.0f;
    d.mode = d.mode_tgt = 0;
    d.xfade = 1.0f;
    d.clearing = false;
    d.xstep = 1.0f / (0.03f * rate);
    update_decay(d);
}

static void update_decay(Dsp &d)
{
    // The mode's knob laws (reverb.h, Law), decay rates at Size x1 (1/s).
    const float dec = mv::clampf(d.decay, 0.001f, 10.0f);
    const mv::Voicing &v = d.verb.v;
    // In a mode with a shimmer (Shimmer), LF DAMP sets the shimmer amount instead, and the
    // bass follows the law at LF 5; HF DAMP is AIR, the shimmer path's tone, and the treble
    // follows the law at kShimHf.
    const bool shim = v.sh.ratio > 0.0f;
    const float knob_hf = mv::clampf(d.hf, 0.0f, 10.0f);
    const float hf = shim ? kShimHf : knob_hf;
    d.verb.set_air(knob_hf);
    const float knob_lf = mv::clampf(d.lf, 0.0f, 10.0f);
    const float lf = shim ? 5.0f : knob_lf;
    d.verb.set_shimmer(shim ? resona_sqrtf(knob_lf * 0.1f) : 0.0f);
    const mv::Law &w = v.law;
    const float dec_rate = w.dec * resona_logf((10.0f + w.dec_off) / (dec + w.dec_off));
    const float mid0 = dec_rate + w.mid_c;
    const float mid = mid0 / v.dm_mid;
    const float high = (mid0 + w.hf_c + w.hf * hf) / v.dm_high;
    const float low = (dec_rate * (w.low_k - w.low_lf * lf) + w.low_c + w.low_c_lf * lf) / v.dm_low;

    // The loop high-pass also costs some decay in the low band: 10 log10(1 + (fc/f)^4) dB per
    // pass at f = half the band's top (150 Hz in Warm Plate), about 30.7 passes per second at
    // Size x1. Take half of it off the low band's setting.
    const float fc = mv::clampf(w.cut_hz * resona_powf(lf * 0.2f, w.cut_exp), 15.0f, 200.0f);
    const float q = fc * 2.0f / v.f_low;
    const float hp_rate = 10.0f * resona_log2f(1.0f + q * q * q * q) * 0.30103f * (30.7f / 60.0f) * 0.5f;

    d.verb.set_rates((low - kOwnLoss - hp_rate) * kCalMid, (mid - kOwnLoss) * kCalMid,
                     (high - kOwnLoss) * kCalMid);
    d.verb.set_low_cut(fc);
}

// The new mode's voicing, once its delay memory is clear.
static void apply_mode(Dsp &d)
{
    d.mode = d.mode_tgt;
    d.verb.set_voicing(mv::kModes[d.mode]);
    update_decay(d);
    d.verb.clear_state();
}

void dsp_reset(Dsp &d)
{
    if (d.mode != d.mode_tgt || d.clearing) apply_mode(d);
    d.clearing = false;
    d.xfade = 1.0f;
    d.verb.reset();
    d.dry_cur = d.dry_gain;
    d.wet_cur = d.wet_gain;
}

void dsp_param(Dsp &d, uint32_t index, float value)
{
    switch (index) {
    case P_MODE: {
        const float m = mv::clampf(value + 0.5f, 0.0f, (float)(mv::kModeCount - 1u) + 0.5f);
        d.mode_tgt = (uint32_t)m;
        break;
    }
    case P_MOTION: {
        const float m = mv::clampf(value, 0.0f, 10.0f) * (1.0f / 6.7f);
        d.verb.set_motion(m * resona_sqrtf(m));   // (MOTION / 6.7)^1.5
        break;
    }
    case P_RATE:
        d.verb.set_mod_rate(value);
        break;
    case P_PREDELAY:
        d.verb.set_pre_delay(value);
        break;
    case P_SIZE:
        d.verb.set_size(value);
        break;
    case P_DECAY:
        d.decay = value;
        update_decay(d);
        break;
    case P_HF_DAMP:
        d.hf = value;
        update_decay(d);
        break;
    case P_LF_DAMP:
        d.lf = value;
        update_decay(d);
        break;
    case P_MIX: {
        const float m = mv::clampf(value * 0.01f, 0.0f, 1.0f);
        d.wet_gain = m;
        d.dry_gain = 1.0f - resona_powf(m, 3.5f);
        break;
    }
    default:
        break;
    }
}

void dsp_process(Dsp &d, const float *in, float *out, uint32_t frames)
{
    // A mode change clears the delay memory a piece per block (all at once would overrun the
    // box's per-block deadline, and the box bypasses an effect that does): about 20 ms.
    if (d.clearing && d.verb.clear_step(frames * 64u)) {
        apply_mode(d);
        d.clearing = false;
    }
    for (uint32_t i = 0; i < frames; ++i) {
        d.dry_cur += d.smooth * (d.dry_gain - d.dry_cur);
        d.wet_cur += d.smooth * (d.wet_gain - d.wet_cur);
        if (d.clearing) {
            // silent until the memory is clear
        } else if (d.mode != d.mode_tgt) {      // fading out for a mode change
            d.xfade -= d.xstep;
            if (d.xfade <= 0.0f) {
                d.xfade = 0.0f;
                d.clearing = true;
                d.verb.clear_begin();
            }
        } else if (d.xfade < 1.0f) {            // fading back in
            d.xfade = d.xfade + d.xstep < 1.0f ? d.xfade + d.xstep : 1.0f;
        }
        const float x = in[i];
        const float wet = d.clearing ? 0.0f : d.verb.process(x);
        out[i] = d.dry_cur * x + d.wet_cur * d.xfade * wet;
    }
    d.verb.block_end();
}
