// tz_params.h - Tubez: the parameter list, every control's range and text, and the programs.
//
// SPDX-License-Identifier: MIT
//
// The order is permanent once the plugin is released: append, never insert.
//   0       Output     level after everything (the MPC nudges parameter 0 on every load: harmless)
//   1..9    the program equalizer, in the order of its panel
//   10..15  the mid-range equalizer
//   16..19  ours: Drive, Mix, Works On, Match
//   20..27  BENT       eight circuit bends
//   28..    read-only display values (the curve, the spectrum); nothing in the sound reads them
#ifndef TZ_PARAMS_H
#define TZ_PARAMS_H

#include <cmath>
#include <cstdio>
#include <string>

namespace tz {

constexpr int kCurveCols = 136, kBars = 29;
enum : int
{
    kOutput = 0, kEqIn, kLowFreq, kLowBoost, kLowCut, kHighFreq, kHighBoost, kBandwidth, kCutFreq, kHighCut,
    kLowPeakFreq, kLowPeak, kDipFreq, kDip, kHighPeakFreq, kHighPeak,
    kDrive, kMix, kWorks, kMatch,
    kRing, kSag, kBias, kWander, kMicro, kHum, kCaps, kBend,
    kNumUser,                                   // 28
    kCurve0 = kNumUser,                         // 136 columns: the height of the curve
    kBar0 = kCurve0 + kCurveCols,            // 29 bars: the spectrum of what comes in
    kGlass = kBar0 + kBars,                     // takes the taps on the glass; nothing reads it
    kNumParams
};

enum class Fmt { Db, Dial, Pct, Off };
struct Control { int p; const char* id; const char* name; float lo, hi, def; int steps; Fmt fmt; };
constexpr Control kCtl[] = {
    { kOutput, "output", "Output", -24, 12, 0, 361, Fmt::Db },
    { kLowBoost, "lowboost", "Low Boost", 0, 10, 4, 101, Fmt::Dial },
    { kLowCut, "lowcut", "Low Cut", 0, 10, 3, 101, Fmt::Dial },
    { kHighBoost, "highboost", "High Boost", 0, 10, 4, 101, Fmt::Dial },
    { kBandwidth, "band", "Bandwidth", 0, 10, 5, 101, Fmt::Dial },
    { kHighCut, "highcut", "High Cut", 0, 10, 0, 101, Fmt::Dial },
    { kLowPeak, "lowpeak", "Low Peak", 0, 10, 0, 101, Fmt::Dial },
    { kDip, "dip", "Dip", 0, 10, 2, 101, Fmt::Dial },
    { kHighPeak, "highpeak", "High Peak", 0, 10, 0, 101, Fmt::Dial },
    { kDrive, "drive", "Drive", 0, 10, 2, 101, Fmt::Dial },
    { kMix, "mix", "Mix", 0, 100, 100, 101, Fmt::Pct },
    { kRing, "b_ring", "Ring", 0, 100, 0, 101, Fmt::Off },
    { kSag, "b_sag", "Sag", 0, 100, 0, 101, Fmt::Off },
    { kBias, "b_bias", "Bias", 0, 100, 0, 101, Fmt::Off },
    { kWander, "b_wander", "Wander", 0, 100, 0, 101, Fmt::Off },
    { kMicro, "b_micro", "Micro", 0, 100, 0, 101, Fmt::Off },
    { kHum, "b_hum", "Hum", 0, 100, 0, 101, Fmt::Off },
};
inline int controlOf(int p)                     // row of kCtl, -1 for a switch or a list
{
    for (int i = 0; i < (int)(sizeof kCtl / sizeof kCtl[0]); ++i) if (kCtl[i].p == p) return i;
    return -1;
}
inline float valueAt(const Control& c, int step) { return c.lo + (c.hi - c.lo) * (float)step / (float)(c.steps - 1); }
inline int stepOf(const Control& c, float v)
{
    float t = (v - c.lo) / (c.hi - c.lo);
    t = t > 0.0f ? (t < 1.0f ? t : 1.0f) : 0.0f;
    return (int)std::lround(t * (float)(c.steps - 1));
}
inline std::string textOf(const Control& c, float v)
{
    char b[32];
    switch (c.fmt)
    {
        case Fmt::Db: if (std::fabs(v) < 0.05f) return "0.0 dB"; std::snprintf(b, sizeof b, "%+.1f dB", (double)v); return b;
        case Fmt::Dial: std::snprintf(b, sizeof b, "%.1f", (double)v); return b;
        case Fmt::Off: if (v < 0.5f) return "Off"; std::snprintf(b, sizeof b, "%.0f %%", (double)v); return b;
        case Fmt::Pct: std::snprintf(b, sizeof b, "%.0f %%", (double)v); return b;
    }
    return "";
}

// ---- the screen ---------------------------------------------------------------------------------------------------
constexpr double kScreenDb = 20.0;                          // top and bottom of the curve screen
constexpr int kScreenRows = 240, kBarRows = 20;             // pixels of the curve, steps of a spectrum bar
inline double columnHz(double c) { return 20.0 * std::pow(1000.0, c / kCurveCols); }     // 20 Hz .. 20 kHz

struct Prog { const char* name; float v[kNumUser]; };
#define TZ_NO_BENDS 0, 0, 0, 0, 0, 0, 0, 0
// Low Freq: 0 20, 1 30, 2 60, 3 100 Hz.   High Freq: 0 3, 1 4, 2 5, 3 8, 4 10, 5 12, 6 16 kHz.   Cut Freq: 0 5, 1 10, 2 20 kHz
// Low Peak Freq: 0 200, 1 300, 2 500, 3 700 Hz, 4 1 kHz.   Dip Freq: 0 200, 1 300, 2 500, 3 700, 4 1k, 5 1.5k, 6 2k, 7 3k, 8 4k, 9 5k, 10 7k
// High Peak Freq: 0 1.5, 1 2, 2 3, 3 4, 4 5 kHz.   Works On: 0 Stereo, 1 Mid, 2 Side
constexpr Prog kProgs[] = {
    //                      Out In  LoF LoB   LoC   HiF HiB   Band  CuF HiC   LpF Lp  DpF Dip   HpF Hp   Drv   Mix  Wrk Match
    { "Init",             { 0,  1,  2,  4,    3,    4,  4,    5,    2,  0,    1,  0,  2,  2,    2,  0,   2,    100, 0,  1, TZ_NO_BENDS } },
    { "Kick Trick",       { 0,  1,  2,  6.5f, 6,    1,  3.5f, 3,    2,  0,    1,  0,  1,  3,    2,  0,   3,    100, 0,  1, TZ_NO_BENDS } },
    { "808 Weight",       { 0,  1,  1,  7,    4.5f, 0,  3,    6,    1,  3,    0,  0,  1,  4,    0,  2,   5,    100, 0,  1, TZ_NO_BENDS } },
    { "Snare Crack",      { 0,  1,  3,  3,    5,    2,  5,    4,    2,  0,    0,  4,  3,  3,    2,  3,   3.5f, 100, 0,  1, TZ_NO_BENDS } },
    { "Drum Bus Glow",    { 0,  1,  2,  5,    4,    4,  4.5f, 7,    2,  0,    1,  0,  2,  3.5f, 3,  1.5f,5,    100, 0,  1, TZ_NO_BENDS } },
    { "Boom Bap Bottom",  { 0,  1,  3,  5.5f, 4,    3,  2.5f, 8,    1,  4,    0,  2,  2,  2,    1,  0,   6,    100, 0,  1, TZ_NO_BENDS } },
    { "Trap Tops",        { 0,  1,  1,  4,    6,    5,  6,    4,    2,  0,    1,  0,  2,  4,    4,  2,   1,    100, 0,  1, TZ_NO_BENDS } },
    { "Bass Round",       { 0,  1,  3,  5,    3,    0,  2.5f, 5,    0,  4,    3,  3,  1,  2,    0,  0,   4,    100, 0,  1, TZ_NO_BENDS } },
    { "Vocal Air",        { 0,  1,  3,  0,    3,    5,  5.5f, 9,    2,  0,    1,  0,  1,  2.5f, 2,  0,   2,    100, 0,  1, TZ_NO_BENDS } },
    { "Vocal Presence",   { 0,  1,  3,  1.5f, 4,    2,  3.5f, 6,    2,  2,    1,  0,  2,  2,    2,  4,   2.5f, 100, 0,  1, TZ_NO_BENDS } },
    { "Dusty Keys",       { 0,  1,  3,  3.5f, 1,    3,  0,    5,    0,  6,    2,  2,  7,  2,    0,  2.5f,5,    100, 0,  1, TZ_NO_BENDS } },
    { "Warm Pad",         { 0,  1,  3,  4,    2,    6,  4,    10,   1,  3,    1,  1,  6,  3,    2,  0,   3,    100, 0,  1, TZ_NO_BENDS } },
    { "Sample Cleaner",   { 0,  1,  1,  0,    5,    5,  3,    8,    2,  0,    1,  0,  1,  4.5f, 2,  0,   0.5f, 100, 0,  1, TZ_NO_BENDS } },
    { "Lo-Fi Blanket",    { 0,  1,  3,  3,    3,    3,  0,    5,    0,  9,    2,  4,  9,  4,    0,  0,   7,    100, 0,  1, TZ_NO_BENDS } },
    { "House Shine",      { 0,  1,  2,  4.5f, 3.5f, 6,  6,    6,    2,  0,    1,  0,  2,  2.5f, 3,  0,   2,    100, 0,  1, TZ_NO_BENDS } },
    { "Mix Polish",       { 0,  1,  1,  3.5f, 2,    6,  4,    10,   2,  0,    1,  0,  1,  1.5f, 2,  0,   1.5f, 100, 0,  1, TZ_NO_BENDS } },
    { "Wide Air",         { 0,  1,  3,  0,    6,    5,  7,    8,    2,  0,    1,  0,  2,  2,    3,  2,   1,    100, 2,  0, TZ_NO_BENDS } },
    { "Centre Weight",    { 0,  1,  2,  5.5f, 4,    2,  2,    7,    2,  0,    1,  0,  1,  3,    2,  2,   2,    100, 1,  1, TZ_NO_BENDS } },
    //                                                                                                                     Ring Sag Bias Wand Micr Hum Caps Bend
    { "Bent: Kick Tail",  { 0,  1,  2,  5,    5,    1,  2,    5,    2,  0,    1,  0,  1,  3,    2,  0,   4,    100, 0,  1,     70,  20, 0,   0,   0,   0,  0,   1 } },
    { "Bent: Dying Supply",{0,  1,  3,  4,    2,    3,  2,    5,    1,  4,    1,  0,  2,  2,    0,  2,   5,    100, 0,  1,     0,   70, 25,  0,   0,   35, 0,   1 } },
    { "Bent: Loose Selector",{0,1,  3,  4,    3,    2,  6,    2,    2,  0,    1,  0,  4,  5,    2,  0,   3,    100, 0,  1,     0,   0,  0,   80,  0,   0,  2,   1 } },
    { "Bent: Clanging Glass",{0,1,  3,  2,    3,    2,  4,    3,    2,  0,    1,  0,  2,  3,    1,  3,   3,    100, 0,  1,     0,   0,  15,  0,   75,  0,  1,   1 } },
};
#undef TZ_NO_BENDS
constexpr int kNumProgs = (int)(sizeof kProgs / sizeof kProgs[0]);

}  // namespace tz
#endif
