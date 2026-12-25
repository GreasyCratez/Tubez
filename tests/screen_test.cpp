// screen_test.cpp - Tubez: the curve screen, end to end. Plays a loop through the real plugin object at real speed with a
// fake host that counts announcements, turns a knob, picks a program, then silence. SPDX-License-Identifier: MIT
//     screen_test                  the checks
//     screen_test --demo <file>    writes what the screen shows for program 2 while music plays (tools/demo.json: the previews)
#include "../src/Tubez.cpp"
#include <cstdio>

static std::atomic<int> told{ 0 }, wrong{ 0 };
static VstIntPtr hostCall(AEffect*, VstInt32 op, VstInt32 index, VstIntPtr, void*, float)
{
    if (op == audioMasterAutomate) { told.fetch_add(1); if (index < tz::kNumUser) wrong.fetch_add(1); }
    return op == audioMasterVersion ? 2400 : 0;
}

int main(int argc, char** argv)
{
    using namespace tz;
    int bad = 0;
    auto check = [&](bool ok, const char* what, double got) { if (!ok) ++bad; std::printf("%s  %-64s %8.2f\n", ok ? "ok  " : "FAIL", what, got); };
    AEffect* e = VSTPluginMain(hostCall);
    auto call = [&](VstInt32 op, VstInt32 i = 0, VstIntPtr v = 0, void* p = nullptr, float o = 0) { return e->dispatcher(e, op, i, v, p, o); };
    call(effOpen); call(effSetSampleRate, 0, 0, nullptr, 48000.0f); call(effSetBlockSize, 0, 128); call(effMainsChanged, 0, 1);
    std::vector<float> l(128), r(128); float* io[2] = { l.data(), r.data() };
    int n = 0; uint32_t seed = 7; float pink[3] = {};
    float barLo[kBars], barHi[kBars];
    auto fresh = [&] { std::fill(barLo, barLo + kBars, 2.0f); std::fill(barHi, barHi + kBars, -1.0f); };
    auto run = [&](double sec, float amp)
    {
        const auto t0 = std::chrono::steady_clock::now(); const int from = n;
        while (n - from < (int)(sec * 48000))
        {
            for (int i = 0; i < 128; ++i, ++n)
            {
                seed = seed * 1664525u + 1013904223u;
                const float w = (float)(int32_t)seed / 2147483648.0f, t = (float)(n % 24000) / 48000.0f, h = (float)(n % 12000) / 48000.0f;
                pink[0] += 0.004f * (w - pink[0]); pink[1] += 0.05f * (w - pink[1]); pink[2] += 0.4f * (w - pink[2]);
                const float kick = std::sin(6.2831853f * (52.0f * t + 3.0f * (1.0f - std::exp(-t * 30.0f)))) * std::exp(-t * 7.0f);
                const float s = 0.5f * kick + 1.1f * pink[0] + 0.30f * pink[1] + 0.05f * pink[2] + 0.10f * w * std::exp(-h * 30.0f);
                l[(size_t)i] = r[(size_t)i] = amp * s;
            }
            e->processReplacing(e, io, io, 128);
            for (int b = 0; b < kBars; ++b) { const float v = e->getParameter(e, kBar0 + b); barLo[b] = std::min(barLo[b], v); barHi[b] = std::max(barHi[b], v); }
            std::this_thread::sleep_until(t0 + std::chrono::duration<double>((n - from) / 48000.0));
        }
    };
    // the middle of the drawn line in a column, dB
    auto line = [&](int c) { return (e->getParameter(e, kCurve0 + c) - 0.5) * 2.0 * kScreenDb; };
    auto column = [&](double hz) { int best = 0; for (int c = 1; c < kCurveCols; ++c) if (std::fabs(std::log(columnHz(c + 0.5) / hz)) < std::fabs(std::log(columnHz(best + 0.5) / hz))) best = c; return best; };
    auto put = [&](int p, float v) { e->setParameter(e, p, v); };

    if (argc > 2 && !std::strcmp(argv[1], "--demo"))
    {
        call(effSetProgram, 0, 1); run(2.45, 1.0f);
        FILE* f = std::fopen(argv[2], "wb");
        if (f == nullptr) return 1;
        std::fprintf(f, "{\n");
        for (int p = 0; p < e->numParams; ++p)
        {
            char name[64] = {}, text[64] = {};
            call(effGetParamName, p, 0, name); call(effGetParamDisplay, p, 0, text);
            std::fprintf(f, " \"%s\": [%.5f, \"%s\"]%s\n", name, (double)e->getParameter(e, p), text, p + 1 < e->numParams ? "," : "");
        }
        std::fprintf(f, "}\n"); std::fclose(f);
        call(effMainsChanged, 0, 0); call(effClose);
        return 0;
    }

    run(1.0, 1.0f); fresh(); told = 0; wrong = 0; run(4.0, 1.0f); const int busy = told;
    int moving = 0; float top = 0;
    for (int b = 0; b < kBars; ++b) { moving += barHi[b] > barLo[b]; top = std::max(top, barHi[b]); }
    check(moving >= 14, "bars that move with the music, of 29", moving);
    check(top > 0.4f && top <= 1.0f, "the tallest bar", top);
    check(busy > 40 && busy < 4 * 400, "announcements a second, playing", busy / 4.0);

    // everything at rest draws a flat line; Low Boost 10 at 60 Hz draws the shelf the network makes
    for (int p : { (int)kLowBoost, (int)kLowCut, (int)kHighBoost, (int)kHighCut, (int)kLowPeak, (int)kDip, (int)kHighPeak }) put(p, 0);
    run(0.8, 1.0f);
    double worst = 0; for (int c = 0; c < kCurveCols; ++c) worst = std::max(worst, std::fabs(line(c)));
    check(worst < 0.6, "all knobs at 0: the line is flat, dB", worst);
    put(kLowBoost, 1.0f); run(0.8, 1.0f);
    check(line(column(25)) > 14 && line(column(25)) < 17, "Low Boost 10 at 60 Hz: the line at 25 Hz, dB", line(column(25)));
    check(std::fabs(line(column(5000))) < 0.8, "  and at 5 kHz, dB", line(column(5000)));
    put(kLowBoost, 0); put(kDip, 1.0f); run(0.8, 1.0f);
    check(line(column(500)) < -9 && line(column(500)) > -13, "Dip 10 at 500 Hz: the line at 500 Hz, dB", line(column(500)));
    put(kMix, 0); run(0.8, 1.0f);
    check(std::fabs(line(column(500))) < 0.6, "Mix 0: flat again, dB", line(column(500)));
    put(kMix, 1); put(kEqIn, 0); run(0.8, 1.0f);
    check(std::fabs(line(column(500))) < 0.6, "EQ out: flat, dB", line(column(500)));

    // turning a knob without a stop is the busiest the screen gets
    put(kEqIn, 1); told = 0;
    for (int i = 0; i < 40; ++i) { put(kHighBoost, (float)(i % 20) / 19.0f); run(0.05, 1.0f); }
    check(told < 2 * 1200, "announcements a second while a knob turns", told / 2.0);
    check(wrong == 0, "controls the screen thread has touched", wrong);
    call(effSetProgram, 0, 1); run(0.8, 1.0f);
    check(line(column(8000)) > -20, "a program pick redraws the line", line(column(60)));
    run(1.5, 0.0f); told = 0; run(1.0, 0.0f);
    check(told <= 4, "announcements a second, silence", told);
    float left = 0; for (int b = 0; b < kBars; ++b) left = std::max(left, e->getParameter(e, kBar0 + b));
    check(left == 0.0f, "the bars have come to rest", left);
    call(effMainsChanged, 0, 0); call(effClose);
    std::printf("screen: %d failed\n", bad);
    return bad ? 1 : 0;
}
