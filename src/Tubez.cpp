// Tubez.cpp - Tubez: a passive tube equalizer of the 1950s with its mid-range companion. Insert effect for standalone MPCs.
//
// SPDX-License-Identifier: MIT
//
// The sound is in src/tz_engine.h (signal flow in its header) and src/tz_net.h (the two networks, from their parts); the
// parameter list, the value texts and the programs are in src/tz_params.h. This file feeds the engine and draws the screen:
// 136 columns of the real response curve and 29 bars of what comes in. Those are read-only
// parameters appended after the controls; nothing in the sound reads them.
//
// Threads: a screen thread computes the curve and the spectrum, writes those parameters and announces them (the Pumpz /
// Clampz pattern, tested on a Key 61). The curve is computed only after a knob moved, at most 20 announcements per 30 ms; the
// spectrum moves 8 times a second in 2 dB steps; nothing is announced in silence. process() never calls the host (the
// exception: the short report after a preset pick, gc_preset_report.h) and shares only relaxed atomics with the screen thread.
//
// prepare() / reset() may arrive on another thread while process() runs, so they only raise a flag.

#include "mpc_plugin.h"
#include "gc_preset_report.h"   // the MPC's knobs follow a preset pick
#include "tz_engine.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace tz;

class Tubez : public mpc::Plugin
{
public:
    Tubez() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        knob(kOutput);
        addParam(boolParam("eqin", "EQ In", true));                // out: every boost and cut at zero, the tubes stay in
        list("lowfreq", "Low Freq", { "20 Hz", "30 Hz", "60 Hz", "100 Hz" }, 2);
        knob(kLowBoost); knob(kLowCut);
        list("highfreq", "High Freq", { "3 kHz", "4 kHz", "5 kHz", "8 kHz", "10 kHz", "12 kHz", "16 kHz" }, 4);
        knob(kHighBoost); knob(kBandwidth);
        list("cutfreq", "Cut Freq", { "5 kHz", "10 kHz", "20 kHz" }, 2);
        knob(kHighCut);
        list("peakfreq", "Low Peak Freq", { "200 Hz", "300 Hz", "500 Hz", "700 Hz", "1 kHz" }, 1);
        knob(kLowPeak);
        list("dipfreq", "Dip Freq", { "200 Hz", "300 Hz", "500 Hz", "700 Hz", "1 kHz", "1.5 kHz", "2 kHz", "3 kHz", "4 kHz", "5 kHz", "7 kHz" }, 2);
        knob(kDip);
        list("hpfreq", "High Peak Freq", { "1.5 kHz", "2 kHz", "3 kHz", "4 kHz", "5 kHz" }, 2);
        knob(kHighPeak); knob(kDrive); knob(kMix);
        list("works", "Works On", { "Stereo", "Mid", "Side" }, 0);
        addParam(boolParam("match", "Match", true));               // the curve's own change of loudness, taken back
        for (int p = kRing; p <= kHum; ++p) knob(p);               // BENT
        list("b_caps", "Caps", { "Fresh", "Dry", "Leaky" }, 0);
        addParam(boolParam("bend", "Bend", false));
        char id[16], name[20];
        auto show = [&](const char* i, const char* n, int k, float def)
        { std::snprintf(id, sizeof id, i, k); std::snprintf(name, sizeof name, n, k + 1); Param p = floatParam(id, name, 0, 1, def, "", 4); p.automatable = false; addParam(p); };
        for (int i = 0; i < kCurveCols; ++i) show("d_c%03d", "Curve %d", i, 0.5f);
        for (int i = 0; i < kBars; ++i) show("d_s%02d", "Bar %d", i, 0.0f);
        show("d_tap%d", "Glass %d", 0, 0.0f);
        if (numParams() != kNumParams) mpc::log("Tubez: parameter count mismatch");
        for (const Prog& p : kProgs)
        {
            std::vector<float> v((size_t)kNumParams, 0.0f);
            std::copy(p.v, p.v + kNumUser, v.begin());
            std::fill(v.begin() + kCurve0, v.begin() + kBar0, 0.5f);
            addProgram(p.name, v);
        }
        for (int i = 0; i < kNumUser; ++i)                         // the grids, so process() needs no pow()
        {
            const int c = controlOf(i);
            if (c < 0) continue;
            grid_[i].resize((size_t)kCtl[c].steps);
            for (int k = 0; k < kCtl[c].steps; ++k) grid_[i][(size_t)k] = valueAt(kCtl[c], k);
        }
        std::fill(std::begin(shown_), std::end(shown_), -1.0f);
        for (int i = 0; i < kFft; ++i) window_[(size_t)i] = 0.5f - 0.5f * std::cos(6.2831853f * (float)i / (float)kFft);
        for (int i = 0; i < kFft / 2; ++i) { cos_[(size_t)i] = std::cos(6.2831853f * (float)i / (float)kFft); sin_[(size_t)i] = std::sin(6.2831853f * (float)i / (float)kFft); }
    }

    ~Tubez() override { stopScreen(); }

    // Called by the entry point below: the thread never sees a half-built or half-deleted plugin.
    void startScreen()
    {
#if !defined(__wasm__)
        if (!screen_.joinable()) screen_ = std::thread([this] { screenLoop(); });
#endif
    }
    void stopScreen()
    {
        { std::lock_guard<std::mutex> lk(mutex_); stop_.store(true); }
        wake_.notify_all();
        if (screen_.joinable()) screen_.join();
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        pendingFs_.store(sampleRate > 1000.0 ? sampleRate : 44100.0, std::memory_order_release);
    }
    void reset() override
    {
        resetPending_.store(true, std::memory_order_release);
        resync_.store(true, std::memory_order_release);            // a load: show everything again
    }

    void process(mpc::ProcessContext& ctx) override
    {
        mpc::ScopedDenormalsOff noDenormals;
        const double fs = pendingFs_.exchange(0.0, std::memory_order_acq_rel);
        if (fs > 0.0) { engine_.prepare((float)fs); rate_.store((float)fs, std::memory_order_relaxed); resetPending_.store(false, std::memory_order_relaxed); }
        if (resetPending_.exchange(false, std::memory_order_acq_rel)) engine_.reset();
        if (ctx.numInputs < 1 || ctx.numOutputs < 1) return;
        Settings s;
        for (int i = 0; i < kNumUser; ++i)
            s.v[i] = grid_[i].empty() ? get(i) : grid_[i][(size_t)gridStep(i)];
        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : inL;
        for (int pos = 0; pos < ctx.numFrames; pos += kScratch)
        {
            const int n = std::min(kScratch, ctx.numFrames - pos);
            engine_.process(s, inL + pos, inR + pos, ctx.outputs[0] + pos, ctx.numOutputs > 1 ? ctx.outputs[1] + pos : scratch_, n);
        }
    }

    bool formatValue(int index, float v, std::string& out) override
    {
        if (index >= kNumUser) { out.clear(); return true; }
        const int c = controlOf(index);
        if (c < 0) return false;
        out = textOf(kCtl[c], valueAt(kCtl[c], stepOf(kCtl[c], v)));
        return true;
    }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Tubez";
        i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('T', 'u', 'b', 'z');   // == "uid" in plugin.json
        i.version = 1000;                                 // 0.1.0 = X*10000 + Y*1000 + Z*10
        i.isInstrument = false;
        i.numInputs = 2;
        i.numOutputs = 2;
        i.sendsMidi = false;
        i.wantsMidi = false;
        i.tailSamples = 0;
        return i;
    }

    void knob(int p)
    {
        const Control& k = kCtl[controlOf(p)];
        addParam(mpc::floatParam(k.id, k.name, k.lo, k.hi, k.def, "", 2));
    }
    void list(const char* id, const char* name, std::vector<std::string> items, int def) { addParam(mpc::choiceParam(id, name, std::move(items), def)); }
    int gridStep(int i) const
    {
        const int last = (int)grid_[i].size() - 1;
        return std::min(std::max((int)(getNormalised(i) * (float)last + 0.5f), 0), last);
    }

    // ---- screen thread ----
    static constexpr int kShownCount = kNumParams - kNumUser, kFft = 4096;

    void screenLoop()
    {
        std::unique_lock<std::mutex> lk(mutex_);
        while (!stop_.load())
        {
            wake_.wait_for(lk, std::chrono::milliseconds(30), [this] { return stop_.load(); });
            if (!stop_.load()) screenTick();
        }
    }

    void show(int p, float norm)       // announced only when it changed (or something else wrote it)
    {
        const int i = p - kNumUser;
        if (getNormalised(p) == norm && shown_[i] == norm) return;
        setNormalised(p, norm);
        shown_[i] = norm;
        notifyHostParameterChanged(p);
    }

    // the response of both units with Mix, as the engine makes it
    void computeCurve(const Settings& s)
    {
        ProgParts p; MidParts m;
        partsOf(s, p, m);
        const double mix = s.v[kMix] * 0.01;                       // the shape around 0 dB; Match and Output only move it up and down
        for (int i = 0; i < kCurveCols; ++i)
        {
            const Cx h = eqResponse(p, m, flat_, columnHz(i + 0.5)) * mix + (1.0 - mix);
            const double y = (10.0 * std::log10(std::max(h.mag2(), 1e-9)) / kScreenDb * 0.5 + 0.5) * kScreenRows;       // pixels from the bottom
            curve_[i] = (float)std::min(std::max(std::floor(y + 0.5), 0.0), (double)kScreenRows) / (float)kScreenRows;
        }
    }

    void spectrum()
    {
        Tap& t = engine_.tap();
        const uint32_t end = t.count.load(std::memory_order_acquire);
        const float fs = rate_.load(std::memory_order_relaxed);
        float power = 0;
        if (end != tapSeen_)                                       // stands still while the plugin is not called
            for (int i = 0; i < kFft; ++i)
            {
                const float x = t.ring[(end - (uint32_t)kFft + (uint32_t)i) % (uint32_t)Tap::kSize].load(std::memory_order_relaxed);
                power += x * x; re_[(size_t)i] = x * window_[(size_t)i]; im_[(size_t)i] = 0;
            }
        tapSeen_ = end;
        const bool sound = power > 1e-6f;
        if (sound) fft();
        for (int b = 0; b < kBars; ++b)
        {
            float level = 0;
            if (sound)
            {
                const double f0 = 20.0 * std::pow(1000.0, (double)b / kBars), f1 = 20.0 * std::pow(1000.0, (b + 1.0) / kBars), bin = fs / kFft;
                double e = 0;
                const int a = (int)std::ceil(f0 / bin), z = std::min((int)std::floor(f1 / bin), kFft / 2 - 1);
                auto pw = [this](int k) { return (double)re_[(size_t)k] * re_[(size_t)k] + (double)im_[(size_t)k] * im_[(size_t)k]; };
                if (z - a < 2) { const double c = std::sqrt(f0 * f1) / bin; const int k = std::min((int)c, kFft / 2 - 2); e = (pw(k) + (pw(k + 1) - pw(k)) * (c - k)) * (f1 - f0) / bin; }
                else for (int k = a; k <= z; ++k) e += pw(k);
                const double db = 10.0 * std::log10(e * 10.667 / ((double)kFft * kFft) + 1e-12) + 2.0 * std::log2(std::max(f0, 60.0) / 1000.0);      // a sine at full scale = 0 at 1 kHz
                level = clampf((float)(db + 58.0) / 52.0f, 0, 1);
            }
            bar_[b] = std::max(level, bar_[b] * 0.72f - 0.01f);
            show(kBar0 + b, std::floor(std::max(bar_[b], 0.0f) * (float)kBarRows + 0.5f) / (float)kBarRows);
        }
    }
    void fft()                                                     // radix 2, in place
    {
        for (int i = 1, j = 0; i < kFft; ++i) { int bit = kFft >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) { std::swap(re_[(size_t)i], re_[(size_t)j]); std::swap(im_[(size_t)i], im_[(size_t)j]); } }
        for (int len = 2; len <= kFft; len <<= 1)
            for (int i = 0; i < kFft; i += len)
                for (int k = 0; k < len / 2; ++k)
                {
                    const size_t a = (size_t)(i + k), b = a + (size_t)(len / 2), w = (size_t)(k * (kFft / len));
                    const float xr = re_[b] * cos_[w] + im_[b] * sin_[w], xi = im_[b] * cos_[w] - re_[b] * sin_[w];
                    re_[b] = re_[a] - xr; im_[b] = im_[a] - xi; re_[a] += xr; im_[a] += xi;
                }
    }

    void screenTick()
    {
        const bool again = resync_.exchange(false, std::memory_order_acq_rel);
        if (again) std::fill(std::begin(shown_), std::end(shown_), -1.0f);
        ++beat_;
        Settings s;
        bool moved = again || beat_ == 1;
        for (int i = 0; i < kNumUser; ++i) { s.v[i] = get(i); if (s.v[i] != last_.v[i]) moved = true; }
        if (moved) { last_ = s; computeCurve(s); }
        int budget = again ? kCurveCols : 20;                      // going round, so every column gets its turn
        for (int k = 0, i = at_; k < kCurveCols && budget > 0; ++k, i = (i + 1) % kCurveCols)
        {
            const int p = kCurve0 + i;
            if (getNormalised(p) == curve_[i] && shown_[p - kNumUser] == curve_[i]) continue;
            show(p, curve_[i]); --budget;
            at_ = (i + 1) % kCurveCols;
        }
        if (beat_ % 4 == 0) spectrum();
    }

    static constexpr int kScratch = 1024;
    Engine engine_;
    std::vector<float> grid_[kNumUser];
    std::atomic<double> pendingFs_{ 44100.0 };
    std::atomic<bool> resetPending_{ false };
    float scratch_[kScratch] = {};
    std::atomic<float> rate_{ 44100.0f };

    // screen thread only, apart from the atomics
    float shown_[kShownCount];
    uint32_t beat_ = 0, tapSeen_ = 0;
    int at_ = 0;
    Settings last_{};
    FlatGain flat_;
    float curve_[kCurveCols] = {}, bar_[kBars] = {};
    std::vector<float> re_ = std::vector<float>(kFft), im_ = std::vector<float>(kFft), window_ = std::vector<float>(kFft), cos_ = std::vector<float>(kFft / 2), sin_ = std::vector<float>(kFft / 2);

    std::thread screen_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::atomic<bool> stop_{ false }, resync_{ false };
};

// Entry: GC_PLUGIN_ENTRY's (gc_preset_report.h), plus the screen thread: started once the plugin object is completely
// built, stopped on effClose before it is deleted.
namespace {
VstIntPtr tubezDispatcher(AEffect* e, VstInt32 opcode, VstInt32 index, VstIntPtr value, void* ptr, float opt)
{
    if (opcode == effClose && e != nullptr && e->object != nullptr)
        static_cast<Tubez*>(static_cast<mpc::Plugin*>(e->object))->stopScreen();
    return gc::PresetReporting<Tubez>::dispatcher(e, opcode, index, value, ptr, opt);
}
}  // namespace

extern "C" MPC_EXPORT AEffect* VSTPluginMain(audioMasterCallback host)
{
    AEffect* e = gc::PresetReporting<Tubez>::create(host);
    if (e == nullptr) return nullptr;
    e->dispatcher = &tubezDispatcher;
    if (e->object != nullptr) static_cast<Tubez*>(static_cast<mpc::Plugin*>(e->object))->startScreen();
    return e;
}
#if defined(__APPLE__)
extern "C" MPC_EXPORT AEffect* main_macho(audioMasterCallback host) { return VSTPluginMain(host); }
#endif
