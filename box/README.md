# Multiverb App

Turns the Resona Box into a dedicated Multiverb reverb pedal. Pick a reverb from a list:
four plates, seven rooms and halls, a spring, a cloud and a shimmer. Then adjust it with
large controls on two pages. Each reverb remembers its own settings. Over MIDI,
Program Change picks the reverb and CCs set the controls, and the **Multiverb Editor** shows
everything on a computer or phone screen.

## The reverbs

| Reverb | Sound |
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
| Shimmer | A swelling, even reverb (about 2.7 s at the default settings) with a glowing halo an octave above your notes, and fainter ones two and three octaves up, that rise slowly as the tail rings. It has one more control, **SHIMMER** (how much halo there is), and TONE also sets the brightness of the halo. MOTION adds a slow vibrato to the halo. |

The times are at the default settings; DECAY and SIZE change them in every reverb. All reverbs
are level-matched, so the same MIX gives about the same amount of reverb in each.

## How to use it

1. Install the **Multiverb** effect pack (`org.vard.multiverb`), version 0.9.0 or later, on your Box first. This App
   plays it. Without it the guitar plays dry and the screen says **NO PACK**.
2. Install this App. The Box starts in it, on the reverb you used last.
3. **Choose a reverb:** hold the top encoder (SELECTOR) to open the reverb list. Turn it to move
   through the list, and push it to choose a reverb. The control panel then opens.
4. **Adjust it:** turn the top encoder to pick a control. Push it, turn it to change the value,
   then push it again when you are done. You can also turn the footswitch encoder: it changes
   the chosen control straight away.
5. Press the footswitch to switch the reverb on or off.
6. **MIDI:** choose **MIDI** at the end of the reverb list to set the channel and see which
   messages do what (see [MIDI](#midi) below).

This App replaces the Box's usual screens. While it is installed there is no preset browsing,
no settings pages and no factory chain (amp, NAM, cab). Installing another App, such as the
factory App, brings them back.

Everything is saved automatically about a second and a half after you stop turning: each
reverb's settings, the reverb that is playing and the on/off state. They come back the next
time you power on. Switching to another reverb and back brings back its settings as you left
them.

USB and Bluetooth audio still play through to the output.

## Controls

| Control | Reverb list | Control panel |
| --- | --- | --- |
| SELECTOR (top) turn | Move through the reverbs | Pick a control (amber frame). Going past the fourth control moves to the other page. While editing, change the value |
| SELECTOR push | Choose the highlighted reverb and open its panel | Start editing the chosen control (its tile turns amber); push again to finish |
| SELECTOR hold | Back to the panel without changing the reverb | Open the reverb list |
| Footswitch (ENC2) press | Reverb on / off | Reverb on / off (bypass: the guitar plays dry). It switches as soon as the switch goes down |
| Footswitch (ENC2) turn | Move through the reverbs | Change the chosen control |

In the list, the reverb that is playing has a cyan dot. On the panel, the reverb's name at the
top has a small arrow: hold the top encoder to open the list. The two small squares at the top
show which page you are on.

| On screen | What it does |
| --- | --- |
| MIX | How much reverb you hear against the dry guitar, 0–100 % |
| DECAY | How long the reverb lasts, 0–10 |
| TONE | Dark to bright, 0–10. 5 is warm; lower softens the treble and makes it die sooner, higher opens the tail up |
| SIZE | Size of the space, ×0.5 to ×2. A larger size also lengthens the decay |
| PRE-DELAY | Gap before the reverb starts, 0–300 ms. It moves in 1 ms steps up to 50 ms, then in 5 ms steps |
| MOTION | Depth of the slow movement in the tail, 0–10 (0 = still, 3 = clean, higher = richer) |
| RATE | Speed of that movement, ×0.25 to ×4 of the reverb's own speed |

The first page has MIX, DECAY, TONE and SIZE; the second PRE-DELAY, MOTION and RATE. In **Shimmer**
the first page has **SHIMMER** in place of SIZE, which moves to the second page:

| On screen | What it does |
| --- | --- |
| SHIMMER | How much of the octave-up shimmer is fed back into the reverb, 0–10. Above 8 the octaves also build up strongly |
| TONE | In Shimmer it also sets the brightness of the shimmer |
| MOTION | In Shimmer it also adds a gentle vibrato to the shimmer |

The status box at the top right shows **ON**, **BYPASS** or **NO PACK**. In the Resona Lab
preview it shows **PREVIEW**: the preview runs the screens and controls, but the reverb itself
only plays on the Box.

## MIDI

The App listens on USB MIDI, Bluetooth MIDI and the MIDI jack (where your Box has one), on
the Box's MIDI channel. Set the channel on the **MIDI** page: choose **MIDI** under SETUP at the
end of the reverb list, turn either encoder to change it (OMNI or 1–16), and push or hold the top
encoder to go back. It is the Box's own MIDI channel setting, so it is kept when you power off.

| Message | What it does |
| --- | --- |
| Program Change 1–14 | Chooses the reverb, in list order: 1 Warm Plate … 4 Silver Plate, 5 Small Room … 11 Slapback, 12 Spring, 13 Cloud, 14 Shimmer. It plays with its own saved settings |
| CC 14 | MIX |
| CC 15 | DECAY |
| CC 16 | SIZE |
| CC 17 | PRE-DELAY |
| CC 18 | TONE |
| CC 19 | SHIMMER (in Shimmer only) |
| CC 20 | MOTION |
| CC 21 | RATE |
| CC 22 | Reverb on / off: 64–127 on, 0–63 bypass |
| CC 23 | Chooses the reverb by value: 0 Warm Plate … 13 Shimmer |

CC values 0–127 cover each control's whole range. CCs act on the reverb that is playing, and
the change is saved with it, just as if you had turned the knob. Programs are counted from 1,
as most controllers show them; if yours counts from 0, Program 0 is Warm Plate.

## Editor

The Multiverb Editor shows the whole pedal on a computer or phone: the reverbs as buttons,
the controls as large knobs, on/off and the MIDI channel. It follows the Box both ways:
turn a knob on the Box and the editor follows, and what you change in the editor is saved on
the Box as usual.

**Open the editor: https://vardelean.github.io/resona-multiverb/** (add `?demo=1` to the
address to try it without a Box).

- **Computer:** connect the Box by USB and open the editor in Chrome or Edge (they have Web
  MIDI). Click **Connect** and allow MIDI access. Close Resona Lab or any other program that
  uses the Box's MIDI port first: on Windows only one program can use it at a time.
- **Phone:** open the editor in the companion app and connect the Box over Bluetooth there.

Drag a knob up or down to turn it (hold Shift for fine steps), or use the mouse wheel or the
arrow keys. Click a reverb to switch to it, and **ON** to bypass. The editor needs Multiverb App
0.4.0 or later on the Box.

## Changes

- 0.4.0: One TONE control (dark to bright) replaces HF DAMP and LF DAMP, and sits on the first page. SHIMMER only shows in Shimmer, where TONE replaces AIR. MIDI: CC 18 is TONE, CC 19 SHIMMER. Needs Multiverb 0.9.0, which sounds warmer and cleaner. Your saved settings are carried over.
- 0.3.1: The page lists the fourteen reverbs and what each sounds like.
- 0.3.0: The Multiverb Editor (computer and phone) controls the App and follows it.
- 0.2.0: MIDI control: Program Change chooses the reverb, CC 14–23 set the controls, on/off and the reverb. New MIDI page (SETUP at the end of the reverb list) to set the channel.
- 0.1.0: First version.

## License

GPL-3.0. See [LICENSE](LICENSE). Built against the Resona SDK (GPL-3.0).
