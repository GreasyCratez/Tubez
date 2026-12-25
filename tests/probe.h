// probe.h - small helpers shared by the Tubez tests. SPDX-License-Identifier: MIT
#pragma once
#include "tz_engine.h"
#include <cstdio>
#include <functional>
#include <memory>
#include <vector>
using namespace tz;
using Source = std::function<void(double, float&, float&)>;
inline Settings program(int k) { Settings s; std::copy(kProgs[k].v, kProgs[k].v + kNumUser, s.v); return s; }
inline Settings base()                 // both units at zero, Drive and Match out of the way: flat
{
    Settings s = program(0);
    for (int p : { kLowBoost, kLowCut, kHighBoost, kHighCut, kLowPeak, kDip, kHighPeak, kDrive, kMatch }) s.v[p] = 0;
    return s;
}
inline Settings with(Settings s, int p, float v) { s.v[p] = v; return s; }
struct Run
{
    std::unique_ptr<Engine> e{ new Engine }; float fs; double t = 0; std::vector<float> L, R;
    explicit Run(float rate = 48000.0f) : fs(rate) { e->prepare(rate); }
    void go(const Settings& s, double sec, const Source& src, int block = 128)
    {
        std::vector<float> a((size_t)block), b((size_t)block), c((size_t)block), d((size_t)block);
        for (int left = (int)(sec * fs); left > 0; left -= block)
        {
            const int n = std::min(left, block);
            for (int i = 0; i < n; ++i) { src(t, a[(size_t)i], b[(size_t)i]); t += 1.0 / fs; }
            e->process(s, a.data(), b.data(), c.data(), d.data(), n);
            L.insert(L.end(), c.begin(), c.begin() + n); R.insert(R.end(), d.begin(), d.begin() + n);
        }
    }
    double rms(const std::vector<float>& x, double from, double to) const
    { double q = 0; const size_t a = (size_t)(from * fs), b = std::min((size_t)(to * fs), x.size()); for (size_t i = a; i < b; ++i) q += (double)x[i] * x[i]; return std::sqrt(q / (double)(b - a)); }
    double peak(double from = 0) const { double p = 0; for (size_t i = (size_t)(from * fs); i < L.size(); ++i) p = std::max(p, (double)std::max(std::fabs(L[i]), std::fabs(R[i]))); return p; }
};
inline Source sine(double hz, double amp) { return [=](double t, float& l, float& r) { l = r = (float)(amp * std::sin(6.283185307179586 * hz * t)); }; }
inline double toDb(double x) { return 20.0 * std::log10(std::max(x, 1e-9)); }
inline double fromDb(double x) { return std::pow(10.0, x / 20.0); }
// a plain drum-and-chord loop at a sensible track level, made here
inline void loop(double t, float& l, float& r)
{
    static gcd::Rng n(3); const double b = std::fmod(t, 0.5), h = std::fmod(t, 0.125), s = std::fmod(t + 0.5, 1.0);
    const double kick = std::exp(-b * 14) * std::sin(6.2832 * (48 * b + 3.2 * (1 - std::exp(-b * 38)))), sn = std::exp(-s * 22) * (0.6 * n.next() + 0.4 * std::sin(6.2832 * 190 * s)), hat = std::exp(-h * 70) * n.next();
    const double ch = std::sin(6.2832 * 220 * t) + std::sin(6.2832 * 277.2 * t) + std::sin(6.2832 * 329.6 * t);
    l = (float)(0.42 * kick + 0.28 * sn + 0.07 * hat + 0.05 * ch); r = (float)(0.42 * kick + 0.26 * sn + 0.08 * hat + 0.05 * ch);
}
