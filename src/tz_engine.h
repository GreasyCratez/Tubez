// tz_engine.h - Tubez: a passive tube equalizer of the 1950s and its mid-range companion. SPDX-License-Identifier: MIT
//
//   in > 2x > mid network > 2x > program network > down > MATCH, WORKS ON > bends > DRIVE (iron, tube) > MIX > down > OUTPUT
//   at 44.1 / 48 kHz; at 88.2 / 96 kHz one doubling less, at 176.4 / 192 kHz none.
//
// Four lanes run side by side: the equalized left and right, and the untouched left and right. All four pass the same half-band
// filters, so Mix and Works On never comb. The two networks are solved from their parts (tz_net.h).
// MATCH is a fixed gain per setting: the change in power the drawn curve makes on a music-shaped spectrum. Nothing rides.
// The screen's curve is computed on the screen thread with the same formulas; this file only hands it the sound going in.
#ifndef TZ_ENGINE_H
#define TZ_ENGINE_H

#include "gc_dyn.h"
#include "tz_net.h"
#include "tz_params.h"

#include <atomic>

namespace tz {

using gcd::clampf;
using gcd::finite;

struct Settings { float v[kNumUser]; int pick(int p, int n) const { const int i = (int)(v[p] + 0.5f); return i < 0 ? 0 : i >= n ? n - 1 : i; } };

inline void partsOf(const Settings& s, ProgParts& p, MidParts& m)
{
    const double on = s.v[kEqIn] >= 0.5f ? 0.1 : 0.0;       // out: every boost and cut at zero, the amplifier stays in
    p.lb = s.v[kLowBoost] * on; p.lc = s.v[kLowCut] * on; p.hb = s.v[kHighBoost] * on; p.hc = s.v[kHighCut] * on; p.bw = s.v[kBandwidth] * 0.1;
    const int lf = s.pick(kLowFreq, 4), hf = s.pick(kHighFreq, 7);
    p.cb = kLowBoostC[lf]; p.cc = kLowCutC[lf]; p.lh = kHigh[hf].l; p.ch = kHigh[hf].c; p.ct = kHighCutC[s.pick(kCutFreq, 3)];
    m.lp = s.v[kLowPeak] * on; m.dp = s.v[kDip] * on; m.hp = s.v[kHighPeak] * on;
    m.a = kLowPk[s.pick(kLowPeakFreq, 5)]; m.d = kDipLC[s.pick(kDipFreq, 11)]; m.h = kHighPk[s.pick(kHighPeakFreq, 5)];
}
inline bool midIdle(const MidParts& m) { return m.lp <= 0 && m.dp <= 0 && m.hp <= 0; }

struct FlatGain { double prog, mid; FlatGain() : prog(1.0 / std::sqrt(progResponse(ProgParts(), 1000).mag2())), mid(1.0 / std::sqrt(midResponse(MidParts(), 1000).mag2())) {} };
inline Cx eqResponse(const ProgParts& p, const MidParts& m, const FlatGain& g, double hz)       // both units, make-up included
{
    const Cx h = progResponse(p, hz) * g.prog;
    return midIdle(m) ? h : h * midResponse(m, hz) * g.mid;
}

// a beat's long-term spectrum as the ear weighs it, dB per half octave (our reading: the lowest octaves count for less)
constexpr double kMusic[21][2] = { { 31, -21 }, { 45, -14 }, { 60, -9 }, { 85, -7 }, { 120, -5 }, { 175, -5 }, { 250, -6 }, { 350, -7 }, { 500, -8 }, { 700, -9 }, { 1000, -10 },
    { 1400, -11 }, { 2000, -12 }, { 2800, -13 }, { 4000, -14 }, { 5600, -16 }, { 8000, -18 }, { 10000, -20 }, { 12000, -21 }, { 14000, -23 }, { 16000, -24 } };
struct Music { double w[21]; Music() { double t = 0; for (int i = 0; i < 21; ++i) t += w[i] = std::pow(10.0, 0.1 * kMusic[i][1]); for (double& x : w) x /= t; } };
inline double matchGain(const ProgParts& p, const MidParts& m, const FlatGain& g, const Music& mu)
{
    double e = 0;
    for (int i = 0; i < 21; ++i) e += mu.w[i] * eqResponse(p, m, g, kMusic[i][0]).mag2();
    const double k = 1.0 / std::sqrt(e);
    return k > 1.0 ? std::pow(k, 0.6) : k;                   // after cuts it lifts less: what is left are the peaks
}

// The tube: x / sqrt(1 + x^2) used off its centre, slope 1 at rest. Even harmonics first, rising with the level.
struct Tube
{
    double d = 0.05, b = 0, f0 = 0, norm = 1;
    float iron = 0, level = 1;
    void set(float drive)                                    // 0..10
    {
        d = 0.05 * std::pow(70.0, drive * 0.1);
        b = 0.18 + 0.02 * drive;
        const double r = 1.0 + b * b;
        f0 = b / std::sqrt(r);
        norm = r * std::sqrt(r) / d;
        iron = 0.16f * drive;
        double in = 0, out = 0, mean = 0, y[32];             // level: a sine at -9 dBFS leaves as loud as it came
        for (int i = 0; i < 32; ++i) { const float x = 0.355f * std::sin(6.2831853f * (float)i / 32.0f); in += x * x; mean += y[i] = shape(x); }
        for (double v : y) out += (v - mean / 32) * (v - mean / 32);
        level = (float)std::sqrt(in / out);
    }
    // double: the curve is a small difference of two large numbers, and float leaves a floor at -125 dB here
    inline float shape(float x) const { const double w = (double)x * d + b; return (float)((w / std::sqrt(1.0 + w * w) - f0) * norm); }
};

inline float bendOver(float x, float k, float top)           // straight to k, then over, never past top
{
    const float a = std::fabs(x);
    if (a <= k) return x;
    const float o = std::min((a - k) / (top - k), 2.0f), y = k + (top - k) * (o - 0.25f * o * o);
    return x < 0 ? -y : y;
}

struct Svf                                                   // zero-delay state variable filter, band-pass out
{
    float g = 0, k = 1, a = 0, s1 = 0, s2 = 0;
    void set(float hz, float q, float fs) { g = std::tan(3.14159265f * std::min(hz, 0.45f * fs) / fs); k = 1.0f / q; a = 1.0f / (1.0f + g * (g + k)); }
    inline float band(float x) { const float v1 = a * (s1 + g * (x - s2)), v2 = s2 + g * v1; s1 = 2 * v1 - s1; s2 = 2 * v2 - s2; return v1; }
};

struct Tap                                                   // what comes in, for the spectrum (written here, read by the screen thread)
{
    static constexpr int kSize = 8192;
    std::atomic<float> ring[kSize];
    std::atomic<uint32_t> count{ 0 };
    Tap() { for (auto& x : ring) x.store(0.0f, std::memory_order_relaxed); }
    inline void put(float x) { const uint32_t c = count.load(std::memory_order_relaxed); ring[c % kSize].store(x, std::memory_order_relaxed); count.store(c + 1, std::memory_order_release); }
};

class Engine
{
public:
    static constexpr int kTick = 16;                         // host samples between control steps

