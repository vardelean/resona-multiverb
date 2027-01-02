// SPDX-License-Identifier: GPL-3.0-or-later
// Multiverb App: the Resona Box as a dedicated Multiverb reverb pedal.
//
//   - runs the Multiverb pack (org.vard.multiverb, built from ../dsp) in the App's own effect
//     graph: Guitar -> Multiverb -> Output; USB and Bluetooth play through
//   - two screens: a list of the reverbs, and a panel with the chosen reverb's controls on two
//     pages of four
//   - each reverb keeps its own settings; everything is saved automatically
//   - MIDI (USB, Bluetooth, MIDI jack): Program Change chooses the reverb, CCs set the controls,
//     on the Box's MIDI channel; a MIDI page shows the channel and the map
//   - an editor (web page or phone) speaks the SysEx protocol below and is sent the state
//     whenever it changes
//   - without the pack installed, plays the guitar dry and says why on the screen
//
// Encoder 1 (SELECTOR, top):
//   list:  turn = move through the reverbs, click = choose one, hold = back to the panel
//   MIDI page: turn = MIDI channel, click or hold = back to the list
//   panel: turn = choose a control (pages follow), or change it while editing
//          click = start / finish editing, hold = open the list
// Encoder 2 (footswitch): press = effect on/off (bypass), as the switch goes down;
//   turn = change the chosen control directly (panel), move through the list, or the channel
#include <resona/platform.h>
#include <resona/ui.h>
#include <resona/effects.hpp>

// The pack's parameter table (names, ranges, defaults, units): one source of truth.
#include "../../dsp/src/params.h"

