# Multiverb: Multi-Mode Reverb for RESONA BOX

![Multiverb](dsp/images/cover.png)

A reverb Sound Module for the LIVTRA RESONA BOX with fourteen modes: Warm, Long, Short and
Silver Plate, Small Room, Large Room, Studio, Hall, Large Hall, Cavern, Slapback, Spring, Cloud
and Shimmer.

All modes share one engine: a pre-delay, up to eight early-reflection taps, four input
diffusers and an eight-line feedback delay network with separate decay times for the low,
mid and high bands. Spring adds a loop of dispersive all-passes for its chirping echoes;
Shimmer adds an octave-up pitch shifter in the feedback. All modes are level-matched.

Controls: Mode, Pre-delay, Decay, Size, Mix, HF Damp, LF Damp, Motion and Rate (in Shimmer,
HF Damp is Air and LF Damp is Shimmer). See [dsp/README.md](dsp/README.md) for what each mode
and control does.

**Multiverb App** (`box/`) turns the Box into a dedicated Multiverb pedal: choose a reverb
from a list, then adjust it on two pages of large controls; every reverb keeps its own
settings. See [box/README.md](box/README.md).

**Multiverb Editor** (`box/controller/`): the whole pedal on a computer or phone screen, over
MIDI. Open it in Chrome or Edge with the Box connected by USB:
https://vardelean.github.io/resona-multiverb/ (add `?demo=1` to try it without a Box).

## Repository Structure

```
dsp/      Sound Module (org.vard.multiverb)
          src/reverb.h   the reverb engine and the voicing of each mode
          src/dsp.cpp    the controls mapped onto the engine, and the dry/wet mix
box/      Box App (org.vard.multiverb-app): reverb list and control panel
          src/app.cpp
          controller/   the Multiverb Editor (web and mobile)
LICENSE
```

## Building from Source

```sh
cd dsp
resona-lab build .
resona-lab check .
resona-lab pack build .        # -> dsp/build/org-vard-multiverb.rpk

cd ../box
resona-lab app build .         # -> box/build/org-vard-multiverb-app.rpk
```

Requires LIVTRA Creator Lab with the Resona SDK 1.0.0 (Platform API 1, RBX1 target).

## License

GPL-3.0. See [LICENSE](LICENSE). Built against the Resona SDK (GPL-3.0).