    void prepare(float rate)
    {
        fs_ = rate;
        stages_ = rate < 60000.0f ? 2 : rate < 120000.0f ? 1 : 0;
        af_ = stages_ == 2 ? 2.0f * rate : rate;             // mid network, bends, tube
        bf_ = stages_ >= 1 ? 2.0f * af_ : af_;               // program network
        kPot_ = 1.0 - std::exp(-(double)kTick / (0.007 * rate));
        kPart_ = 1.0 - std::exp(-(double)kTick / (0.012 * rate));
        dcK_ = 6.2831853f * 2.5f / af_;
        lowK_ = 1.0f - std::exp(-6.2831853f * 90.0f / af_);
        reset();
    }
    void reset()
    {
        prog_.clear(); mid_.clear();
        for (auto& h : hb_) h = Hb();
        for (int c = 0; c < 2; ++c) { low_[c] = dcX_[c] = dcY_[c] = 0; }
        clearBends();
        left_ = 0; fresh_ = true; count_ = 0;
    }
    Tap& tap() { return tap_; }
    double matchNow() const { return gMatch_; }

    void process(const Settings& s, const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            if (left_ == 0) { control(s); left_ = kTick; }
            --left_;
            const float l = finite(inL[i]), r = finite(inR[i]);
            tap_.put(0.5f * (l + r));
            prog_.glide();
            if (midOn_) mid_.glide();
            for (int k = 0; k < kRamps; ++k) ramp_[k] += step_[k];
            v4 y;
            const v4 in = { l, r, l, r };
            if (stages_ == 2) { v4 a, b; hb_[0].up(in, a, b); a = core(a); b = core(b); y = hb_[1].down(a, b); }
            else y = core(in);
            const float g = ramp_[rOut], dry = ramp_[rDry];
            for (int c = 0; c < 2; ++c)                      // the filters ring on hard edges: held under full scale, or under the input
            {                                                // where that is hotter
                const float top = std::max(0.99f, std::fabs(in[c]));
                if (std::fabs(y[c]) > top - 0.13f) y[c] = bendOver(y[c], top - 0.13f, top);
            }
            outL[i] = dry >= 1.0f ? l * g : (y[0] + (l - y[0]) * dry) * g;
            outR[i] = dry >= 1.0f ? r * g : (y[1] + (r - y[1]) * dry) * g;
        }
    }

private:
    struct Hb                                                // gcd::HalfBand on four lanes
    {
        v4 x[6] = {}, y[6] = {};
        inline v4 branch(int first, v4 in)
        {
            for (int k = first; k < 6; k += 2) { const v4 o = x[k] + all(gcd::HalfBand::c[k]) * (in - y[k]); x[k] = in; y[k] = o; in = o; }
            return in;
        }
        inline void up(v4 in, v4& a, v4& b) { a = branch(0, in); b = branch(1, in); }
        inline v4 down(v4 a, v4 b) { const v4 u = branch(0, b), v = branch(1, a); return all(0.5f) * (u + v); }
    };
    enum { rOut, rDry, rMix, rMidW, rSideW, rMatch, rMidMix, rBend, kRamps };