namespace {

const resona_platform *P;
resona::Effects g_fx;
resona_effect_handle g_verb;

constexpr const char *kPackId = "org.vard.multiverb";
// Used only when several versions of the pack are installed and the plain ID is ambiguous.
// Keep it equal to "version" in ../dsp/resona.project.json.
constexpr const char *kPackVersion = "0.9.0";

constexpr uint32_t kTimerSave = 1;
constexpr uint32_t kSaveDelayMs = 1500;      // write storage once the knob has rested
constexpr uint32_t kStoreMagic = 0x4D565242;  // 'MVRB'
constexpr uint32_t kStoreVersion = 2;

// The reverbs, in the pack's MODE order, and the groups the list shows them in.
constexpr uint32_t kModes = 14;
const char *const kModeName[kModes] = {
    "WARM PLATE", "LONG PLATE", "SHORT PLATE", "SILVER PLATE", "SMALL ROOM", "LARGE ROOM",
    "STUDIO", "HALL", "LARGE HALL", "CAVERN", "SLAPBACK", "SPRING", "CLOUD", "SHIMMER"};
constexpr uint32_t kShimmer = 13;

// The list: the reverbs, then the MIDI page.
constexpr uint32_t kMidiItem = kModes;
constexpr uint32_t kItems = kModes + 1;
constexpr uint32_t kGroups = 4;
const char *const kGroupName[kGroups] = {"PLATES", "ROOMS AND HALLS", "SPECIAL", "SETUP"};
const uint8_t kGroupFirst[kGroups + 1] = {0, 4, 11, kModes, kItems};

const char *item_name(uint32_t i) { return i < kModes ? kModeName[i] : "MIDI"; }

// MIDI: CCs kCcFirst.. set these controls (the same in every reverb), then on/off and the reverb.
constexpr uint8_t kCcFirst = 14;
constexpr uint32_t kCcControls = 8;
const uint8_t kCcParam[kCcControls] = {P_MIX, P_DECAY, P_SIZE, P_PREDELAY,
                                       P_TONE, P_SHIMMER, P_MOTION, P_RATE};
constexpr uint8_t kCcOnOff = kCcFirst + kCcControls;   // 64-127 on, 0-63 bypass
constexpr uint8_t kCcReverb = kCcOnOff + 1;            // 0-13: the reverb, in list order

// Editor protocol, SysEx: F0 7D 4D 56 <version> <command> <data...> F7 (7D: non-commercial ID).
//   editor -> box: 01 hello (the box answers with the state and keeps the editor informed)
//                  02 p v0 v1 v2: set parameter p (1..8, the order of params.h) of the playing
//                     reverb to v / 100, v = v0 | v1 << 7 | v2 << 14
//                  03 m: reverb m (0..13)   04 b: on (1) / bypass (0)   05 c: MIDI channel (0 = omni)
//   box -> editor: 10 m on ch, then parameters 1..8 of the playing reverb as v0 v1 v2 each
constexpr uint8_t kSxId[3] = {0x7D, 0x4D, 0x56};   // 'M' 'V'
constexpr uint8_t kSxVersion = 1;
constexpr uint8_t kSxHello = 0x01, kSxSet = 0x02, kSxMode = 0x03, kSxOn = 0x04, kSxChannel = 0x05;
constexpr uint8_t kSxState = 0x10;
constexpr uint32_t kSxStateLen = 4 + 2 + 3 + 3 * (P_COUNT - 1) + 1;
constexpr uint32_t kSxIntervalMs = 33;   // at most this often, while something changes

// The panel: the controls on two pages of four, in the order shown, the ones to reach for while
// playing first. Shimmer has one more than the others.
constexpr uint32_t kSlotsMax = 8;
constexpr uint32_t kPerPage = 4;
const uint8_t kLayout[kSlotsMax - 1] = {P_MIX, P_DECAY, P_TONE, P_SIZE,
                                        P_PREDELAY, P_MOTION, P_RATE};
const uint8_t kLayoutShimmer[kSlotsMax] = {P_MIX, P_DECAY, P_TONE, P_SHIMMER,
                                           P_SIZE, P_PREDELAY, P_MOTION, P_RATE};

// How far one detent moves each parameter, in its own units, and the decimals shown.
// RATE moves in equal ratios instead (kRateSteps detents per doubling).
const float kStep[P_COUNT] = {1.0f, 1.0f, 0.1f, 0.02f, 1.0f, 0.1f, 0.1f, 0.1f, 0.0f};
const uint8_t kDecimals[P_COUNT] = {0, 0, 1, 2, 0, 1, 1, 1, 2};
constexpr float kRateSteps = 8.0f;

struct Saved {
    uint32_t magic, version;
    float value[kModes][P_COUNT];   // every reverb's own settings (P_MODE unused)
    uint8_t mode, on, slot, reserved;
};

enum Screen : int { kPanel, kList, kMidi };

struct State {
    Saved s;
    int owned;              // the App owns audio (effects_begin succeeded)
    int ready;              // Multiverb runs in the graph
    int error;              // why not, when not ready
    int screen;             // kPanel, kList or kMidi
    int editing;            // panel: Encoder 1 turns change the chosen control
    uint32_t cursor;        // list: the highlighted item
    int32_t scroll;         // list: the first entry shown
    int map[P_COUNT];       // our parameter -> the pack's parameter index
    int32_t midi_ch;        // the Box's MIDI channel: 0 = omni, 1..16
    int ed_active;          // an editor said hello: keep it informed
    uint32_t ed_port;       // where it is (RESONA_MIDI_*)
    int ed_pending;         // the state changed since it was last sent
    uint32_t ed_wait_ms;    // time left before the next send
    int dirty;
};

// Colours, from the logo: amber for what you are touching, cyan for what is playing.
const uint16_t kBg = RESONA_RGB(8, 10, 16);
const uint16_t kTile = RESONA_RGB(20, 24, 34);
const uint16_t kTileSel = RESONA_RGB(34, 30, 22);
const uint16_t kTileEdit = RESONA_RGB(58, 42, 14);
const uint16_t kInk = RESONA_RGB(232, 227, 211);
const uint16_t kDim = RESONA_RGB(84, 90, 108);
const uint16_t kFaint = RESONA_RGB(44, 50, 64);
const uint16_t kTrack = RESONA_RGB(78, 88, 112);
const uint16_t kAmber = RESONA_RGB(255, 160, 0);
const uint16_t kCyan = RESONA_RGB(39, 206, 212);
const uint16_t kRed = RESONA_RGB(240, 70, 60);

constexpr int32_t kScreenW = 320, kScreenH = 172;
constexpr int32_t kHeaderH = 24;

bool streq(const char *a, const char *b)
{
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}

float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
int32_t iround(float v) { return (int32_t)(v >= 0.0f ? v + 0.5f : v - 0.5f); }
bool near(float a, float b) { return a - b < 0.01f && b - a < 0.01f; }
bool finite(float v) { return v == v && v > -1e30f && v < 1e30f; }

// 2^x for the RATE steps, without a maths library (|x| is small).
float exp2f_small(float x)
{
    float r = 1.0f;
    while (x >= 1.0f) { r *= 2.0f; x -= 1.0f; }
    while (x < 0.0f) { r *= 0.5f; x += 1.0f; }
    // 2^x on [0, 1): a cubic, within 0.01 %.
    return r * (1.0f + x * (0.6951786f + x * (0.2261485f + x * 0.0782764f)));
}

float log2f_small(float v)
{
    float e = 0.0f;
    while (v >= 2.0f) { v *= 0.5f; e += 1.0f; }
    while (v < 1.0f) { v *= 2.0f; e -= 1.0f; }
    // log2 on [1, 2): inverse of the cubic above by two Newton steps.
    float x = v - 1.0f;
    for (int k = 0; k < 3; ++k) {
        const float p = 1.0f + x * (0.6951786f + x * (0.2261485f + x * 0.0782764f));
        const float d = 0.6951786f + x * (0.4522970f + x * 0.2348292f);
        x -= (p - v) / d;
    }
    return e + x;
}

const uint8_t *layout(uint32_t mode) { return mode == kShimmer ? kLayoutShimmer : kLayout; }
uint32_t slots(uint32_t mode) { return mode == kShimmer ? kSlotsMax : kSlotsMax - 1; }

uint32_t param_at(const State *st, uint32_t slot) { return layout(st->s.mode)[slot]; }

// Position of a value along its control's travel, 0..1 (RATE on a log scale).
float travel(uint32_t p, float v)
{
    if (p == P_RATE) {
        return clampf(log2f_small(v / kParams[p].min) / log2f_small(kParams[p].max / kParams[p].min), 0.0f, 1.0f);
    }
    return clampf((v - kParams[p].min) / (kParams[p].max - kParams[p].min), 0.0f, 1.0f);
}

// ---------------------------------------------------------------------------------------------
// Sound

void send_param(State *st, uint32_t p)
{
    if (!st->ready || st->map[p] < 0) return;
    const float v = p == P_MODE ? (float)st->s.mode : st->s.value[st->s.mode][p];
    P->effect_param_set(g_verb, (uint32_t)st->map[p], v);
}

// The reverb first, then its settings.
void send_all(State *st)
{
    for (uint32_t p = 0; p < P_COUNT; ++p) send_param(st, p);
}

// Guitar through Multiverb when it runs and is on; otherwise dry. USB and Bluetooth always play.
int route(State *st)
{
    if (!st->owned) return RESONA_ERR_STATE;
    const bool wet = st->ready && st->s.on;
    const uint32_t src = wet ? (uint32_t)g_verb : resona::Effects::Guitar;
    g_fx.clear_routes();
    if (wet) g_fx.connect(resona::Effects::Guitar, g_verb, 1.0f, 0, 0);
    g_fx.output(src);
    g_fx.capture(src);
    g_fx.connect(resona::Effects::Usb, resona::Effects::Output, 1.0f, 0, 0);
    g_fx.connect(resona::Effects::Usb, resona::Effects::Output, 1.0f, 1, 1);
    g_fx.connect(resona::Effects::Bluetooth, resona::Effects::Output, 1.0f, 0, 0);
    g_fx.connect(resona::Effects::Bluetooth, resona::Effects::Output, 1.0f, 1, 1);
    const int rc = g_fx.commit();
    if (rc) P->log("multiverb app: graph commit failed");
    return rc;
}

void map_params(State *st)
{
    resona_effect_info info = {};
    info.version = RESONA_EFFECTS_VERSION;
    info.size = sizeof info;
    const uint32_t count = g_fx.info(g_verb, &info) == RESONA_OK ? info.param_count : 0u;
    for (uint32_t i = 0; i < P_COUNT; ++i) {
        st->map[i] = -1;
        for (uint32_t j = 0; j < count && j < 32u; ++j) {
            resona_effect_param pi;
            if (g_fx.param_info(g_verb, j, &pi) == RESONA_OK && streq(pi.name, kParams[i].name)) {
                st->map[i] = (int)j;
                break;
            }
        }
    }
}

void setup_audio(State *st)
{
    if (!st->owned) {
        const int rc = g_fx.begin(P);
        if (rc) { st->error = rc; return; }
        st->owned = 1;
    }
    if (!g_verb) {
        g_fx.clear_error();
        g_verb = g_fx.pack(kPackId);
        if (!g_verb && g_fx.error() == RESONA_ERR_PACK_AMBIGUOUS) {
            g_fx.clear_error();
            g_verb = g_fx.pack(kPackId, kPackVersion);
        }
        if (!g_verb) st->error = g_fx.error();
        g_fx.clear_error();
    }
    st->ready = g_verb != 0;
    if (st->ready) {
        st->error = 0;
        map_params(st);
        send_all(st);
    }
    const int rc = route(st);
    if (rc && st->ready) { st->ready = 0; st->error = rc; route(st); }
    P->log(st->ready ? "multiverb app: Multiverb running" : "multiverb app: Multiverb pack not available, dry");
}

// ---------------------------------------------------------------------------------------------
// Storage

void defaults(Saved &s)
{
    s.magic = kStoreMagic;
    s.version = kStoreVersion;
    for (uint32_t m = 0; m < kModes; ++m) {
        for (uint32_t p = 0; p < P_COUNT; ++p) s.value[m][p] = kParams[p].def;
    }
    s.mode = 0;
    s.on = 1;
    s.slot = 0;
    s.reserved = 0;
}

// Settings saved by App 0.3 (version 1): TONE was HF DAMP (the other way round; in Shimmer, AIR)
// and SHIMMER was LF DAMP outside Shimmer. A control left at its old default takes the new one.
void upgrade(Saved &s)
{
    for (uint32_t m = 0; m < kModes; ++m) {
        float *v = s.value[m];
        const float hf = v[P_TONE];
        v[P_TONE] = near(hf, 4.8f) ? kParams[P_TONE].def : (m == kShimmer ? hf : 10.0f - hf);
        if (m != kShimmer) v[P_SHIMMER] = kParams[P_SHIMMER].def;
        if (near(v[P_MOTION], 6.7f)) v[P_MOTION] = kParams[P_MOTION].def;
    }
    s.slot = 0;   // the controls have moved
    s.version = kStoreVersion;
}

void load(State *st)
{
    Saved s;
    if (P->app_store_read(0, &s, sizeof s) != RESONA_OK || s.magic != kStoreMagic ||
        (s.version != 1 && s.version != kStoreVersion)) {
        defaults(st->s);
        return;
    }
    if (s.version == 1) upgrade(s);
    for (uint32_t m = 0; m < kModes; ++m) {
        for (uint32_t p = 0; p < P_COUNT; ++p) {
            const float v = s.value[m][p];
            s.value[m][p] = finite(v) ? clampf(v, kParams[p].min, kParams[p].max) : kParams[p].def;
        }
    }
    if (s.mode >= kModes) s.mode = 0;
    s.on = s.on ? 1 : 0;
    if (s.slot >= slots(s.mode)) s.slot = 0;
    st->s = s;
}

void save_later() { P->timer_start(kTimerSave, kSaveDelayMs, 1); }

// ---------------------------------------------------------------------------------------------
// Drawing

void text_center(const resona_ui *ui, int32_t cx, int32_t y, uint32_t scale, uint16_t c, const char *t)
{
    ui->text(ui->ctx, cx - resona_ui_text_width(scale, t) / 2, y, scale, c, t);
}

// "6.5", "1.34", "120": the value at its parameter's precision, without float formatting.
void format_value(uint32_t p, float v, char *out, uint32_t cap)
{
    const uint32_t d = kDecimals[p];
    if (d == 0) { P->format(out, cap, "%d", (int)iround(v)); return; }
    const int32_t scale = d == 1 ? 10 : 100;
    const int32_t n = iround(v * (float)scale);
    const int32_t a = n < 0 ? -n : n;
    if (d == 1) P->format(out, cap, "%s%d.%d", n < 0 ? "-" : "", (int)(a / scale), (int)(a % scale));
    else P->format(out, cap, "%s%d.%02d", n < 0 ? "-" : "", (int)(a / scale), (int)(a % scale));
}

const char *unit_of(uint32_t p)
{
    if (p == P_PREDELAY) return "MS";
    if (p == P_SIZE || p == P_RATE) return "X";
    return kParams[p].unit;
}

// The status chip at the top right: ON, BYPASS, NO PACK, or PREVIEW. Lab's preview cannot load
// packs and answers UNSUPPORTED; the Box answers PACK_ID when the Sound Module is missing.
bool previewing(const State *st) { return !st->ready && st->error == RESONA_ERR_UNSUPPORTED; }

void draw_chip(const State *st, const resona_ui *ui)
{
    const bool preview = previewing(st);
    const char *chip = preview ? "PREVIEW" : (!st->ready ? "NO PACK" : (st->s.on ? "ON" : "BYPASS"));
    const uint16_t cc = preview ? kDim : (!st->ready ? kRed : (st->s.on ? kCyan : kDim));
    ui->rect(ui->ctx, 248, 4, 68, 16, cc);
    text_center(ui, 282, 9, 1, kBg, chip);
}

void upper(char *s)
{
    for (; *s; ++s) if (*s >= 'a' && *s <= 'z') *s = (char)(*s - 'a' + 'A');
}

// When the pack is not running: one line at the bottom saying why.
void draw_problem(const State *st, const resona_ui *ui)
{
    if (st->ready) return;
    char msg[64];
    const bool preview = previewing(st);
    if (preview) {
        P->format(msg, sizeof msg, "LAB PREVIEW: THE REVERB ITSELF RUNS ON THE BOX");
    } else if (st->error == RESONA_ERR_PACK_ID) {
        P->format(msg, sizeof msg, "INSTALL THE MULTIVERB SOUND MODULE (%s)", kPackId);
    } else {
        P->format(msg, sizeof msg, "MULTIVERB PACK: %s", resona_error_string(st->error));
    }
    upper(msg);
    ui->rect(ui->ctx, 0, kScreenH - 11, kScreenW, 11, kBg);
    ui->text(ui->ctx, 6, kScreenH - 9, 1, preview ? kDim : kRed, msg);
}

// A small downward chevron: "this title opens a list".
void draw_chevron(const resona_ui *ui, int32_t x, int32_t y, uint16_t c)
{
    for (int32_t k = 0; k < 4; ++k) ui->rect(ui->ctx, x + k, y + k, 9 - 2 * k, 1, c);
}

// --- Panel ---------------------------------------------------------------------------------

constexpr int32_t kTileW = 158, kTileH = 71;
constexpr int32_t kTextW = 106;            // room for name and value, left of the ring
constexpr int32_t kRingX = 134, kRingY = 42, kRingR = 20;

void draw_tile(const State *st, const resona_ui *ui, uint32_t slot)
{
    const uint32_t p = param_at(st, slot);
    const uint32_t at = slot % kPerPage;
    const int32_t x = 1 + (int32_t)(at % 2) * 160, y = kHeaderH + 1 + (int32_t)(at / 2) * 73;
    const bool sel = slot == st->s.slot;
    const bool edit = sel && st->editing;
    const uint16_t acc = st->s.on ? (sel ? kAmber : kCyan) : kDim;
    const uint16_t ink = edit ? kAmber : (st->s.on ? kInk : kDim);
    const float v = st->s.value[st->s.mode][p];

    ui->rect(ui->ctx, x, y, kTileW, kTileH, edit ? kTileEdit : (sel ? kTileSel : kTile));
    if (sel) resona_ui_frame(ui, x, y, kTileW, kTileH, edit ? 3 : 2, kAmber);
    ui->text(ui->ctx, x + 8, y + 8, 2, sel ? kAmber : kDim, kParams[p].name);

    // A ring of dots from 7 to 5 o'clock, lit up to the value.
    const uint32_t lit = 1u + (uint32_t)iround(travel(p, v) * 16.0f);
    const int32_t cx = x + kRingX, cy = y + kRingY;
    const uint32_t dot = sel ? 5u : 4u;
    resona_ui_dots(ui, cx, cy, kRingR, kRingR, -135, 270, 17, 17, dot, kTrack);
    resona_ui_dots(ui, cx, cy, kRingR, kRingR, -135, 270, 17, lit, dot, acc);

    // The value, large, with its unit beside it (smaller when a long value needs the room).
    char buf[16];
    format_value(p, v, buf, sizeof buf);
    const char *unit = unit_of(p);
    const int32_t vy = y + 34, wv = resona_ui_text_width(3, buf);
    ui->text(ui->ctx, x + 8, vy, 3, ink, buf);
    if (unit[0]) {
        const uint32_t us = wv + 4 + resona_ui_text_width(2, unit) <= kTextW ? 2u : 1u;
        ui->text(ui->ctx, x + 8 + wv + 4, vy + 21 - 7 * (int32_t)us, us, kDim, unit);
    }
}

void draw_panel(const State *st, const resona_ui *ui)
{
    // Title: the reverb's name with a chevron, as on a drop-down.
    const char *name = kModeName[st->s.mode];
    ui->text(ui->ctx, 8, 5, 2, kAmber, name);
    draw_chevron(ui, 8 + resona_ui_text_width(2, name) + 7, 10, kAmber);

    const uint32_t page = st->s.slot / kPerPage;
    for (uint32_t pg = 0; pg < kSlotsMax / kPerPage; ++pg) {
        ui->rect(ui->ctx, 222 + (int32_t)pg * 10, 9, 6, 6, pg == page ? kAmber : kFaint);
    }
    for (uint32_t i = page * kPerPage; i < (page + 1) * kPerPage && i < slots(st->s.mode); ++i) draw_tile(st, ui, i);
}

// --- List ----------------------------------------------------------------------------------

// The list's rows: a heading before each group, then its reverbs. It scrolls by whole rows.
constexpr int32_t kRowH = 24, kHeadH = 18;
constexpr int32_t kListTop = kHeaderH + 2;
constexpr uint32_t kEntries = kGroups + kItems;

// Entry e of the list: a heading (returns -1 - group) or a reverb (returns its index).
int32_t entry(uint32_t e)
{
    for (uint32_t g = 0; g < kGroups; ++g) {
        if (e == 0) return -1 - (int32_t)g;
        --e;
        const uint32_t n = kGroupFirst[g + 1] - kGroupFirst[g];
        if (e < n) return (int32_t)(kGroupFirst[g] + e);
        e -= n;
    }
    return 0;
}

uint32_t entry_of(uint32_t m)
{
    uint32_t g = 0;
    while (g + 1 < kGroups && m >= kGroupFirst[g + 1]) ++g;
    return m + g + 1;
}

int32_t entry_h(uint32_t e) { return entry(e) < 0 ? kHeadH : kRowH; }

// The list ends above the bottom line when that line says the pack is missing.
int32_t list_bottom(const State *st) { return st->ready ? kScreenH : kScreenH - 12; }

// Scroll so the highlighted row is in view, with its group's heading when it is the first one.
void scroll_to_cursor(State *st)
{
    const uint32_t ec = entry_of(st->cursor);
    const uint32_t want = entry(ec - 1) < 0 ? ec - 1 : ec;
    if (want < (uint32_t)st->scroll) st->scroll = (int32_t)want;
    for (;;) {
        int32_t y = kListTop;
        for (uint32_t e = (uint32_t)st->scroll; e <= ec; ++e) y += entry_h(e);
        if (y <= list_bottom(st)) break;
        ++st->scroll;
    }
}

void draw_list(const State *st, const resona_ui *ui)
{
    ui->text(ui->ctx, 8, 5, 2, kAmber, "MULTIVERB");
    int32_t y = kListTop;
    uint32_t e = (uint32_t)st->scroll;
    for (; e < kEntries && y + entry_h(e) <= list_bottom(st); y += entry_h(e), ++e) {
        const int32_t id = entry(e);
        if (id < 0) {
            const char *name = kGroupName[-1 - id];
            const int32_t ty = y + 7;
            ui->text(ui->ctx, 10, ty, 1, kDim, name);
            const int32_t lx = 10 + resona_ui_text_width(1, name) + 6;
            ui->rect(ui->ctx, lx, ty + 3, 300 - lx, 1, kFaint);
            continue;
        }
        const uint32_t m = (uint32_t)id;
        const bool cur = m == st->cursor;
        const bool playing = m == st->s.mode;
        if (cur) {
            ui->rect(ui->ctx, 4, y + 1, 302, kRowH - 2, kTileSel);
            resona_ui_frame(ui, 4, y + 1, 302, kRowH - 2, 2, kAmber);
        }
        // The reverb that is playing: a cyan dot.
        if (playing) resona_ui_ellipse_fill(ui, 18, y + kRowH / 2, 4, 4, st->s.on ? kCyan : kDim);
        ui->text(ui->ctx, 32, y + 5, 2, cur ? kAmber : (playing ? kInk : kTrack), item_name(m));
    }

    // Scroll bar on the right: where the visible rows sit in the whole list.
    const int32_t h = list_bottom(st) - kListTop;
    const int32_t t0 = kListTop + h * st->scroll / (int32_t)kEntries;
    const int32_t t1 = kListTop + h * (int32_t)e / (int32_t)kEntries;
    ui->rect(ui->ctx, 312, kListTop, 3, h, kFaint);
    ui->rect(ui->ctx, 312, t0, 3, t1 - t0, kAmber);
}

// --- MIDI page -----------------------------------------------------------------------------

void draw_midi(const State *st, const resona_ui *ui)
{
    ui->text(ui->ctx, 8, 5, 2, kAmber, "MIDI");

    // The channel: the one thing to change here.
    const int32_t y = kHeaderH + 1;
    ui->rect(ui->ctx, 1, y, 318, 42, kTileSel);
    resona_ui_frame(ui, 1, y, 318, 42, 2, kAmber);
    ui->text(ui->ctx, 10, y + 15, 2, kAmber, "CHANNEL");
    char buf[8];
    if (st->midi_ch == 0) P->format(buf, sizeof buf, "OMNI");
    else P->format(buf, sizeof buf, "%d", (int)st->midi_ch);
    ui->text(ui->ctx, 110, y + 10, 3, kInk, buf);
    ui->text(ui->ctx, 214, y + 18, 1, kDim, "TURN TO CHANGE");

    // The map, for reference.
    char line[40];
    int32_t ty = y + 52;
    ui->text(ui->ctx, 10, ty, 1, kInk, "PROGRAM 1-14");
    ui->text(ui->ctx, 100, ty, 1, kDim, "CHOOSES THE REVERB (LIST ORDER)");
    ty += 16;
    for (uint32_t k = 0; k < kCcControls; ++k) {
        const uint32_t p = kCcParam[k];
        const int32_t x = k < 4 ? 10 : 165, yy = ty + (int32_t)(k % 4) * 13;
        P->format(line, sizeof line, "CC%d", (int)(kCcFirst + k));
        ui->text(ui->ctx, x, yy, 1, kInk, line);
        if (p == P_SHIMMER) P->format(line, sizeof line, "SHIMMER (IN SHIMMER)");
        else P->format(line, sizeof line, "%s", kParams[p].name);
        ui->text(ui->ctx, x + 30, yy, 1, kDim, line);
    }
    ty += 4 * 13 + 3;
    P->format(line, sizeof line, "CC%d", (int)kCcOnOff);
    ui->text(ui->ctx, 10, ty, 1, kInk, line);
    ui->text(ui->ctx, 40, ty, 1, kDim, "ON/OFF (64+ ON)");
    P->format(line, sizeof line, "CC%d", (int)kCcReverb);
    ui->text(ui->ctx, 165, ty, 1, kInk, line);
    ui->text(ui->ctx, 195, ty, 1, kDim, "REVERB 0-13");
}

void draw(State *st)
{
    uint16_t *px;
    uint32_t stride;
    resona_ui *ui = P->screen_begin(&px, &stride);
    if (!ui) return;

    ui->clear(ui->ctx, kBg);
    if (st->screen == kList) draw_list(st, ui);
    else if (st->screen == kMidi) draw_midi(st, ui);
    else draw_panel(st, ui);
    draw_chip(st, ui);
    draw_problem(st, ui);
    P->screen_present(0, 0, 0, 0);
    st->dirty = 0;
}

// ---------------------------------------------------------------------------------------------
// Input

void set_led(const State *st)
{
    P->led_set(st->editing && st->screen == kPanel ? RESONA_LED_EDIT
                                                   : (st->s.on ? RESONA_LED_OFF : RESONA_LED_BYPASS));
}

void adjust(State *st, int32_t detents)
{
    const uint32_t p = param_at(st, st->s.slot);
    float &v = st->s.value[st->s.mode][p];
    if (p == P_RATE) {
        const float n = (float)iround(log2f_small(v) * kRateSteps) + (float)detents;
        v = exp2f_small(n / kRateSteps);
    } else {
        // PRE-DELAY moves in 5 ms steps above 50 ms, so the long end is a few turns away.
        const float step = p == P_PREDELAY && v >= 50.0f ? 5.0f : kStep[p];
        const float snapped = (float)iround(v / step) * step;   // onto the step grid
        v = snapped + (float)detents * step;
    }
    v = clampf(v, kParams[p].min, kParams[p].max);
    send_param(st, p);
    save_later();
}

void choose_slot(State *st, int32_t detents)
{
    const int32_t n = (int32_t)st->s.slot + detents, last = (int32_t)slots(st->s.mode) - 1;
    st->s.slot = (uint8_t)(n < 0 ? 0 : (n > last ? last : n));
    save_later();
}

void move_cursor(State *st, int32_t detents)
{
    const int32_t n = (int32_t)st->cursor + detents;
    st->cursor = (uint32_t)(n < 0 ? 0 : (n >= (int32_t)kItems ? kItems - 1 : n));
    scroll_to_cursor(st);
}

void open_list(State *st)
{
    st->screen = kList;
    st->editing = 0;
    st->cursor = st->s.mode;
    st->scroll = 0;
    scroll_to_cursor(st);
}

// Switch to a reverb: it plays with its own remembered settings.
void set_mode(State *st, uint32_t m)
{
    if (m >= kModes || m == st->s.mode) return;
    st->s.mode = (uint8_t)m;
    if (st->s.slot >= slots(m)) st->s.slot = (uint8_t)(slots(m) - 1);
    send_all(st);
    save_later();
}

// The list's push: a reverb opens its panel, MIDI its page.
void choose_item(State *st, uint32_t i)
{
    if (i == kMidiItem) {
        st->screen = kMidi;
        return;
    }
    set_mode(st, i);
    st->screen = kPanel;
}

void set_channel(State *st, int32_t ch)
{
    ch = ch < 0 ? 0 : (ch > 16 ? 16 : ch);
    if (ch != st->midi_ch && P->setting_set(RESONA_SETTING_MIDI_CHANNEL, ch) == RESONA_OK) st->midi_ch = ch;
}

void change_channel(State *st, int32_t detents) { set_channel(st, st->midi_ch + detents); }

void read_channel(State *st)
{
    int32_t v = 0;
    st->midi_ch = P->setting_get(RESONA_SETTING_MIDI_CHANNEL, &v) == RESONA_OK && v >= 0 && v <= 16 ? v : 0;
}

void set_on(State *st, int on)
{
    if ((st->s.on != 0) == (on != 0)) return;
    st->s.on = on ? 1 : 0;
    route(st);
    save_later();
}

void toggle_bypass(State *st) { set_on(st, !st->s.on); }

// --- Editor (SysEx) ---------------------------------------------------------------------

void send_state(State *st)
{
    uint8_t b[kSxStateLen];
    uint32_t n = 0;
    b[n++] = 0xF0;
    for (uint32_t k = 0; k < 3; ++k) b[n++] = kSxId[k];
    b[n++] = kSxVersion;
    b[n++] = kSxState;
    b[n++] = st->s.mode;
    b[n++] = st->s.on;
    b[n++] = (uint8_t)st->midi_ch;
    for (uint32_t p = 1; p < P_COUNT; ++p) {
        const int32_t v = iround(st->s.value[st->s.mode][p] * 100.0f);
        const uint32_t u = v < 0 ? 0u : (uint32_t)v;
        b[n++] = (uint8_t)(u & 0x7F);
        b[n++] = (uint8_t)((u >> 7) & 0x7F);
        b[n++] = (uint8_t)((u >> 14) & 0x7F);
    }
    b[n++] = 0xF7;
    if (P->midi_send(st->ed_port, b, n) != RESONA_OK) st->ed_active = 0;   // gone: stop sending
    st->ed_pending = 0;
    st->ed_wait_ms = kSxIntervalMs;
}

void handle_sysex(State *st, uint32_t port, const uint8_t *m, uint32_t len)
{
    if (len < 7 || m[len - 1] != 0xF7 || m[1] != kSxId[0] || m[2] != kSxId[1] || m[3] != kSxId[2] ||
        m[4] != kSxVersion) {
        return;
    }
    const uint8_t *d = m + 6;
    const uint32_t n = len - 7;   // data bytes
    switch (m[5]) {
    case kSxHello:
        st->ed_active = 1;
        st->ed_port = port;
        send_state(st);
        return;
    case kSxSet:
        if (n >= 4 && d[0] >= 1 && d[0] < P_COUNT) {
            const uint32_t p = d[0];
            const float v = (float)((uint32_t)d[1] | (uint32_t)d[2] << 7 | (uint32_t)d[3] << 14) * 0.01f;
            st->s.value[st->s.mode][p] = clampf(v, kParams[p].min, kParams[p].max);
            send_param(st, p);
            save_later();
        }
        break;
    case kSxMode:
        if (n >= 1) set_mode(st, d[0]);
        break;
    case kSxOn:
        if (n >= 1) set_on(st, d[0] != 0);
        break;
    case kSxChannel:
        if (n >= 1) set_channel(st, d[0]);
        break;
    default:
        return;
    }
    st->ed_active = 1;
    st->ed_port = port;
    st->ed_pending = 1;   // the answer: the state as it now is
    set_led(st);
    st->dirty = 1;
}

// A MIDI message on our channel: Program Change, or one of our CCs.
void handle_midi(State *st, const uint8_t *m, uint32_t len)
{
    if (len < 2 || m[0] < 0x80 || m[0] >= 0xF0) return;   // channel messages only
    if (st->midi_ch != 0 && (int32_t)(m[0] & 0x0F) + 1 != st->midi_ch) return;
    const uint32_t type = m[0] & 0xF0u;
    if (type == 0xC0) {
        set_mode(st, m[1]);
    } else if (type == 0xB0 && len >= 3) {
        const uint32_t cc = m[1], v = m[2];
        if (cc >= kCcFirst && cc < kCcFirst + kCcControls) {
            const uint32_t p = kCcParam[cc - kCcFirst];
            if (p == P_SHIMMER && st->s.mode != kShimmer) return;
            const float t = (float)v / 127.0f;
            float &x = st->s.value[st->s.mode][p];
            x = p == P_RATE ? kParams[p].min * exp2f_small(t * log2f_small(kParams[p].max / kParams[p].min))
                            : kParams[p].min + t * (kParams[p].max - kParams[p].min);
            x = clampf(x, kParams[p].min, kParams[p].max);
            send_param(st, p);
            save_later();
        } else if (cc == kCcOnOff) {
            set_on(st, v >= 64);
        } else if (cc == kCcReverb) {
            set_mode(st, v);
        } else {
            return;
        }
    } else {
        return;
    }
    set_led(st);
    st->dirty = 1;
}

void handle_input(State *st, const resona_event &in)
{
    if (in.input == RESONA_INPUT_SELECTOR) {
        if (st->screen == kList) {
            if (in.kind == RESONA_EVENT_TURN) move_cursor(st, in.value);
            else if (in.kind == RESONA_EVENT_CLICK) choose_item(st, st->cursor);
            else if (in.kind == RESONA_EVENT_LONG) st->screen = kPanel;
        } else if (st->screen == kMidi) {
            if (in.kind == RESONA_EVENT_TURN) change_channel(st, in.value);
            else st->screen = kList;   // push or hold: back to the list
        } else {
            if (in.kind == RESONA_EVENT_TURN) {
                if (st->editing) adjust(st, in.value);
                else choose_slot(st, in.value);
            } else if (in.kind == RESONA_EVENT_CLICK) {
                st->editing = !st->editing;
            } else if (in.kind == RESONA_EVENT_LONG) {
                open_list(st);
            }
        }
    } else if (in.input == RESONA_INPUT_CUSTOMIZE) {
        if (in.kind == RESONA_EVENT_CLICK) {
            toggle_bypass(st);
        } else if (in.kind == RESONA_EVENT_TURN) {
            if (st->screen == kList) move_cursor(st, in.value);
            else if (st->screen == kMidi) change_channel(st, in.value);
            else adjust(st, in.value);
        }
    }
    set_led(st);
    st->dirty = 1;
}

// ---------------------------------------------------------------------------------------------
// The App

int init(void *state, const resona_platform *platform)
{
    State *st = static_cast<State *>(state);
    P = platform;
    load(st);
    P->input_config(RESONA_INPUT_SELECTOR, 0);
    // The footswitch acts as it goes down, like a stomp switch.
    P->input_config(RESONA_INPUT_CUSTOMIZE, RESONA_INPUT_PRESS_ON_DOWN);
    st->screen = kPanel;
    read_channel(st);
    setup_audio(st);
    set_led(st);
    st->dirty = 1;
    return 0;
}

void event(void *state, const resona_app_event *ev)
{
    State *st = static_cast<State *>(state);
    switch (ev->kind) {
    case RESONA_APP_EV_INPUT:
        handle_input(st, ev->u.input);
        break;
    case RESONA_APP_EV_MIDI:
        if (ev->u.midi.len > 0 && ev->u.midi.data[0] == 0xF0) {
            handle_sysex(st, ev->u.midi.port, ev->u.midi.data, ev->u.midi.len);
        } else {
            handle_midi(st, ev->u.midi.data, ev->u.midi.len);
        }
        break;
    case RESONA_APP_EV_TIMER:
        if (ev->u.timer.id == kTimerSave) P->app_store_write(0, &st->s, sizeof st->s);
        break;
    case RESONA_APP_EV_CHANGED:
        // The pack was installed while we run: pick it up.
        if (ev->u.changed.what == RESONA_CHANGED_MODELS && !st->ready) setup_audio(st);
        if (ev->u.changed.what == RESONA_CHANGED_GLOBAL) read_channel(st);
        st->dirty = 1;
        break;
    default:
        break;
    }
}

void frame(void *state, uint32_t ms)
{
    State *st = static_cast<State *>(state);
    // Anything that redraws the screen may have changed the state: tell the editor, at a
    // bounded rate.
    if (st->dirty && st->ed_active) st->ed_pending = 1;
    st->ed_wait_ms = st->ed_wait_ms > ms ? st->ed_wait_ms - ms : 0;
    if (st->ed_pending && st->ed_active && st->ed_wait_ms == 0) send_state(st);
    if (st->dirty) draw(st);
}

const resona_app kApp = {
    RESONA_PLATFORM_VERSION, sizeof(resona_app),
    RESONA_APP_ID, RESONA_APP_NAME, RESONA_APP_VERSION, /* from resona.project.json */
    sizeof(State), 0,
    init, event, frame,
};

}  // namespace

extern "C" const resona_app *resona_app_get(void) { return &kApp; }
