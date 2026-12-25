// dsp_test.cpp - Tubez engine tests. SPDX-License-Identifier: MIT
//   dsp_test            everything      dsp_test curves|panel|moves|ours|bent|robust|qlinks|programs   one group (run_tests.py: side by side)
#include "probe.h"
#include <chrono>
#include <string>

static int bad = 0, count = 0;
static void in(const char* what, double got, double lo, double hi)
{ const bool ok = got >= lo && got <= hi; ++count; if (!ok) ++bad; std::printf("%s  %-70s %9.3f  (%g .. %g)\n", ok ? "ok  " : "FAIL", what, got, lo, hi); }
static void say(double lo, double hi, double got, const char* fmt, double a = 0, double b = 0, double c = 0) { char t[160]; std::snprintf(t, sizeof t, fmt, a, b, c); in(t, got, lo, hi); }

static const FlatGain kFlat;
static double paper(const Settings& s, double hz) { ProgParts p; MidParts m; partsOf(s, p, m); return 10 * std::log10(eqResponse(p, m, kFlat, hz).mag2()); }
struct Response                         // the engine's own curve: an impulse small enough to stay in the straight part of the tube
{
    std::vector<float> h; double fs;
    Response(const Settings& s, float rate, double sec = 0.9) : fs(rate)
    { Run r(rate); r.go(s, 0.1, sine(100, 0)); r.L.clear(); bool first = true; r.go(s, sec, [&](double, float& l, float& rr) { l = rr = first ? 1e-3f : 0.0f; first = false; }); h = r.L; }
    double db(double hz) const
    {
        double re = 0, im = 0; const double w = 2 * kPi * hz / fs; double c = 1, q = 0; const double cw = std::cos(w), sw = std::sin(w);
        for (float x : h) { re += x * c; im -= x * q; const double t = c * cw - q * sw; q = c * sw + q * cw; c = t; }
        return 10 * std::log10((re * re + im * im) * 1e6);
    }
};
static void curves()
{
    // the state equations against the closed form, both worked out by hand from the same drawing: no discretisation here
    gcd::Rng q(3); double worst = 0;
    auto check = [&](auto& e, double hz, Cx want)
    {
        constexpr int N = (int)(sizeof(e.b) / sizeof(double)); double a[2 * N][2 * N], b[2 * N][1]; const double w = 2 * kPi * hz;
        for (int r = 0; r < N; ++r) { for (int c = 0; c < N; ++c) { a[r][c] = a[N + r][N + c] = -e.a[r][c]; a[r][N + c] = r == c ? -w : 0; a[N + r][c] = r == c ? w : 0; } b[r][0] = e.b[r]; b[N + r][0] = 0; }
        solve<2 * N, 1>(a, b); double re = e.d, im = 0; for (int r = 0; r < N; ++r) { re += e.c[r] * b[r][0]; im += e.c[r] * b[N + r][0]; }
        worst = std::max(worst, std::hypot(re - want.r, im - want.i) / std::sqrt(want.mag2()));
    };
    auto rnd = [&]() { const float u = q.uni(); Settings s = base(); for (const Control& c : kCtl) if (c.p >= kLowBoost && c.p <= kHighPeak) { const float x = q.uni(); s.v[c.p] = x < 0.2f ? 0 : x > 0.8f ? 10 : 10 * q.uni(); }
        s.v[kLowFreq] = std::floor(4 * u); s.v[kHighFreq] = std::floor(7 * q.uni()); s.v[kCutFreq] = std::floor(3 * q.uni()); s.v[kLowPeakFreq] = std::floor(5 * q.uni()); s.v[kDipFreq] = std::floor(11 * q.uni()); s.v[kHighPeakFreq] = std::floor(5 * q.uni()); return s; };
    for (int k = 0; k < 300; ++k)
    {
        ProgParts p; MidParts m; partsOf(rnd(), p, m); const double hz = 20 * std::pow(1000.0, q.uni());
        Eq<5> a; progState(p, a); check(a, hz, progResponse(p, hz)); Eq<6> b; midState(m, b); check(b, hz, midResponse(m, hz));
    }
    in("state equations against the closed form, 600 cases: worst difference, %", worst * 100, 0, 1e-4);
    for (float fs : { 44100.0f, 48000.0f, 96000.0f })
    {
        std::vector<double> err; double at = 0, top = 0, low = 0; q = gcd::Rng(17);
        for (int k = 0; k < 60; ++k)
        {
            const Settings s = rnd(); const Response r(s, fs); double e = 0;
            for (int i = 0; i <= 60; ++i) { const double hz = 20 * std::pow(1000.0, i / 60.0), d = std::fabs(r.db(hz) - paper(s, hz)); if (d > e) { e = d; if (d > top) { top = d; at = hz; } } if (hz <= 10000) low = std::max(low, d); }
            err.push_back(e);
        }
        std::sort(err.begin(), err.end());
        say(0, 0.25, err[30], "%.0f Hz, 60 random settings, 20 Hz to 20 kHz: median error, dB", fs); say(0, 0.5, err[56], "%.0f Hz:   95 %% of them under, dB", fs);
        say(0, 0.9, top, "%.0f Hz:   the worst single point (at %.0f Hz), dB", fs, at); say(0, 0.35, low, "%.0f Hz:   the worst point below 10 kHz, dB", fs);
        for (int f : { 4, 5, 6 }) { const Settings s = with(with(with(base(), kHighFreq, (float)f), kHighBoost, 10), kBandwidth, 0); const Response r(s, fs); double e = 0; for (double hz = 5000; hz <= 20000; hz *= 1.02) e = std::max(e, std::fabs(r.db(hz) - paper(s, hz)));
            say(0, 0.6, e, "%.0f Hz: the sharpest %.0f kHz bell, worst error to 20 kHz, dB", fs, f == 4 ? 10 : f == 5 ? 12 : 16); }
        const Response f(base(), fs); double e = 0; for (double hz = 20; hz <= 20000; hz *= 1.05) e = std::max(e, std::fabs(f.db(hz))); say(0, 0.12, e, "%.0f Hz: all knobs at zero is flat, dB", fs);
    }
}
static void panel()
{
    auto at = [](int p, double v, int fp, int f, double hz) { Settings s = with(with(base(), p, (float)v), fp, (float)f); s.v[kBandwidth] = 0; return Response(s, 48000).db(hz); };
    in("Low Boost 10 at 60 Hz, dB (published 13.5)", at(kLowBoost, 10, kLowFreq, 2, 60), 12.5, 15); in("Low Cut 10 at 60 Hz, dB (published -17.5)", at(kLowCut, 10, kLowFreq, 2, 60), -18.5, -16.5);
    in("High Boost 10 at 10 kHz, sharp, dB (published 18)", at(kHighBoost, 10, kHighFreq, 4, 9930), 17.3, 19.3);
    { Settings s = with(with(base(), kHighBoost, 10), kHighFreq, 4); in("  sharp minus broad, dB (review: 9)", Response(with(s, kBandwidth, 0), 48000).db(9930) - Response(with(s, kBandwidth, 10), 48000).db(9930), 7.5, 10); }
    const double cf[3] = { 5000, 10000, 20000 }; for (int k = 0; k < 3; ++k) say(-17, -13.2, at(kHighCut, 10, kCutFreq, k, cf[k]), "High Cut 10 at %.0f Hz, dB (published -16)", cf[k]);
    const double lp[5] = { 220, 358, 524, 672, 1027 }, hp[5] = { 1500, 2013, 3079, 4011, 5153 }, dp[11] = { 201, 302, 507, 728, 1033, 1519, 2034, 3014, 3981, 4983, 7047 };
    for (int k = 0; k < 5; ++k) { say(9.6, 10.8, at(kLowPeak, 10, kLowPeakFreq, k, lp[k]), "Low Peak 10 at %.0f Hz, dB (published 10)", lp[k]); say(7.8, 8.9, at(kHighPeak, 10, kHighPeakFreq, k, hp[k]), "High Peak 10 at %.0f Hz, dB (published 8)", hp[k]); }
    for (int k = 0; k < 11; ++k) say(-12.2, -9.8, at(kDip, 10, kDipFreq, k, dp[k]), "Dip 10 at %.0f Hz, dB (published -10)", dp[k]);
    for (int f = 0; f < 4; ++f) for (int hard = 0; hard < 2; ++hard)       // the trick
    {
        const float v = hard ? 5.0f : 2.5f; const Settings s = with(with(with(base(), kLowBoost, v), kLowCut, v), kLowFreq, (float)f); const Response r(s, 48000); double hi = -99, lo = 99, fl = 0;
        for (double hz = 20; hz < 15000; hz *= 1.03) { const double d = r.db(hz); hi = std::max(hi, d); if (d < lo) { lo = d; fl = hz; } }
        say(hard ? 4.5 : 1.7, hard ? 8 : 3.4, hi, "boost and cut both at %.1f, %.0f Hz: the bump, dB", (double)v, kLowHz[f]); say(hard ? -3.2 : -2.2, hard ? -2 : -0.9, lo, "  and the dip (at %.0f Hz), dB", fl);
        if (!hard) say(200, 2500, fl, "  dip centre, Hz (review: 250 to 2000 over the four)");
    }
    { Settings s = program(1); s = with(s, kEqIn, 0); s.v[kDrive] = 0; s.v[kMatch] = 0; const Response r(s, 48000); double e = 0; for (double hz = 20; hz < 20000; hz *= 1.1) e = std::max(e, std::fabs(r.db(hz))); in("EQ IN off: flat, whatever the knobs say, dB", e, 0, 0.12); }
}
// energy a move leaves above 6 kHz while a 110 Hz tone plays: a click is broadband, a glide is not
static double hiss(const std::vector<float>& x, size_t a, size_t b) { double z1 = 0, z2 = 0, z3 = 0, z4 = 0, pk = 0; for (size_t i = a; i < b; ++i) { double v = x[i]; for (double* z : { &z1, &z2, &z3, &z4 }) { *z += (v - *z) * 0.55; v -= *z; } if (i > a + 400) pk = std::max(pk, std::fabs(v)); } return pk; }
static void moves()
{
    const Settings rich = [] { Settings s = program(4); s.v[kLowPeak] = 5; s.v[kHighPeak] = 5; s.v[kHighCut] = 4; s.v[kDrive] = 0; return s; }();
    struct Move { int p; float a, b; const char* n; };
    const Move mv[] = { { kLowFreq, 0, 3, "Low Freq 20 > 100" }, { kHighFreq, 0, 6, "High Freq 3k > 16k" }, { kCutFreq, 0, 2, "Cut Freq 5k > 20k" }, { kLowPeakFreq, 0, 4, "Low Peak Freq" }, { kDipFreq, 0, 10, "Dip Freq 200 > 7k" }, { kHighPeakFreq, 0, 4, "High Peak Freq" },
        { kLowBoost, 0, 10, "Low Boost 0 > 10" }, { kLowCut, 10, 0, "Low Cut 10 > 0" }, { kHighBoost, 0, 10, "High Boost 0 > 10" }, { kBandwidth, 0, 10, "Bandwidth" }, { kHighCut, 0, 10, "High Cut 0 > 10" }, { kDip, 10, 0, "Dip 10 > 0" },
        { kEqIn, 1, 0, "EQ In" }, { kDrive, 0, 10, "Drive 0 > 10" }, { kMix, 100, 0, "Mix 100 > 0" }, { kMix, 0, 100, "Mix 0 > 100" }, { kWorks, 0, 2, "Works On" }, { kMatch, 0, 1, "Match" }, { kOutput, 0, -24, "Output" } };
    for (const Move& m : mv)
    {
        // against the click a hard switch between the same two settled sounds makes
        Run a, b, r; const Source src = sine(110, 0.3); a.go(with(rich, m.p, m.a), 1.2, src); b.go(with(rich, m.p, m.b), 1.2, src); r.go(with(rich, m.p, m.a), 0.602, src, 32); r.go(with(rich, m.p, m.b), 0.6, src, 32);
        const size_t at = (size_t)(0.602 * 48000) + 40; std::vector<float> cut(a.L.begin(), a.L.begin() + (long)at); cut.insert(cut.end(), b.L.begin() + (long)at, b.L.end());
        const double rest = std::max(hiss(a.L, 14000, 28000), hiss(b.L, 30000, 44000)), got = hiss(r.L, 24000, 48000), hard = hiss(cut, 24000, 48000);
        char t[120]; std::snprintf(t, sizeof t, "%s: crackle above 6 kHz, dBFS (rest %.0f, a hard switch %.0f)", m.n, toDb(rest), toDb(hard)); in(t, toDb(got), -200, std::max(-68.0, toDb(rest) + 3));
        double e = 0; for (size_t i = 52000; i < 57000; ++i) e = std::max(e, (double)std::fabs(r.L[i] - b.L[i])); std::snprintf(t, sizeof t, "  and it arrives: difference after 0.5 s"); in(t, e, 0, 2e-3);
    }
}
static double tone(const std::vector<float>& x, size_t a, int n, double hz, double fs) { double re = 0, im = 0; for (int i = 0; i < n; ++i) { const double w = 2 * kPi * hz * i / fs; re += x[a + (size_t)i] * std::cos(w); im += x[a + (size_t)i] * std::sin(w); } return 2 * std::hypot(re, im) / n; }
static void ours()
{
    auto harm = [](Settings s, double amp, int h) { Run r; r.go(s, 2, sine(1000, amp)); return 100 * tone(r.L, 48000, 48000, 1000 * h, 48000) / tone(r.L, 48000, 48000, 1000, 48000); };
    in("Drive 0 at -12 dBFS (+10 dBm): second harmonic, % (published total 0.15)", harm(base(), 0.25, 2), 0.08, 0.22); in("  third harmonic, %", harm(base(), 0.25, 3), 0, 0.03);
    { const double a = harm(base(), 0.0625, 2), b = harm(base(), 0.25, 2); in("  the second doubles with the level: 12 dB more level, times", b / a, 3.5, 4.5); }
    in("Drive 5: second harmonic at -12 dBFS, %", harm(with(base(), kDrive, 5), 0.25, 2), 0.8, 6); in("Drive 10: second harmonic, %", harm(with(base(), kDrive, 10), 0.25, 2), 2, 25); in("Drive 10: third harmonic, %", harm(with(base(), kDrive, 10), 0.25, 3), 2, 25);
    for (float d : { 0.0f, 3.0f, 6.0f, 10.0f }) { Run r, z; r.go(with(program(0), kDrive, d), 6, loop); z.go(with(program(0), kDrive, 0), 6, loop); say(-1.5, 1.5, toDb(r.rms(r.L, 2, 6)) - toDb(z.rms(z.L, 2, 6)), "Drive %.0f stays level on a loop, dB re Drive 0", d); }
    { double worst = 0; for (int k = 0; k < kNumProgs; ++k) { Settings s = program(k); s.v[kBend] = 0; s.v[kMatch] = 1; s.v[kWorks] = 0; Run r; r.go(s, 6, loop); double e = 0; for (int i = 96000; i < 288000; ++i) { float a, b; loop(i / 48000.0, a, b); e += a * a; } worst = std::max(worst, std::fabs(toDb(r.rms(r.L, 2, 6)) - toDb(std::sqrt(e / 192000)))); } in("MATCH: the largest change of loudness over all programs, dB", worst, 0, 5.5); }
    { Settings s = program(1); Run r; r.go(s, 1, loop); const double g = r.e->matchNow(); r.go(s, 4, loop); in("MATCH never moves while nothing is turned", r.e->matchNow() - g, 0, 0); }
    // Match and the two controls it could hide: Output comes after it, Drive changes the sound and not Match's gain
    for (int m = 0; m < 2; ++m)
    {
        Settings s = with(program(1), kMatch, (float)m); s.v[kDrive] = 0; Run z; z.go(s, 5, loop); const double g = z.e->matchNow(), was = toDb(z.rms(z.L, 2, 5));
        for (float o : { -24.0f, -6.0f, 6.0f, 12.0f }) { Run r; r.go(with(s, kOutput, o), 5, loop); say(-0.05, 0.05, toDb(r.rms(r.L, 2, 5)) - was - o, m ? "MATCH on: Output %.0f moves the level by exactly that, error dB" : "MATCH off: Output %.0f, error dB", o); }
        for (float d : { 3.0f, 10.0f })
        {
            Run r; r.go(with(s, kDrive, d), 5, loop); std::vector<float> x(r.L); for (size_t i = 0; i < x.size(); ++i) x[i] -= z.L[i];
            say(-45, 0, toDb(r.rms(x, 2, 5)) - was, m ? "MATCH on: Drive %.0f is heard, difference re Drive 0, dB" : "MATCH off: Drive %.0f, difference, dB", d);
            in("  and leaves Match's gain alone", r.e->matchNow() - g, 0, 0);
        }
    }
    // Works On
    auto side = [](double t, float& l, float& r) { const double m = 0.05 * std::sin(6.2831853 * 60 * t), q = 0.05 * std::sin(6.2831853 * 200 * t); l = (float)(m + q); r = (float)(m - q); };
    { Settings s = with(with(base(), kLowBoost, 10), kWorks, 1); s.v[kLowFreq] = 3; Run r; r.go(s, 2, side); std::vector<float> m(r.L), q(r.L); for (size_t i = 0; i < m.size(); ++i) { m[i] = 0.5f * (r.L[i] + r.R[i]); q[i] = 0.5f * (r.L[i] - r.R[i]); }
      in("WORKS ON Mid: the middle is boosted, dB", toDb(tone(m, 48000, 48000, 60, 48000) / 0.05), 10, 18); in("  the sides are not, dB", toDb(tone(q, 48000, 48000, 200, 48000) / 0.05), -0.3, 0.3);
      s.v[kWorks] = 2; Run z; z.go(s, 2, side); for (size_t i = 0; i < m.size(); ++i) { m[i] = 0.5f * (z.L[i] + z.R[i]); q[i] = 0.5f * (z.L[i] - z.R[i]); }
      in("WORKS ON Side: the sides are boosted, dB", toDb(tone(q, 48000, 48000, 200, 48000) / 0.05), 6, 16); in("  the middle is not, dB", toDb(tone(m, 48000, 48000, 60, 48000) / 0.05), -0.3, 0.3); }
    // Mix
    for (float fs : { 44100.0f, 48000.0f, 96000.0f }) { gcd::Rng q(5); std::vector<float> n((size_t)fs * 2); for (float& x : n) x = 0.8f * q.next(); Run r(fs); size_t i = 0; r.go(with(program(1), kMix, 0), 1, [&](double, float& l, float& rr) { l = n[i++]; rr = n[i++]; }); double d = 0; for (size_t k = (size_t)(0.3 * fs); k < r.L.size() / 2 * 1; ++k) d += (r.L[k] != n[2 * k]) + (r.R[k] != n[2 * k + 1]);
      say(0, 0, d, "MIX 0 at %.0f Hz: samples that differ from the input", fs); }
    { double e = 0; for (double hz : { 40.0, 1000.0, 8000.0, 15000.0 }) { const Settings w = with(with(base(), kHighBoost, 10), kLowBoost, 10); const Response a(w, 48000), h(with(w, kMix, 50), 48000); ProgParts p; MidParts m; partsOf(w, p, m); const Cx c = eqResponse(p, m, kFlat, hz); e = std::max(e, std::fabs(h.db(hz) - 10 * std::log10((c * 0.5 + 0.5).mag2()))); } in("MIX 50 adds up as on paper (no comb), worst dB", e, 0, 0.4); }
}
static void bent()
{
    gcd::Rng q(77); auto noise = [&](double t, float& l, float& r) { const float e = (float)std::exp(-8.0 * std::fmod(t, 0.25)); l = 0.6f * e * q.next() + 0.3f * e * (float)std::sin(380 * t); r = 0.5f * e * q.next() + 0.3f * e * (float)std::sin(380 * t); };
    double diff = 0;
    for (int k = 0; k < kNumProgs; ++k) for (int works = 0; works < 3; ++works)
    {
        Settings a = with(program(k), kWorks, (float)works); a.v[kBend] = 0; Settings b = a; for (int i = kRing; i < kCaps; ++i) { a.v[i] = 0; b.v[i] = 37.0f + (float)i; } a.v[kCaps] = 0; b.v[kCaps] = 2;
        Run x, y; q = gcd::Rng(77); x.go(a, 0.4, noise); q = gcd::Rng(77); y.go(b, 0.4, noise);
        for (size_t i = 0; i < x.L.size(); ++i) diff += (x.L[i] != y.L[i]) + (x.R[i] != y.R[i]);
    }
    in("BEND off: samples that differ, whatever the bend knobs say (66 cases)", diff, 0, 0);
    Settings off = program(0); for (int i = kRing; i <= kCaps; ++i) off.v[i] = 0; Settings on = with(off, kBend, 1);
    { Run x, y; q = gcd::Rng(77); x.go(on, 0.5, noise); q = gcd::Rng(77); y.go(off, 0.5, noise); double d = 0; for (size_t i = 0; i < x.L.size(); ++i) d += x.L[i] != y.L[i]; in("BEND on with every bend at zero: samples that differ", d, 0, 0); }
    const char* nm[7] = { "Ring", "Sag", "Bias", "Wander", "Micro", "Hum", "Caps" };
    for (int i = kRing; i <= kCaps; ++i) for (int hi = 0; hi < 2; ++hi)
    {
        const Settings s = with(on, i, i == kCaps ? 1.0f + (float)hi : hi ? 100.0f : 40.0f); Run x, y; q = gcd::Rng(77); x.go(s, 2, noise); q = gcd::Rng(77); y.go(off, 2, noise);
        double d = 0, e = 0, o = 0; for (size_t k = 9600; k < x.L.size(); ++k) { const double m = x.L[k] - y.L[k]; d += m * m; e += (double)y.L[k] * y.L[k]; o += (double)x.L[k] * x.L[k]; }
        char t[100]; std::snprintf(t, sizeof t, "%s at %g is heard: difference re the stock sound, dB", nm[i - kRing], (double)s.v[i]); in(t, 10 * std::log10(d / e + 1e-12), -28, 8);
        in("  level re stock, dB", 10 * std::log10(o / e), -8, 6); in("  peak", x.peak(), 0.05, 1.6);
        Run z; z.go(s, 1, noise); z.L.clear(); z.go(s, 6, sine(100, 0)); in("  silence after it, dBFS", toDb(z.rms(z.L, 5, 6)), -200, -90);
    }
}
static const float kSpan[kNumUser][2] = { { -24, 12 }, { 0, 1 }, { 0, 3 }, { 0, 10 }, { 0, 10 }, { 0, 6 }, { 0, 10 }, { 0, 10 }, { 0, 2 }, { 0, 10 }, { 0, 4 }, { 0, 10 }, { 0, 10 }, { 0, 10 }, { 0, 4 }, { 0, 10 },
    { 0, 10 }, { 0, 100 }, { 0, 2 }, { 0, 1 }, { 0, 100 }, { 0, 100 }, { 0, 100 }, { 0, 100 }, { 0, 100 }, { 0, 100 }, { 0, 2 }, { 0, 1 } };