    static inline v4 lanes(v4 wet, v4 in) { return v4{ wet[0], wet[1], in[2], in[3] }; }

    inline v4 core(v4 u)                                     // one step at af_
    {
        if (midOn_)
        {
            const v4 w = mid_.tick(u);
            const float t = ramp_[rMidMix];
            u = v4{ u[0] + (w[0] - u[0]) * t, u[1] + (w[1] - u[1]) * t, u[2], u[3] };
        }
        if (stages_ >= 1) { v4 a, b; hb_[2].up(u, a, b); a = lanes(prog_.tick(a), a); b = lanes(prog_.tick(b), b); u = hb_[3].down(a, b); }
        else u = lanes(prog_.tick(u), u);
        // WORKS ON: the network is linear, so its mid is the mid of its two sides
        const float dl = u[2], dr = u[3], g = ramp_[rMatch];
        const float dm = 0.5f * (dl + dr), ds = 0.5f * (dl - dr);
        const float m = dm + (0.5f * g * (u[0] + u[1]) - dm) * ramp_[rMidW], s = ds + (0.5f * g * (u[0] - u[1]) - ds) * ramp_[rSideW];
        float w[2] = { m + s, m - s };
        if (bendOn_) bend(w);
        for (int c = 0; c < 2; ++c)
        {
            float x = w[c];
            low_[c] += (x - low_[c]) * lowK_;
            const float q = low_[c] * tube_.iron;            // the transformer: only the lows, only when pushed
            x += low_[c] * (1.0f / std::sqrt(1.0f + q * q) - 1.0f);
            x = tube_.shape(x) * tube_.level;
            dcY_[c] += x - dcX_[c] - dcY_[c] * dcK_;         // and it passes no direct current
            dcX_[c] = x;
            w[c] = bendOver(dcY_[c], 0.6f, 0.86f);         // the output tubes run out at +21 dBm
        }
        const float mix = ramp_[rMix];
        return v4{ dl + (w[0] - dl) * mix, dr + (w[1] - dr) * mix, 0, 0 };
    }

    static bool ease(double& y, double to, double k)         // true while it still moves
    {
        const double e = to - y;
        if (std::fabs(e) < 1e-5) { if (e == 0.0) return false; y = to; return true; }
        y += e * k;
        return true;
    }
    void aimRamp(int i, float to, float k)                   // one-pole in steps, a straight line between them
    {
        if (fresh_) goal_[i] = ramp_[i] = to;
        ramp_[i] = goal_[i];
        const float e = to - goal_[i];
        goal_[i] = std::fabs(e) < 2e-5f ? to : goal_[i] + e * k;
        step_[i] = (goal_[i] - ramp_[i]) / (float)kTick;
    }

