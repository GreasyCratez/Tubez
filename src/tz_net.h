// tz_net.h - Tubez: the two passive networks, from their parts. SPDX-License-Identifier: MIT
//
// Each network exists twice here, worked out separately, and the tests hold them against each other:
//   progResponse / midResponse   the analogue transfer function in closed form (the screen, Match, the tests)
//   progState / midState         the state equations; states = the real capacitor voltages and coil currents, scaled so that
//                                their squares are the stored energy. The parts are passive, so the energy can only fall, and
//                                the trapezoidal rule keeps that true at every step, whatever the knobs do meanwhile.
//
// The program network. IN -319R- [High Boost pot 10k, wiper - C - L - 30R - Bandwidth 2k5 - bottom] N1; N1 to N2 two ways:
//   High Cut pot 1k (wiper - 75R - C - N2), and Low Cut (100k // C) - 1k - VO - 10k; N2 - Low Boost (10k // C) - ground.
// The mid network. IN - Low Peak pot 2k5 (resonator wiper to M1) M1, 1k to ground, 510R, M2, Dip pot 2k5 to ground (wiper - 270R -
//   L - C - ground), High Peak pot 10k (resonator wiper to OUT) OUT, 5k1 to ground.
// Sources and what is our own reading: docs/DESIGN.md.
#ifndef TZ_NET_H
#define TZ_NET_H

#include <cmath>

