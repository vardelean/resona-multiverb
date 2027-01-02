# Multiverb

A reverb for the RESONA BOX with fourteen modes: four plates, rooms, halls, a studio, a stone
cavern, a slapback, a spring, a cloud and a shimmer. All modes are
level-matched, so the same Mix gives about the same amount of reverb in every mode.

| Mode | Sound |
| --- | --- |
| Warm Plate | A smooth plate with a full low-mid, a gently darkening top and a slow, subtle movement in the tail. About two seconds at the default settings. |
| Long Plate | The Warm Plate, ringing about 1.7 times as long, with a little more movement. |
| Short Plate | A smaller, tighter Warm Plate that builds up faster and dies in under half the time. |
| Silver Plate | A lighter, brighter-sounding plate: the deep bass is cut, so the tail sits in the mids. It rings longer than Warm Plate at the same Decay. |
| Small Room | A lively small room, about 0.8 s, with a quick cluster of early reflections and a soft top. |
| Large Room | A big room, about 3 s in the mids, that blooms over its first 40 ms; the lows and highs die sooner than the mids. |
| Studio | A studio ambience of about 1.5 s: a 60 ms gap, then clear early reflections and an open tail that softens as it fades. |
| Hall | A mid-size hall, about 2.7 s, full in the bass and soft on top, with early reflections close behind the note. |
| Large Hall | A large concert hall, about 8 s, with a 48 ms gap, distinct early reflections and a long tail that darkens as it fades. |
| Cavern | A huge stone space: about 11 s in the mids and even longer in the bass, a strong first reflection after about 50 ms and a dark tail. |
| Slapback | A short room with strong slap echoes around 37–45 ms behind the note. |
| Spring | A spring reverb: a train of chirping, "boingy" echoes every 14 ms, where the highs arrive later than the lows, then a smooth tail about 3 s long. The tone is mid-focused, with little deep bass or top end. |
| Cloud | A soft, dense wash that swells in about 60 ms after the note and floats for about 5 s, warmest in the mids, with no distinct echoes. |
| Shimmer | A swelling, even reverb (about 2.7 s at the default settings) with a glowing halo an octave above your notes, and fainter ones two and three octaves up, that rise slowly as the tail rings. The Shimmer knob sets how much halo there is, and Tone its brightness. Motion adds a slow vibrato to the halo. |

The times are at the default settings; Decay and Size change them in every mode.

## How to use it

1. Install it on your Resona Box.
2. Pick a mode with MODE. At the default settings each mode sounds as described above. Start
   with Mix around 20 %, set the length with Decay, then make it darker or brighter with
   Tone.
3. Use Pre-delay to keep your picking clear in front of the reverb, and Size to change how
   close or spacious the space sounds.

Page 1 has the knobs to reach for while playing: Mode, Decay, Tone and Mix. Click to reach page 2
with Size, Pre-delay, Motion and Rate, and again for page 3 with Shimmer, which only the Shimmer
mode uses. Changing the mode fades the reverb out and back in within a fraction of a second;
your dry signal is not interrupted. All knobs keep their settings when you change the mode.

## Controls

| Control | What it does |
| --- | --- |
| Mode | One of the fourteen modes above. |
| Pre-delay | 0–300 ms of extra time before the reverb starts. At 0 a plate still takes a moment (about 14 ms) to build up; Studio, Hall, Large Hall, Cavern, Cloud and Shimmer have their own gap, and Pre-delay adds to it. |
| Decay | 0–10. How long the reverb rings, in Warm Plate at Size x1: about 0.8 s at 5, 1.5 s at 7 and 13 s at 10; at 0 only a short burst of reflections is left. Multiply by Size for the actual time. The other modes have their own length at the default 7.1 and change it in the same proportion (a long hall at 10 can ring for a minute). Even at 10 the treble still dies away, so long settings stay clear. Spring has a gentler range, like a real spring tank: about 1 s at 0, 2.7 s at 5 and 4 s at 10 (at the default Size). Cloud: about 1.3 s at 0, 3.7 s at 5 and 12 s at 10. |
| Size | x0.5–x2. Smaller sounds tighter and closer, larger more spacious, with wider-spaced echoes and early reflections. A larger space also rings longer: the decay time grows with Size (twice as long at x2 as at x1). In Spring, Size sets the length of the spring: the echoes come closer together or further apart. |
| Mix | 0–100 %. How much reverb is added. Up to about 50 % the dry signal stays at full level and only the reverb rises; above that the dry signal fades out, and at 100 % you hear only the reverb. |
| Tone | 0–10, dark to bright. At 5 the reverb is warm and sits behind your playing. Lower makes it darker: the treble is softened and dies away sooner. Higher opens it up, until at 10 the highs ring on for a bright, airy tail. In Shimmer it also sets the brightness of the halo. |
| Shimmer | 0–10, in the Shimmer mode only: how much octave halo there is. 0 is none; above 8 the octaves also build up, until at 10 they are nearly as loud as your notes and ring on. |
| Motion | 0–10. Slow movement in the tail that keeps it smooth and alive. 0 is none (the tail gets more metallic); 3, the default, is clean and steady; higher settings get richer and more chorus-like, and the highest add some roughness. In Shimmer it also sets a slow vibrato on the octave halo. |
| Rate | x0.25–x4. How fast that movement is: x1 is each mode's own speed, x0.25 a quarter of it (slow, wide swells), x4 four times (a faster shimmer). In Shimmer, x1 is a vibrato of about 0.6 per second. |

## Changes

- 0.9.0: A warmer, cleaner reverb: all modes are softer on top, tails are smoother with less roughness, and Hall, Large Room and Studio have more bass. One Tone knob (dark to bright) replaces HF Damp and LF Damp. Shimmer has its own knob, and Tone replaces Air. Motion now starts at 3. The knobs you need while playing are on page 1. Presets saved with an older version need Tone set again.
- 0.8.0: Shimmer reworked: a smoother, less grainy halo that rises more gradually; in Shimmer the HF Damp knob is now Air (the halo's brightness), and Motion adds a vibrato to the halo. New Rate knob (page 3) for the speed of the movement in every mode. Silver Plate is a little brighter (its treble rings longer).
- 0.7.0: New mode: Shimmer (octave up). In Shimmer, the LF Damp knob sets the amount of shimmer.
- 0.6.0: New mode: Cloud. Pre-delay now goes up to 300 ms.
- 0.5.1: Spring has a stronger, longer "boing": its chirping echoes bounce on for longer. Less memory used, so Multiverb loads next to any preset.
- 0.5.0: New mode: Spring.
- 0.4.1: Fix: changing the mode on the box switched the reverb off until the preset was reloaded.
- 0.4.0: Seven new modes: Small Room, Large Room, Studio, Hall, Large Hall, Cavern and Slapback. All modes are level-matched. Pre-delay moved to page 1, right after Mode; Mix moved to page 2.
- 0.3.0: Four modes: Warm Plate (the former Plate 1), Long Plate, Short Plate and Silver Plate. New Motion knob, and a less regular movement in the tail. The controls are reordered: Mode, Decay, Size and Mix on page 1.
- 0.2.0: Decay, Size, HF Damp, LF Damp and Mix behave like a real plate: the decay grows with Size, Decay 10 no longer runs away, and Mix adds reverb without dropping the dry signal. New defaults.
- 0.1.0: First version: the Plate 1 mode.

## License

GPL-3.0. See [LICENSE](LICENSE). Built against the Resona SDK (GPL-3.0).