    void control(const Settings& s)
    {
        ++count_;
        const bool bent = s.v[kBend] >= 0.5f;
        ProgParts p; MidParts m;
        partsOf(s, p, m);
        const bool idle = midIdle(m);
        double off = 0;
        if (bent && s.v[kWander] > 0.5f)                     // WANDER: the selectors do not stay where they are put
        {
            const double a = std::pow(s.v[kWander] * 0.01, 0.75);
            if (++wanderAt_ >= (int)(0.35f * fs_ / kTick)) { wanderAt_ = 0; wanderTo_ = rng_.next(); }
            wander_ += (wanderTo_ - wander_) * (double)kTick / (0.30 * fs_);
            off = 2.2 * a * wander_;
            p.hb = std::max(p.hb, 0.75 * a);
        }
        // ---- pots and parts glide; the networks are solved again only while something moves
        double to[kPots] = { p.lb, p.lc, p.hb, p.bw, p.hc, m.lp, m.dp, m.hp };
        const double parts[kPartsN] = { p.cb, p.cc, p.lh, p.ch, p.ct, m.a.l, m.a.c, m.d.l, m.d.c, m.h.l, m.h.c };
        const bool wasIdle = midRest_;
        bool moveP = false, moveM = false;
        for (int i = 0; i < kPots; ++i)
        {
            if (fresh_) pot_[i] = to[i];
            const bool mv = ease(pot_[i], to[i], kPot_);
            (i < 5 ? moveP : moveM) |= mv;
        }
        for (int i = 0; i < kPartsN; ++i)
        {
            if (parts[i] != partIs_[i]) { partIs_[i] = parts[i]; partTo_[i] = std::log(parts[i]); }
            if (fresh_) part_[i] = partTo_[i];
            const bool mv = ease(part_[i], partTo_[i], kPart_);
            (i < 5 ? moveP : moveM) |= mv;
        }
        if (off != wanderOff_) { wanderOff_ = off; moveP = moveM = true; }
        midRest_ = idle && pot_[5] <= 0 && pot_[6] <= 0 && pot_[7] <= 0;
        const int glide = fresh_ ? 0 : kTick;
        if (moveP || fresh_)
        {
            ProgParts q = progNow();
            q.lh *= warp(lcHz({ q.lh, q.ch }), bf_); q.ch *= q.lh / progNow().lh; q.ct *= warp(14000.0, bf_);
            Eq<5> e; progState(q, e); prog_.aim(e, bf_, flat_.prog, glide); progWas_ = true;
        }
        else if (progWas_) { prog_.land(); progWas_ = false; }
        if (!midRest_ || !wasIdle || fresh_)
        {
            if (moveM || fresh_ || !midOn_)
            {
                MidParts q = midNow();
                for (LC* z : { &q.a, &q.d, &q.h }) { const double w = warp(std::min(lcHz(*z), 0.4 * af_), af_); z->l *= w; z->c *= w; }
                Eq<6> e; midState(q, e);
                if (!midOn_) { mid_.clear(); mid_.aim(e, af_, flat_.mid, 0); } else mid_.aim(e, af_, flat_.mid, glide);
                midWas_ = true;
            }
            else if (midWas_) { mid_.land(); midWas_ = false; }
            midOn_ = true;
        }
        aimRamp(rMidMix, midRest_ ? 0.0f : 1.0f, 0.25f);     // three knobs at zero: the unit rests
        if (midRest_ && goal_[rMidMix] == 0.0f && ramp_[rMidMix] == 0.0f) midOn_ = false;
        if ((moveP || moveM) ? count_ % 4 == 0 : dirty_) { gMatch_ = matchGain(progNow(), midNow(), flat_, music_); }
        if (fresh_) gMatch_ = matchGain(progNow(), midNow(), flat_, music_);
        dirty_ = moveP || moveM;

        // ---- the rest
        if (s.v[kDrive] != driveTo_) driveTo_ = s.v[kDrive];
        if (fresh_) { drive_ = driveTo_; tube_.set(driveTo_); }
        else if (drive_ != driveTo_) { drive_ += (driveTo_ - drive_) * 0.06f; if (std::fabs(driveTo_ - drive_) < 0.004f) drive_ = driveTo_; tube_.set(drive_); }
        const int works = s.pick(kWorks, 3);
        const float kr = (float)kPot_;
        aimRamp(rOut, gcd::dbToAmp(s.v[kOutput]), kr);
        if (s.v[kOutput] == 0.0f && std::fabs(goal_[rOut] - 1.0f) < 3e-5f) goal_[rOut] = 1.0f, step_[rOut] = (1.0f - ramp_[rOut]) / (float)kTick;
        aimRamp(rMix, clampf(s.v[kMix] * 0.01f, 0, 1), kr);
        const bool dry = s.v[kMix] <= 0.0f && ramp_[rMix] <= 0.0f;
        aimRamp(rDry, dry ? 1.0f : 0.0f, dry ? kr : 0.3f);
        aimRamp(rMidW, works == 2 ? 0.0f : 1.0f, kr);
        aimRamp(rSideW, works == 1 ? 0.0f : 1.0f, kr);
        aimRamp(rMatch, s.v[kMatch] >= 0.5f ? (float)gMatch_ : 1.0f, kr);
        controlBends(s, bent);
        fresh_ = false;
    }
    ProgParts progNow() const
    {
        ProgParts q; q.lb = pot_[0]; q.lc = pot_[1]; q.hb = pot_[2]; q.bw = pot_[3]; q.hc = pot_[4];
        const double f = wanderOff_ == 0 ? 1.0 : std::exp2(-wanderOff_);
        q.cb = std::exp(part_[0]) * f; q.cc = std::exp(part_[1]) * f; q.lh = std::exp(part_[2]) * f; q.ch = std::exp(part_[3]) * f; q.ct = std::exp(part_[4]) * f;
        return q;
    }
    MidParts midNow() const
    {
        MidParts q; q.lp = pot_[5]; q.dp = pot_[6]; q.hp = pot_[7];
        const double f = wanderOff_ == 0 ? 1.0 : std::exp2(0.7 * wanderOff_);
        q.a = { std::exp(part_[5]) * f, std::exp(part_[6]) * f }; q.d = { std::exp(part_[7]) * f, std::exp(part_[8]) * f }; q.h = { std::exp(part_[9]) * f, std::exp(part_[10]) * f };
        return q;
    }