namespace tz {

constexpr double kPi = 3.14159265358979323846;
struct LC { double l, c; };
constexpr double kLowHz[4] = { 20, 30, 60, 100 };
constexpr double kLowBoostC[4] = { 2.2e-6, 1e-6, 470e-9, 330e-9 };
constexpr double kLowCutC[4] = { 100e-9, 47e-9, 22e-9, 15e-9 };
constexpr LC kHigh[7] = { { 156e-3, 18e-9 }, { 87.9e-3, 18e-9 }, { 67.5e-3, 15e-9 }, { 48.2e-3, 8.2e-9 }, { 31.4e-3, 8.2e-9 }, { 31.4e-3, 5.6e-9 }, { 29.9e-3, 3.3e-9 } };
constexpr double kHighCutC[3] = { 244e-9, 94e-9, 47e-9 };
constexpr LC kLowPk[5] = { { .520, 1e-6 }, { .420, 470e-9 }, { .420, 220e-9 }, { .280, 200e-9 }, { .120, 200e-9 } };
constexpr LC kDipLC[11] = { { .420, 1.5e-6 }, { .277, 1e-6 }, { .145, 680e-9 }, { .145, 330e-9 }, { .108, 220e-9 }, { .061, 180e-9 }, { .034, 180e-9 }, { .034, 82e-9 }, { .034, 47e-9 }, { .034, 30e-9 }, { .034, 15e-9 } };
constexpr LC kHighPk[5] = { { .625, 18e-9 }, { .625, 10e-9 }, { .477, 5.6e-9 }, { .477, 3.3e-9 }, { .477, 2e-9 } };

constexpr double kRs = 318.918, kEnd = 0.5;                 // source; what is left of a pot at its end stop, ohms
constexpr double kCoilR = 30.0, kMidCoilR = 100.0;          // coil resistance: ohms; ohms per henry
inline double taper(double x) { return (std::pow(16.0, x) - 1.0) / 15.0; }                    // 20 % at half travel (4^2x)
inline double par(double a, double b) { return a * b / (a + b); }

struct ProgParts { double lb = 0, lc = 0, hb = 0, bw = 0, hc = 0; double cb = 470e-9, cc = 22e-9, lh = 31.4e-3, ch = 8.2e-9, ct = 47e-9; };    // pots 0..1
struct MidParts { double lp = 0, dp = 0, hp = 0; LC a = kLowPk[1], d = kDipLC[2], h = kHighPk[2]; };

// ---- closed form --------------------------------------------------------------------------------------------------
struct Cx
{
    double r, i;
    Cx(double a = 0, double b = 0) : r(a), i(b) {}
    Cx operator+(Cx o) const { return { r + o.r, i + o.i }; }
    Cx operator*(Cx o) const { return { r * o.r - i * o.i, r * o.i + i * o.r }; }
    Cx operator/(Cx o) const { const double d = 1.0 / (o.r * o.r + o.i * o.i); return { (r * o.r + i * o.i) * d, (i * o.r - r * o.i) * d }; }
    double mag2() const { return r * r + i * i; }
};
inline Cx parx(Cx a, Cx b) { return a * b / (a + b); }

inline Cx progResponse(const ProgParts& p, double hz)
{
    const double w = 2.0 * kPi * hz;
    const Cx zh(kCoilR + 2500.0 * p.bw, w * p.lh - 1.0 / (w * p.ch)), zc(75.0, -1.0 / (w * p.ct));
    const Cx d = parx(p.hb * 1e4, zh), f = parx(p.hc * 1e3, zc);
    const Cx sh = parx(taper(p.lc) * 1e5 + kEnd, Cx(0, -1.0 / (w * p.cc))) + 11e3;
    const Cx pe = parx(f + (1.0 - p.hc) * 1e3, sh);
    const Cx j = parx(taper(p.lb) * 1e4 + kEnd, Cx(0, -1.0 / (w * p.cb)));
    return (j + pe * 1e4 / sh) / (d + pe + j + (kRs + (1.0 - p.hb) * 1e4));
}
inline double midDipPot(double x) { return 1.0 - taper(1.0 - x); }       // reverse log: how far the wiper has moved up from ground
inline Cx midResponse(const MidParts& p, double hz)
{
    const double w = 2.0 * kPi * hz, g = midDipPot(p.dp);
    auto z = [w](const LC& q, double r) { return Cx(r + kMidCoilR * q.l, w * q.l - 1.0 / (w * q.c)); };
    const Cx a = parx(p.lp * 2500.0 + kEnd, z(p.a, 0)) + (kRs + (1.0 - p.lp) * 2500.0 + kEnd);
    const Cx dn = parx(g * 2500.0 + kEnd, z(p.d, 270.0)) + ((1.0 - g) * 2500.0 + kEnd);
    const Cx zr = parx(p.hp * 1e4 + kEnd, z(p.h, 0)) + ((1.0 - p.hp) * 1e4 + kEnd + 5100.0);
    const Cx zc = parx(dn, zr), zb = parx(1000.0, zc + 510.0);
    return zb / (a + zb) * zc / (zc + 510.0) * 5100.0 / zr;
}

// ---- state equations ----------------------------------------------------------------------------------------------
template <int N> struct Eq { double a[N][N], b[N], c[N], d; };

inline void progState(const ProgParts& p, Eq<5>& q)            // coil current, its C, High Cut's C, Low Cut's C, Low Boost's C
{
    const double rx = p.hb * 1e4, e = (1.0 - p.hc) * 1e3, rp = par(p.hc * 1e3, 75.0), k = rp / 75.0, ra = e + rp, rb = 11e3, rg = par(ra, rb);
    const double rlb = taper(p.lb) * 1e4 + kEnd, rlc = taper(p.lc) * 1e5 + kEnd, rq = kCoilR + 2500.0 * p.bw, t = 1.0 / (kRs + 1e4 + rg);
    const double n[5] = { std::sqrt(p.lh), std::sqrt(p.ch), std::sqrt(p.ct), std::sqrt(p.cc), std::sqrt(p.cb) };
    // the main current as a sum over the states and the input; everything else follows from it
    const double im[6] = { rx * t, 0, -rg * k / ra * t, -rg / rb * t, -t, t };
    for (int s = 0; s < 6; ++s)
    {
        const double il = s == 0, vh = s == 1, vt = s == 2, vc = s == 3, vb = s == 4;
        const double v = rg * (im[s] + k / ra * vt + vc / rb), i1 = (v - k * vt) / ra, i2 = (v - vc) / rb, vf = rp * (i1 + vt / 75.0);
        const double dx[5] = { ((im[s] - il) * rx - vh - rq * il) / n[0], il / n[1], (vf - vt) / 75.0 / n[2], (i2 - vc / rlc) / n[3], (im[s] - vb / rlb) / n[4] };
        const double y = vb + 1e4 * i2;
        if (s < 5) { for (int r = 0; r < 5; ++r) q.a[r][s] = dx[r] / n[s]; q.c[s] = y / n[s]; }
        else { for (int r = 0; r < 5; ++r) q.b[r] = dx[r]; q.d = y; }
    }
}

template <int N, int M> inline void solve(double (&a)[N][N], double (&b)[N][M])      // Gauss, partial pivots; b becomes the answer
{
    for (int c = 0; c < N; ++c)
    {
        int p = c;
        for (int r = c + 1; r < N; ++r) if (std::fabs(a[r][c]) > std::fabs(a[p][c])) p = r;
        if (p != c) { for (int k = c; k < N; ++k) { const double t = a[c][k]; a[c][k] = a[p][k]; a[p][k] = t; } for (int k = 0; k < M; ++k) { const double t = b[c][k]; b[c][k] = b[p][k]; b[p][k] = t; } }
        const double iv = 1.0 / a[c][c];
        for (int r = c + 1; r < N; ++r)
        {
            const double f = a[r][c] * iv;
            if (f == 0.0) continue;
            for (int k = c + 1; k < N; ++k) a[r][k] -= f * a[c][k];
            for (int k = 0; k < M; ++k) b[r][k] -= f * b[c][k];
        }
    }
    for (int k = 0; k < M; ++k)
        for (int r = N - 1; r >= 0; --r)
        {
            double v = b[r][k];
            for (int c = r + 1; c < N; ++c) v -= a[r][c] * b[c][k];
            b[r][k] = v / a[r][r];
        }
}

inline void midState(const MidParts& p, Eq<6>& q)              // three coil currents, three capacitor voltages
{
    enum { W1, M1, M2, WD, W3, VO };
    double g[6][6] = {}, v[6][4] = {};                         // node voltages for: i1, i2, i3, the input
    auto to = [&g](int a, int b, double r) { const double y = 1.0 / r; g[a][a] += y; if (b >= 0) { g[b][b] += y; g[a][b] -= y; g[b][a] -= y; } };
    const double rin = kRs + (1.0 - p.lp) * 2500.0 + kEnd, dg = midDipPot(p.dp);
    to(W1, -1, rin); v[W1][3] = 1.0 / rin;
    to(W1, M1, p.lp * 2500.0 + kEnd); to(M1, -1, 1000.0); to(M1, M2, 510.0);
    to(M2, WD, (1.0 - dg) * 2500.0 + kEnd); to(WD, -1, dg * 2500.0 + kEnd);
    to(M2, W3, (1.0 - p.hp) * 1e4 + kEnd); to(W3, VO, p.hp * 1e4 + kEnd); to(VO, -1, 5100.0);
    v[W1][0] = -1; v[M1][0] = 1; v[WD][1] = -1; v[W3][2] = -1; v[VO][2] = 1;
    solve<6, 4>(g, v);
    const LC* z[3] = { &p.a, &p.d, &p.h };
    const double rc[3] = { kMidCoilR * p.a.l, 270.0 + kMidCoilR * p.d.l, kMidCoilR * p.h.l };
    double nl[3], nc[3];
    for (int k = 0; k < 3; ++k) { nl[k] = 1.0 / std::sqrt(z[k]->l); nc[k] = 1.0 / std::sqrt(z[k]->c); }
    for (auto& r : q.a) for (double& x : r) x = 0;
    for (int k = 0; k < 3; ++k)
    {
        const int up = k == 0 ? W1 : k == 1 ? WD : W3, dn = k == 0 ? M1 : k == 1 ? -1 : VO;
        for (int s = 0; s < 4; ++s)
        {
            const double dv = v[up][s] - (dn >= 0 ? v[dn][s] : 0.0) - (s == k ? rc[k] : 0.0);
            if (s < 3) q.a[k][s] = dv * nl[k] * nl[s]; else q.b[k] = dv * nl[k];
        }
        q.a[k][3 + k] = -nl[k] * nc[k];
        q.a[3 + k][k] = nl[k] * nc[k];
        q.b[3 + k] = 0; q.c[k] = v[VO][k] * nl[k]; q.c[3 + k] = 0;
    }
    q.d = v[VO][3];
}

// The trapezoidal rule bends the top of the frequency axis; this factor on a coil or capacitor puts one frequency back in place.
inline double warp(double hz, double fs) { const double x = kPi * hz / fs; return x / std::tan(x); }
inline double lcHz(const LC& q) { return 1.0 / (2.0 * kPi * std::sqrt(q.l * q.c)); }

typedef float v4 __attribute__((vector_size(16)));             // four channels at once: EQ left, right, untouched left, right
inline v4 all(float x) { return v4{ x, x, x, x }; }

// x += M x + G (u before + u now),  y = C x + D u.   M, G, C, D glide in a straight line between control ticks.
template <int N> struct Stepper
{
    static constexpr int kC = N * N + 2 * N + 1;
    float k[kC] = {}, dk[kC] = {}, goal[kC] = {};              // M row by row, G, C, D
    v4 x[N] = {}, u1 = {};
    bool moving = false;
    void clear() { for (v4& s : x) s = all(0); u1 = all(0); }
    void aim(const Eq<N>& q, double fs, double gain, int samples)
    {
        const double h = 0.5 / fs;
        double a[N][N], b[N][N + 1];
        for (int r = 0; r < N; ++r)
        {
            for (int c = 0; c < N; ++c) { a[r][c] = (r == c ? 1.0 : 0.0) - h * q.a[r][c]; b[r][c] = 2.0 * h * q.a[r][c]; }
            b[r][N] = h * q.b[r];
        }
        solve<N, N + 1>(a, b);
        for (int r = 0; r < N; ++r) { for (int c = 0; c < N; ++c) goal[r * N + c] = (float)b[r][c]; goal[N * N + r] = (float)b[r][N]; goal[N * N + N + r] = (float)(q.c[r] * gain); }
        goal[kC - 1] = (float)(q.d * gain);
        if (samples < 1) { land(); return; }
        for (int i = 0; i < kC; ++i) dk[i] = (goal[i] - k[i]) / (float)samples;
        moving = true;
    }
    void land() { for (int i = 0; i < kC; ++i) k[i] = goal[i]; moving = false; }
    inline void glide() { if (moving) for (int i = 0; i < kC; ++i) k[i] += dk[i]; }
    inline v4 tick(v4 u)
    {
        const v4 s = u + u1;
        u1 = u;
        v4 d[N], y = u * all(k[kC - 1]);
        for (int r = 0; r < N; ++r) { v4 t = s * all(k[N * N + r]); for (int c = 0; c < N; ++c) t += x[c] * all(k[r * N + c]); d[r] = t; }
        for (int r = 0; r < N; ++r) { x[r] += d[r]; y += x[r] * all(k[N * N + N + r]); }
        return y;
    }
};

}  // namespace tz
#endif