static void robust()
{
    gcd::Rng q(5); double worst = 0; int nan = 0;
    for (float fs : { 44100.0f, 48000.0f, 96000.0f })
    {
        Run r(fs);
        for (int k = 0; k < 2500; ++k)
        {
            Settings s; for (int i = 0; i < kNumUser; ++i) { const float u = q.uni(); s.v[i] = kSpan[i][0] + (kSpan[i][1] - kSpan[i][0]) * (u < 0.1f ? 0 : u > 0.9f ? 1 : u); }
            for (int i : { kEqIn, kLowFreq, kHighFreq, kCutFreq, kLowPeakFreq, kDipFreq, kHighPeakFreq, kWorks, kMatch, kCaps, kBend }) s.v[i] = std::floor(s.v[i] + 0.5f);
            s.v[kOutput] = 0; const int kind = k % 7; const float a = kind == 3 ? 40.0f : 1.0f; r.L.clear(); r.R.clear();
            r.go(s, (1 + (k * 37) % 512) / (double)fs, [&](double, float& l, float& rr) { l = kind == 0 ? 0.0f : kind == 5 ? NAN : kind == 6 ? INFINITY : a * q.next(); rr = kind == 1 ? 1.0f : a * q.next(); }, 512);
            for (float x : r.L) if (!std::isfinite(x)) ++nan;
            for (float x : r.R) if (!std::isfinite(x)) ++nan;
            if (kind != 3 && kind != 4) worst = std::max(worst, r.peak());
        }
        r.L.clear(); r.R.clear(); r.go(program(0), 4, sine(100, 0)); say(-300, -100, toDb(r.rms(r.L, 3, 4)), "%.0f Hz: after 2500 random blocks, 3 s of silence is silent, dBFS", fs);
        r.L.clear(); r.R.clear(); r.t = 0; r.go(base(), 1, sine(1000, 0.3)); in("  ... and it works again: unity, dB", toDb(r.rms(r.L, 0.7, 1) * 1.41421 / 0.3), -0.1, 0.1);
    }
    in("NaN or infinite samples", nan, 0, 0); in("largest sample of full-scale noise under random knobs", worst, 0.5, 30);
    { double top = 0; for (int f = 0; f < 7; ++f) { Settings s = base(); for (int p : { kLowBoost, kHighBoost, kLowPeak, kHighPeak, kDrive }) s.v[p] = 10; s.v[kBandwidth] = 0; s.v[kHighFreq] = (float)f; s.v[kMatch] = 0; Run r; r.go(s, 1, [&](double, float& l, float& rr) { l = rr = q.next() > 0 ? 1.0f : -1.0f; }); top = std::max(top, r.peak()); } in("every boost at 10, full-scale noise: largest sample (it stays bounded)", top, 0.5, 40); }
    for (int kind = 0; kind < 2; ++kind) { std::vector<float> n(48000); for (float& x : n) x = q.next() * 0.9f; auto src = [&](double t, float& l, float& r) { l = r = n[(size_t)(t * 48000 + 0.5) % n.size()]; }; const Settings s = program(kind ? kNumProgs - 1 : 1);
        for (int bl : { 1, 7, 480 }) { Run a, b; a.go(s, 1, src, 128); b.go(s, 1, src, bl); double d = 0; for (size_t i = 0; i < 47000; ++i) d = std::max(d, (double)std::fabs(a.L[i] - b.L[i])); say(0, 0, d, "block size %.0f against 128: largest difference", bl); } }
    { double d = 0; for (int k = 0; k < kNumProgs; ++k) { Run r; r.go(program(k), 1, [](double t, float& l, float& rr) { loop(t, l, rr); rr = l; }); for (size_t i = 0; i < r.L.size(); ++i) d = std::max(d, (double)std::fabs(r.L[i] - r.R[i])); } in("mono in, mono out: left minus right ", d, 0, 2e-6); }
    { Run r; r.go(program(1), 1, sine(100, 0)); in("silence in, silence out, dBFS", toDb(r.peak()), -200, -170); }
}
static void qlinks()               // every control on a Q-Link: low, middle, high all sound different
{
    int seen = 0;
    for (int p = 0; p <= kCaps; ++p)
    {
        Settings s = program(0); s.v[kHighCut] = 4; s.v[kLowPeak] = 4; s.v[kHighPeak] = 4; if (p >= kRing) s.v[kBend] = 1;
        const float lo = kSpan[p][0], hi = kSpan[p][1]; const bool two = hi - lo < 1.5f, list = p == kLowFreq || p == kHighFreq || p == kCutFreq || p == kLowPeakFreq || p == kDipFreq || p == kHighPeakFreq || p == kWorks || p == kCaps;
        std::vector<std::vector<float>> out; for (int k = 0; k < (two ? 2 : 3); ++k) { float v = lo + (hi - lo) * (two ? (float)k : 0.5f * (float)k); if (list) v = std::floor(v); Run r; r.go(with(s, p, v), 1.5, loop); out.push_back(r.L); out.back().insert(out.back().end(), r.R.begin(), r.R.end()); }
        double least = 99; for (size_t a = 0; a < out.size(); ++a) for (size_t b = a + 1; b < out.size(); ++b) { double d = 0, e = 0; for (size_t i = 0; i < out[a].size(); ++i) { const double x = out[a][i] - out[b][i]; d += x * x; e += (double)out[a][i] * out[a][i]; } least = std::min(least, 10 * std::log10(d / e + 1e-15)); }
        const int c = controlOf(p); char t[100]; std::snprintf(t, sizeof t, "parameter %d %s: smallest change low / mid / high, dB", p, c >= 0 ? kCtl[c].name : ""); in(t, least, p == kWorks ? -45 : -36, 40); ++seen;
    }
    in("controls turned", seen, 27, 27);
}
#if defined(__SANITIZE_ADDRESS__)
constexpr double kCpuLimit = 100;      // the sanitizers slow the code several times over: only "keeps up" can be asked here
#else
constexpr double kCpuLimit = 3;
#endif
static void programs()
{
    for (float fs : { 44100.0f, 48000.0f, 96000.0f })
    {
        double e = 0; for (int i = (int)fs; i < 4 * (int)fs; ++i) { float l, r; loop(i / fs, l, r); e += l * l; } const double dry = toDb(std::sqrt(e / (3 * fs))); double cpu = 0;
        for (int k = 0; k < kNumProgs; ++k)
        {
            Run r(fs); r.go(program(k), 4, loop);
            { Engine& e2 = *r.e; const Settings s = program(k); float a[128], b[128], c[128], d[128]; for (int i = 0; i < 128; ++i) loop(i / fs, a[i], b[i]); double best = 1;
              for (int t = 0; t < 4; ++t) { const auto t0 = std::chrono::steady_clock::now(); const int n = (int)(0.25 * fs / 128); for (int i = 0; i < n; ++i) e2.process(s, a, b, c, d, 128); best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() * fs / (128.0 * n)); }
              cpu = std::max(cpu, best); if (fs == 48000 && (k == 0 || k == 8)) std::printf("      %s: %.2f %% of a core\n", kProgs[k].name, best * 100); }
            char nm[96]; std::snprintf(nm, sizeof nm, "%.0f %-21s level re dry, dB (peak %.2f)", fs, kProgs[k].name, r.peak()); in(nm, toDb(r.rms(r.L, 1, 4)) - dry, -5.5, 3.5);   // plain power: a program that cuts the lows of a kick loop reads low here
            in("  peak", r.peak(), 0.05, 0.98);
        }
        say(0, fs > 50000 ? 2 * kCpuLimit : kCpuLimit, cpu * 100, "%.0f Hz: CPU, worst program, %% of one core here", fs);
    }
}
int main(int argc, char** argv)
{
    const std::string g = argc > 1 ? argv[1] : "";
    if (g.empty() || g == "curves") curves();
    if (g.empty() || g == "panel") panel();
    if (g.empty() || g == "moves") moves();
    if (g.empty() || g == "ours") ours();
    if (g.empty() || g == "bent") bent();
    if (g.empty() || g == "robust") robust();
    if (g.empty() || g == "qlinks") qlinks();
    if (g.empty() || g == "programs") programs();
    std::printf("%s: %d checks, %d failed\n", g.empty() ? "all" : g.c_str(), count, bad);
    return bad ? 1 : 0;
}