    // ---- BENT -----------------------------------------------------------------------------------------------------
    void clearBends()
    {
        env_ = sag_ = hiss_ = 0; wander_ = wanderTo_ = 0; wanderAt_ = 1 << 20; wanderOff_ = 0; rng_.s = 0x51f15eedu;
        for (int c = 0; c < 2; ++c) { ring_[c] = Svf(); for (Svf& q : glass_[c]) q = Svf(); hp_[c] = hp2_[c] = lp_[c] = last_[c] = 0; }
        spark_ = 0;
        phase_ = 0; bendOn_ = false;
    }
    void controlBends(const Settings& s, bool bent)
    {
        for (int i = 0; i < 7; ++i) amt_[i] = 0.01f * s.v[kRing + i];
        caps_ = s.pick(kCaps, 3);
        const bool any = bent && (amt_[0] + amt_[1] + amt_[2] + amt_[4] + amt_[5] > 0.004f || caps_ > 0);
        aimRamp(rBend, any ? 1.0f : 0.0f, 0.2f);
        if (!any && goal_[rBend] == 0.0f && ramp_[rBend] == 0.0f) { if (bendOn_) { const bool w = bent; const double o = wanderOff_, a = wander_, t = wanderTo_; const int at = wanderAt_; clearBends(); if (w) { wanderOff_ = o; wander_ = a; wanderTo_ = t; wanderAt_ = at; } } return; }
        bendOn_ = true;
        const float hz[4] = { 30, 38, 60, 100 };
        const float f = hz[s.pick(kLowFreq, 4)], t60 = 0.15f + 1.6f * amt_[0] * amt_[0];
        for (int c = 0; c < 2; ++c)
        {
            ring_[c].set(f, std::max(2.0f, 3.14159265f * f * t60 / 6.9f), af_);
            static constexpr float bell[3] = { 610, 1730, 3310 };
            for (int k = 0; k < 3; ++k) glass_[c][k].set(bell[k], 26.0f + 60.0f * amt_[4] + 20.0f * (float)k, af_);
        }
        ringG_ = 0.42f * amt_[0] * std::sqrt(ring_[0].k);
        glassG_ = 0.6f * amt_[4] * amt_[4] + 0.6f * amt_[4];
    }
    inline void bend(float* w)
    {
        const float a = std::max(std::fabs(w[0]), std::fabs(w[1])), t = ramp_[rBend];
        env_ += (a - env_) * (a > env_ ? 380.0f : 9.0f) / af_;
        sag_ += (a - sag_) * (a > sag_ ? 90.0f : 3.2f) / af_;
        const float pull = 1.0f / (1.0f + 9.0f * amt_[1] * sag_), hold = 1.0f + 1.5f * amt_[1];
        float buzz = 0;
        if (amt_[5] > 0)
        {
            phase_ += 120.0f / af_; if (phase_ >= 1.0f) phase_ -= 1.0f;
            const float q = 2.0f * phase_ - 1.0f; hiss_ += (q * q * q * 2.4f - 1.0f * q - hiss_) * 7000.0f / af_;
            buzz = hiss_ * amt_[5] * std::min(env_ * 1.6f, 0.5f);
        }
        for (int c = 0; c < 2; ++c)
        {
            const float x = w[c]; float y = x;
            if (amt_[0] > 0) y += gcd::softClip(ring_[c].band(x) * ringG_, 0.4f);
            if (amt_[4] > 0) { const float d = x - last_[c]; last_[c] = x; const float e = d * (0.15f + 14.0f * std::max(env_ - 1.15f * sag_, 0.0f)); y += gcd::softClip((glass_[c][0].band(e) + glass_[c][1].band(e) + 0.7f * glass_[c][2].band(e)) * glassG_, 0.4f); }
            if (amt_[1] > 0) y *= pull * hold;
            y += buzz;
            if (amt_[2] > 0)                                // BIAS: the tube is nearly shut: small sounds drop out, loud ones fold flat
            {
                const float b = amt_[2], th = 0.10f * b * b + 0.01f * b, m = std::fabs(y);
                float q = m > th ? m - th : 0.0f;
                q = q * (1.0f + 5.0f * b); q = (y < 0 ? 0.55f : 0.42f) * q / std::sqrt(0.09f + q * q);
                y += ((y < 0 ? -q : q) - y) * b;
            }
            if (caps_ == 1)                                 // DRY: they lost their microfarads
            {
                const float kh = 1500.0f / af_, kl = 30000.0f / af_;
                hp_[c] += (y - hp_[c]) * kh; y -= hp_[c]; hp2_[c] += (y - hp2_[c]) * kh; y -= hp2_[c];
                lp_[c] += (y - lp_[c]) * std::min(kl, 1.0f); y = 1.45f * lp_[c];
            }
            else if (caps_ == 2)                            // LEAKY: it crackles where the sound is
            {
                if (c == 0)
                {
                    if (rng_.uni() < 70.0f * std::min(env_ * 3.0f, 1.0f) / af_) spark_ = (0.25f + 0.75f * rng_.uni()) * (rng_.next() > 0 ? 1.0f : -1.0f);
                    spark_ *= 1.0f - 900.0f / af_;
                }
                y = y * (1.0f - 0.8f * std::fabs(spark_)) + 0.55f * spark_ * std::min(env_, 0.6f);
            }
            w[c] = x + (clampf(y, -4.0f, 4.0f) - x) * t;
        }
    }

