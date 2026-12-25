// SPDX-License-Identifier: GPL-3.0-or-later
// ui.cpp: the screen. One knob per parameter, four to a page.
//
//   SELECTOR  turn: move the selection       click: next page
//   CUSTOMIZE turn: change the selected      click: press it     long press: reset it
//
// Page 1 shows the mode's name in place of the MODE knob's number; in Shimmer the two damping
// knobs are labelled AIR and SHIMMER.
#include "ui.h"

#include "reverb.h"

// The mode the MODE knob points at.
static uint32_t mode_index(float v)
{
    const uint32_t m = v > 0.0f ? (uint32_t)(v + 0.5f) : 0u;
    return m < mv::kModeCount ? m : mv::kModeCount - 1u;
}

// Knob `i` at place `at`: four places to a page, side by side.
static void place_knob(Screen &s, uint32_t i, uint32_t at)
{
    s.knob[i].init(46 + 76 * (int32_t)(at % 4u), 84, kParams[i].name, kParams[i].min,
                   kParams[i].max, kParams[i].def, kParams[i].unit);
    if (i == P_RATE || (kParams[i].min > 0.0f && kParams[i].max >= 20.0f * kParams[i].min)) {
        s.knob[i].log_scale();    // a wide positive range reads better on a log scale
    }
    if (i == P_MODE) {
        s.knob[i].step(1.0f).decimals(0);
    }
    s.form.add(&s.knob[i], (int)(at / 4u));
}

void screen_init(Screen &s, const char *title)
{
    s.form.init(title);
    for (uint32_t i = 0; i < P_COUNT; ++i) {
        place_knob(s, i, i);
    }
    s.form.settle();
}

void screen_set(Screen &s, uint32_t index, float value)
{
    if (index < P_COUNT) {
        s.knob[index].set(value);
    }
}

void screen_tick(Screen &s)
{
    // The two damping knobs' names in this mode: in a mode with a shimmer, HF DAMP is AIR and
    // LF DAMP the shimmer amount (dsp.cpp). (The host's own parameter list shows the names
    // from params.h, which cannot change with the mode, and cuts long ones short.)
    const bool shim = mv::kModes[mode_index(s.knob[P_MODE].value())].sh.ratio > 0.0f;
    s.knob[P_HF_DAMP].label_ = shim ? "AIR" : "HF DAMP";
    s.knob[P_LF_DAMP].label_ = shim ? "SHIMMER" : "LF DAMP";
    s.form.tick();
}

void screen_draw(const Screen &s, const resona_ui *ui)
{
    s.form.draw(ui);
    if (s.form.page() == 0) {   // the mode's name in place of the MODE knob's number
        const char *const name = mv::kModeNames[mode_index(s.knob[P_MODE].value())];
        uint32_t width = 0;
        for (; width < 12u && name[width]; ++width) {
        }
        ui->rect(ui->ctx, 8, 115, 76, 18, resona::ui::col::BG);
        ui->text(ui->ctx, 46 - (int32_t)width * 3, 119, 1, resona::ui::col::INK, name);
    }
}

int screen_event(Screen &s, const resona_event &e)
{
    return s.form.handle(e);
}

float screen_value(const Screen &s, uint32_t index)
{
    return s.knob[index].value();
}
