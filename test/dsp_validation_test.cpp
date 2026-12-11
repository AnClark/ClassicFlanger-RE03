/**
 * @file dsp_validation_test.cpp
 * @brief Offline numeric validation of the re-implemented original DSP.
 *
 * Compiles standalone against CoreDSP.cpp (no DPF needed):
 *   c++ -std=c++20 -I src dsp_validation_test.cpp src/CoreDSP.cpp -o dsp_test
 *
 * Expected values are derived independently from the reverse-engineered
 * constants/formulas of the original binary.
 */

#include "OriginalDSP.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int gFailures = 0;

static void check(bool cond, const char* msg)
{
    if (!cond) {
        std::printf("FAIL: %s\n", msg);
        ++gFailures;
    } else {
        std::printf("ok  : %s\n", msg);
    }
}

static void checkNear(double a, double b, double tol, const char* msg)
{
    if (std::fabs(a - b) > tol) {
        std::printf("FAIL: %s (got %g, expected %g, tol %g)\n", msg, a, b, tol);
        ++gFailures;
    } else {
        std::printf("ok  : %s (%g)\n", msg, a);
    }
}

int main()
{
    // ── 1. Coefficients @ 44100 Hz ────────────────────────────────────────
    FlangerState st;
    st.reset();
    st.recalcCoefficients(44100.0);

    // delayScale = 0.01 * 44100 / 32768  (original 0x800f4)
    checkNear(st.delayScale, 0.01 * 44100.0 / 32768.0, 1e-9, "delayScale @44.1k");

    // Input LPF DC gain: (n0 + n1 + n0) / (1 - a1 - a2) must be ~1
    {
        const double num = st.lpN0 + st.lpN1 + st.lpN0;
        const double den = 1.0 - st.lpA1 - st.lpA2;
        checkNear(num / den, 1.0, 1e-4, "input LPF DC gain == 1");
    }

    // Input LPF poles inside the unit circle: z^2 - a1 z - a2 = 0
    {
        const double a1 = st.lpA1, a2 = st.lpA2;
        const double disc = a1 * a1 + 4.0 * a2;
        bool stable;
        if (disc >= 0.0) {
            const double r1 = (a1 + std::sqrt(disc)) / 2.0;
            const double r2 = (a1 - std::sqrt(disc)) / 2.0;
            stable = std::fabs(r1) < 1.0 && std::fabs(r2) < 1.0;
        } else {
            stable = std::sqrt(-a2) < 1.0;   // complex pair: |z|^2 = -a2
        }
        check(stable, "input LPF poles inside unit circle");
    }

    // Feedback resonator: denom 1 + b1 z^-1 + b2 z^-2 -> roots of z^2 + b1 z + b2
    {
        const double b1 = st.rB1, b2 = st.rB2;
        const double disc = b1 * b1 - 4.0 * b2;
        bool stable;
        if (disc >= 0.0) {
            const double r1 = (-b1 + std::sqrt(disc)) / 2.0;
            const double r2 = (-b1 - std::sqrt(disc)) / 2.0;
            stable = std::fabs(r1) < 1.0 && std::fabs(r2) < 1.0;
        } else {
            stable = std::sqrt(b2) < 1.0;
        }
        check(stable, "feedback resonator poles inside unit circle");
        check(std::isfinite(st.rC0) && st.rC0 > 0.0f, "resonator c0 > 0");
    }

    // ── 2. Block parameter derivation ─────────────────────────────────────
    {
        // Physical values are passed to the DSP directly
        float p[NUM_PARAMS] = {};
        p[pParamDelay] = 0.1f;    // range minimum -> original n = 0
        p[pParamRate]  = 0.05f;   // range minimum -> original n = 0
        p[pParamDepth] = 50.0f;   // -> n = 0.5
        p[pParamMix]   = 50.0f;   // -> n = 0.5
        p[pParamLevel] = -24.0f;  // range minimum -> n = 0 (K = 0.063096)

        TempoInfo noTempo;
        st.updateBlock(p, 44100.0, noTempo);

        // baseDelay = round(65535 * 0.01 * 0x800f4) = 9 @ Delay=0.1 ms (= 2x samples)
        check(st.baseDelay == 9, "baseDelay(Delay=0.1ms, sr=44100) == 9");
        checkNear(st.delayLen, 9.0 * 0.5, 1e-6, "delayLen = baseDelay * Depth");

        // phaseInc = round(2^32 * 0.05 / 44100) = 4870
        check(st.phaseInc == 4870, "phaseInc(Rate=0.05Hz, sr=44100) == 4870");

        // Wet/dry: K = 31.6226...^0 * 0.063096 = 0.063096
        checkNear(st.wet, 0.063096 * 0.5, 1e-6, "wet @ Level=-24dB, Mix=50%");
        checkNear(st.dry, 0.063096 * 0.5, 1e-6, "dry @ Level=-24dB, Mix=50%");

        // Sync off must not touch the phase even with tempo present
        TempoInfo t;
        t.valid = true; t.bpm = 120.0; t.frame = 12345.0;
        st.phase = 0x12345678u;
        st.updateBlock(p, 44100.0, t);
        check(st.phase == 0x12345678u, "sync off leaves phase untouched");

        // Sync on: physical Rate mapping to normalized 0.5 (mid of 0.05..200):
        // Hz = 0.05 * sqrt(200) -> n = 0.5 -> round(8*0.5) = 4 -> 2^4 = 16
        // idx = round(384/120) = 3 -> shift 1 -> f0 = 32
        // local1 = 32 * 120 / 7680 = 0.5 Hz -> phaseInc = round(2^32 * 0.5 / 44100)
        p[pParamSync] = 1.0f;
        p[pParamRate] = 0.05f * (float)std::sqrt(200.0);
        st.updateBlock(p, 44100.0, t);
        check(st.phaseInc == 48696, "sync phaseInc @120bpm, Rate mid == 48696");
        p[pParamSync] = 0.0f;
    }

    // ── 3. Tap read: signed-fraction fix at negative positions ────────────
    {
        FlangerState t2;
        t2.reset();
        t2.baseDelay = 10;
        t2.writeIdx = 100;
        for (int i = 0; i < FlangerState::kDelayBufferSize; ++i)
            t2.bufL[i] = (float)i;

        // i0 = writeIdx - baseDelay + trunc(pos)
        const float r1 = t2.readTap(t2.bufL, 97.5f);
        // i0 = 100-10+97 = 187 -> interp(187, 188) at .5 -> 187.5
        checkNear(r1, 187.5, 1e-4, "readTap(97.5) linear interpolation");

        // Negative position: pos = -3.2 -> t = -3, frac = -0.2 (SIGNED fix).
        // i0 = 100-10+(-3) = 87 -> buf[87]*1.2 + buf[88]*(-0.2)
        const float r2 = t2.readTap(t2.bufL, -3.2f);
        const float expect2 = 87.0f * 1.2f + 88.0f * (-0.2f);
        checkNear(r2, expect2, 1e-4, "readTap(-3.2) uses signed fraction (bug fix)");
    }

    // ── 4. Integration: 1 s of audio @ defaults, must stay finite ─────────
    {
        FlangerState s;
        s.reset();
        s.recalcCoefficients(44100.0);

        float p[NUM_PARAMS];
        for (int i = 0; i < NUM_PARAMS; ++i)
            p[i] = paramInfo[i].defaultVal;   // physical defaults

        TempoInfo ti;
        s.updateBlock(p, 44100.0, ti);

        double maxAbs = 0.0;
        bool finite = true;
        for (int i = 0; i < 44100; ++i) {
            const float in = (float)(std::sin(2.0 * M_PI * 440.0 * i / 44100.0) * 0.5);
            float ol, orr;
            s.processSample(in, in, ol, orr);
            if (!std::isfinite(ol) || !std::isfinite(orr))
                finite = false;
            maxAbs = std::max(maxAbs, (double)std::fabs(ol));
            maxAbs = std::max(maxAbs, (double)std::fabs(orr));
        }
        check(finite, "1 s @ defaults: outputs finite");
        check(maxAbs < 10.0, "1 s @ defaults: output bounded (< 10)");
        std::printf("     max |out| = %g\n", maxAbs);
    }

    // ── 5. Mix=0 => pure dry path ─────────────────────────────────────────
    {
        FlangerState s;
        s.reset();
        s.recalcCoefficients(44100.0);
        float p[NUM_PARAMS];
        for (int i = 0; i < NUM_PARAMS; ++i)
            p[i] = paramInfo[i].defaultVal;   // physical defaults
        p[pParamMix]  = 0.0f;    // physical 0 %  -> wet = 0
        p[pParamLevel] = -24.0f; // physical min  -> K = 0.063096
        TempoInfo ti;
        s.updateBlock(p, 44100.0, ti);

        bool ok = true;
        for (int i = 0; i < 1000; ++i) {
            const float in = (float)std::sin(2.0 * M_PI * 330.0 * i / 44100.0);
            float ol, orr;
            s.processSample(in, in, ol, orr);
            if (std::fabs(ol - in * 0.063096f) > 1e-6f)
                ok = false;
        }
        check(ok, "Mix=0: output == input * dry (0.063096)");
    }

    // ── 6. LCG noise determinism ──────────────────────────────────────────
    {
        uint32_t stt = 0;
        stt = stt * 0x8088405u + 1u;              // 1
        const double r1 = (double)(int32_t)stt * 2.3283064365386963e-10;
        stt = stt * 0x8088405u + 1u;              // 0x8088406
        const double r2 = (double)(int32_t)stt * 2.3283064365386963e-10;
        checkNear(r1, 2.3283064365386963e-10, 1e-25, "LCG first output");
        check(r2 > 0.0, "LCG second output positive");
    }

    // ── 7. Physical endpoints map onto the original's n=0 / n=1 values ───
    {
        // The combined-pow form must reproduce the original base^1 at max
        // and base^0 at min (checked through the derived DSP values).
        {
            float p[NUM_PARAMS] = {};
            p[pParamDelay] = 10.0f;   // max -> original n = 1
            p[pParamRate]  = 10.0f;   // max -> original n = 1
            p[pParamDepth] = 100.0f;
            p[pParamMix]   = 50.0f;
            p[pParamLevel] = -24.0f;
            TempoInfo nt;
            st.updateBlock(p, 44100.0, nt);

            // Expected from the original formulas with n = 1:
            //   baseDelay = round(65535 * 0.01*100^1 * (0.01*44100/32768)) = 882
            //             = 2 * (10 ms at 44.1 kHz in samples)
            const double expectBd = (double)(int64_t)std::llround(
                65535.0 * 0.01 * 100.0 * (0.01 * 44100.0 / 32768.0));
            check(std::fabs((double)st.baseDelay - expectBd) <= 1.0,
                  "Delay=10ms equals original 100^1 mapping (baseDelay=882)");

            //   phaseInc = round(2^32 * 0.05*200^1 / 44100) = 973914
            const double expectInc = (double)(int64_t)std::llround(
                4294967296.0 * 0.05 * 200.0 / 44100.0);
            check(std::fabs((double)st.phaseInc - expectInc) <= 2.0,
                  "Rate=10Hz equals original 200^1 mapping (phaseInc=973914)");
            std::printf("     baseDelay=%u (expect %g), phaseInc=%d (expect %g)\n",
                        (unsigned)st.baseDelay, expectBd, st.phaseInc, expectInc);
        }

        // GUI scale spot checks through the same path (midpoints)
        {
            float p[NUM_PARAMS] = {};
            p[pParamDelay] = 1.0f;    // 0.1 * 100^0.5 = 1.0 ms
            p[pParamRate]  = 0.70710678f;  // ~0.05 * 200^0.5
            p[pParamDepth] = 50.0f;
            p[pParamMix]   = 50.0f;
            p[pParamLevel] = -24.0f;
            TempoInfo nt;
            st.updateBlock(p, 44100.0, nt);

            // original n = 0.5 at both midpoints:
            const double expectBdMid = (double)(int64_t)std::llround(
                65535.0 * 0.01 * std::sqrt(100.0) * (0.01 * 44100.0 / 32768.0));
            check(std::fabs((double)st.baseDelay - expectBdMid) <= 1.0,
                  "Delay=1ms equals original 100^0.5 mapping (88 entries)");

            const double expectIncMid = (double)(int64_t)std::llround(
                4294967296.0 * 0.05 * std::sqrt(200.0) / 44100.0);
            check(std::fabs((double)st.phaseInc - expectIncMid) <= 2.0,
                  "Rate~0.707Hz equals original 200^0.5 mapping");
        }
    }

    // ── 8. High-feedback stability regression ─────────────────────────────
    //    The original's peak loop gain is 0.95 * |resonator| * |LPF| < 1,
    //    so even at +/-100% Feedback a silence input must produce only the
    //    (tiny) filtered dither floor - no runaway, no self-oscillation.
    //    This pins down the corrected feedback gain constant (0x48493c = 0.95).
    {
        const float feedbackCases[2] = { 100.0f, -100.0f };
        for (int c = 0; c < 2; ++c) {
            FlangerState s;
            s.reset();
            s.recalcCoefficients(44100.0);
            float p[NUM_PARAMS];
            for (int i = 0; i < NUM_PARAMS; ++i)
                p[i] = paramInfo[i].defaultVal;
            p[pParamFeedback] = feedbackCases[c];
            TempoInfo ti;
            s.updateBlock(p, 44100.0, ti);

            double maxAbs = 0.0;
            bool finite = true;
            for (int i = 0; i < 88200; ++i) {   // 2 s of SILENCE (dither only)
                float ol, orr;
                s.processSample(0.0f, 0.0f, ol, orr);
                if (!std::isfinite(ol) || !std::isfinite(orr))
                    finite = false;
                maxAbs = std::max(maxAbs, (double)std::fabs(ol));
                maxAbs = std::max(maxAbs, (double)std::fabs(orr));
            }
            char msg[96];
            std::snprintf(msg, sizeof(msg),
                          "Feedback=%+.0f%% silence: outputs finite", feedbackCases[c]);
            check(finite, msg);
            std::snprintf(msg, sizeof(msg),
                          "Feedback=%+.0f%% silence: stable (no self-oscillation)", feedbackCases[c]);
            check(maxAbs < 0.01, msg);
            std::printf("     fb=%+.0f%%  max |out| over 2 s = %g\n", feedbackCases[c], maxAbs);
        }
    }

    if (gFailures == 0) {
        std::printf("\nALL CHECKS PASSED\n");
        return 0;
    }
    std::printf("\n%d CHECK(S) FAILED\n", gFailures);
    return 1;
}