    static constexpr int kPots = 8, kPartsN = 11;
    float fs_ = 48000, af_ = 96000, bf_ = 192000;
    int stages_ = 2, left_ = 0;
    uint32_t count_ = 0;
    bool fresh_ = true, midOn_ = false, midRest_ = true, progWas_ = false, midWas_ = false, dirty_ = false;
    double kPot_ = 0.1, kPart_ = 0.1, gMatch_ = 1;
    double pot_[kPots] = {}, part_[kPartsN] = {}, partTo_[kPartsN] = {}, partIs_[kPartsN] = {};
    float ramp_[kRamps] = {}, goal_[kRamps] = {}, step_[kRamps] = {};
    float dcK_ = 0, lowK_ = 0, low_[2] = {}, dcX_[2] = {}, dcY_[2] = {}, drive_ = 0, driveTo_ = 0;
    Stepper<5> prog_;
    Stepper<6> mid_;
    Hb hb_[4];
    Tube tube_;
    FlatGain flat_;
    Music music_;
    Tap tap_;

    bool bendOn_ = false;
    int caps_ = 0, wanderAt_ = 0;
    float amt_[7] = {}, env_ = 0, sag_ = 0, hiss_ = 0, phase_ = 0, ringG_ = 0, glassG_ = 0;
    double wander_ = 0, wanderTo_ = 0, wanderOff_ = 0;
    Svf ring_[2], glass_[2][3];
    float hp_[2] = {}, hp2_[2] = {}, lp_[2] = {}, spark_ = 0, last_[2] = {};
    gcd::Rng rng_{ 0x51f15eedu };
};

}  // namespace tz
#endif
