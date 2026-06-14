#include "OriginalDSP.hpp"

#include <cmath>
#include <bit>
#include <cstring>

// ─────────────────────────────────────────────────────────────────────────────
// Constants decoded from the original binary (offsets in parentheses)
// ─────────────────────────────────────────────────────────────────────────────

/** @brief 1 / sqrt(2) as the original's exact float (0x3F34FDF4). */
static constexpr float kInvQ = std::bit_cast<float>(0x3f34fdf4u);

/** @brief Input LPF frequency for sr >= 44100 (0x47F57000). */
static constexpr float kLpFreqHigh = 125664.0f;

/** @brief Input LPF frequency multiplier for sr < 44100 (0x483f7c). */
static constexpr double kLpFreqLowScale = 4.618;

/** @brief Resonator building blocks (0x483f94 / 0x483fa0 / 0x483fac / 0x483fb0). */
static constexpr double kResSqrt  = 1324288.0;
static constexpr double kResFreqC = 10.283185307179586;  // 4 + 2*PI
static constexpr double kResDiv   = 7900.0;
static constexpr float  kResHalf  = 0.5f;

/** @brief Block-level constants (0x4843xx / 0x4844xx). */
static constexpr double kDelayExpBase   = 164.0;               // 0x4843b8
static constexpr double kDelayExpScale  = 0.0178125;           // 0x4843c4
static constexpr double kRateExpBase    = 328.0;               // 0x4843d0
static constexpr double kRateExpScale   = 0.08125;             // 0x4843dc
static constexpr double kSyncThreshold  = 0.5;                 // 0x4843e8
static constexpr double kSyncTempoDiv   = 384.0;               // 0x4843ec
static constexpr double kRateOctMul     = 8.0;                 // 0x4843f0
static constexpr double kSyncDivBase    = 4.0;                 // 0x4843f4
static constexpr double kSyncRateDiv    = 7680.0;              // 0x484400
static constexpr double kPow2_32        = 4294967296.0;        // 0x484404
static constexpr double kDelayScaleNum  = 65535.0;             // 0x484408
static constexpr double kLevelGainBase  = 47.622606821351596;  // 0x48440c
static constexpr double kLevelGainScale = 0.12559599999999999; // 0x484418
static constexpr double kFeedbackCenter = 0.5;                 // 0x4848fc
static constexpr double kLfoDepthScale  = 2.05;                // 0x48492c
static constexpr double kNoiseScale     = 1.1960464477539063e-07; // 0x484900

// ── Physical -> original-formula mappings ───────────────────────────────────
// The original computes base^n with n = log(x/xmin)/log(xmax/xmin).  Substituting:
//   base^n = (x/xmin) ^ (log(base)/log(xmax/xmin))
// lets the DSP consume physical values in a single pow(), mathematically
// identical to the original (ULP-level rounding differences only).
//   Delay: ms  in [0.1, 10]  -> 164^n, n = ln(ms/0.1)/ln(100)
//   Rate : Hz  in [0.05, 10] -> 328^n, n = ln(Hz/0.05)/ln(200)
static const double kDelayPowRatio = std::log(kDelayExpBase) / std::log(100.0); // = ln164/ln100
static const double kRatePowRatio  = std::log(kRateExpBase)  / std::log(200.0); // = ln328/ln200
static const double kRateNormLog   = std::log(200.0);          // denominator of rateHz->n
static constexpr double kRateHzMin  = 0.05;                    // Rate range minimum

/** @brief LCG noise parameters (original: global state at DATA 0x486008). */
static constexpr uint32_t kLcgMult  = 0x8088405u;
static constexpr double   kLcgScale = 2.3283064365386963e-10; // 2^-32 (0x486068)

// ─────────────────────────────────────────────────────────────────────────────
// Reset / coefficient recalculation (original 0x483fb8 / 0x483bec)
// ─────────────────────────────────────────────────────────────────────────────

void FlangerState::reset()
{
    std::memset(bufL, 0, sizeof(bufL));
    std::memset(bufR, 0, sizeof(bufR));

    phase = phasePrev = 0u;
    phaseInc = 0;
    writeIdx = 0u;
    baseDelay = 0u;
    delayLen = 0.0f;
    delayScale = 0.0f;

    x1L = x2L = x1R = x2R = 0.0f;
    y1L = y2L = y1R = y2R = 0.0f;
    fbL = fbR = 0.0f;

    lpA1 = lpA2 = lpN0 = lpN1 = 0.0f;
    rB1 = rB2 = rC0 = 0.0f;
    wet = dry = 0.0f;
    feedbackNorm = spreadNorm = 0.0f;
    rng = 0u;
}

void FlangerState::recalcCoefficients(double sampleRate)
{
    // 0x800f4 = 0.0178125 * sr / 32768 (used for the base delay in updateBlock)
    delayScale = (float)(kDelayExpScale * sampleRate / 32768.0);

    // ── Input low-pass: 2nd-order Butterworth via bilinear transform ──────
    // original: freq = (sr >= 44100) ? 125664.0f : 4.618 * sr
    const double freq = (sampleRate >= 44100.0)
                        ? (double)kLpFreqHigh
                        : (kLpFreqLowScale * sampleRate);

    // A = 0.25 * freq / sr ; t = cot(A) = cos(A) / sin(A)
    const double a = 0.25 * freq / sampleRate;
    const float  t = (float)(std::cos(a) / std::sin(a));

    // p = exp(2 * ln t)  (the original computes t^2 via fyl2x + f2xm1)
    const double p = std::exp(2.0 * std::log((double)t));

    // D = p + t/0.70703125 + 1
    const double u = (double)t / (double)kInvQ;
    const double D = p + u + 1.0;

    lpN0 = (float)(1.0 / D);   // original 0x800f8  (== 0x80154)
    lpN1 = (float)(2.0 / D);   // original 0x800fc
    lpA1 = (float)((2.0 * p - 2.0) / D);      // original 0x80100
    lpA2 = (float)(-(p + 1.0 - u) / D);       // original 0x80104

    // ── Feedback resonator ────────────────────────────────────────────────
    // t2 = cot(0.5 * sqrt(1324288) * (4 + 2*PI) / sr), Q = sqrt(1324288) / 7900
    const double b  = (kResHalf * std::sqrt(kResSqrt) * kResFreqC) / sampleRate;
    const float  t2 = (float)(std::cos(b) / std::sin(b));
    const double Q  = std::sqrt(kResSqrt) / kResDiv;

    const double p2 = std::exp(2.0 * std::log((double)t2));
    const double u2 = (double)t2 / Q;
    const double D2 = p2 + u2 + 1.0;

    rB1 = (float)(2.0 * (1.0 - p2) / D2);   // original 0x80114
    rB2 = (float)((p2 + 1.0 - u2) / D2);    // original 0x80118
    rC0 = (float)(u2 / D2);                 // original 0x80108 (c1 = 0, c2 = -c0)
}


// ─────────────────────────────────────────────────────────────────────────────
// Per-block parameter derivation (original FUN_004840f8)
// ─────────────────────────────────────────────────────────────────────────────

/** @brief Tempo bucket -> power-of-two shift for the sync rate (original switch). */
static int syncBucketShift(uint16_t idx)
{
    if (idx <= 1)   return 0;   // {0,1}
    if (idx <= 3)   return 1;   // {2,3}
    if (idx <= 7)   return 2;   // {4..7}
    if (idx <= 15)  return 3;   // {8..15}
    if (idx <= 31)  return 4;   // {16..31}
    if (idx <= 63)  return 5;   // {32..63}
    if (idx <= 127) return 6;   // {64..127}
    if (idx <= 255) return 7;   // {128..255}
    if (idx <= 511) return 8;   // {256..511}
    return 0;                   // default: keep unshifted
}

void FlangerState::updateBlock(const float params[NUM_PARAMS], double sampleRate,
                               const TempoInfo& tempo)
{
    const float delayMs  = params[pParamDelay];    // 0.1 .. 10 ms
    const float rateHz   = params[pParamRate];     // 0.05 .. 10 Hz
    const float depthPct = params[pParamDepth];    // 0 .. 100 %
    const float mixPct   = params[pParamMix];      // 0 .. 100 %
    const float levelDb  = params[pParamLevel];    // -24 .. +6 dB

    // local0 = 0.0178125 * 164^n , n = ln(ms/0.1)/ln(100)   (original 0x4843b8/c4)
    // local1 = 0.08125   * 328^n , n = ln(Hz/0.05)/ln(200)  (original 0x4843d0/dc)
    const float local0 = (float)(kDelayExpScale * std::pow((double)delayMs * 10.0, kDelayPowRatio));
    float       local1 = (float)(kRateExpScale  * std::pow((double)rateHz * 20.0, kRatePowRatio));

    // ── Sync mode (original: only when Sync > 0.5 AND tempo valid) ───────
    if (params[pParamSync] > (float)kSyncThreshold && tempo.valid && tempo.bpm > 0.0)
    {
        // n = ln(Hz/0.05)/ln(200), the original's normalized Rate value;
        // the rest of the sync math (round(8n) -> 4^.. -> bucket) is unchanged.
        const double nRate = std::log((double)rateHz / kRateHzMin) / kRateNormLog;

        // idx = round(384 / tempo), stored in a 16-bit field in the original
        const uint16_t idx = (uint16_t)(int64_t)std::llround(kSyncTempoDiv / tempo.bpm);

        // edi = round(4 ^ round(8 * nRate))
        const int64_t n   = (int64_t)std::llround(kRateOctMul * nRate);
        const int32_t edi = (int32_t)std::llround(std::pow(kSyncDivBase, (double)n));

        const int f0 = edi << syncBucketShift(idx);
        local1 = (float)((double)f0 * tempo.bpm / kSyncRateDiv);

        // Align phase to host position: round(2^32 * local1 * frame / sr).
        // The original writes the phase only when this value changes (0x8018c).
        const double    v  = kPow2_32 * (double)local1 * tempo.frame / sampleRate;
        const uint32_t  lo = (uint32_t)(int64_t)std::llround(v);
        if (lo != phasePrev)
            phase = lo;
        phasePrev = lo;
    }

    // Phase increment (original 0xe0): round(2^32 * local1 / sr), stored as int32
    phaseInc = (int32_t)(int64_t)std::llround(kPow2_32 * (double)local1 / sampleRate);

    // Base delay in 2x-entries (original 0xec): round(65535 * local0 * 0x800f4)
    const double bd = kDelayScaleNum * (double)local0 * (double)delayScale;
    baseDelay = (uint16_t)(int64_t)std::llround(bd);

    // Modulated delay length (original 0x8017c): baseDelay * Depth(norm)
    delayLen = (float)baseDelay * (depthPct * 0.01f);

    // Wet/dry gains (original 0x8015c / 0x80160):
    //   K = 47.622606821351596^n * 0.12559599999999999, n = (dB + 24) / 30
    //   wet = K * Mix(norm), dry = K * (1 - Mix(norm))
    const double levelGain = std::pow(kLevelGainBase, ((double)levelDb + 24.0) / 30.0);
    const double mix       = (double)mixPct * 0.01;
    wet = (float)(levelGain * (kLevelGainScale * mix));
    dry = (float)(levelGain * (kLevelGainScale * (1.0 - mix)));

    // Values consumed by processSample() (original reads them per sample
    // from the parameter block; we pre-convert once per block).
    feedbackNorm = (params[pParamFeedback] + 100.0f) * 0.005f;  // -> [0,1]
    spreadNorm   = params[pParamSpread];                        // switch: 0 or 1
}

// ─────────────────────────────────────────────────────────────────────────────
// Per-sample processing (original processSample at 0x484428)
// ─────────────────────────────────────────────────────────────────────────────

void FlangerState::processSample(float inL, float inR, float& outL, float& outR)
{
    // ── 1. Noise (original 0x402c08 + scaling at 0x484900) ───────────────
    //    LCG: state = state * 0x8088405 + 1 (32-bit wrap), scale = 2^-32
    //    with a SIGNED integer conversion, exactly like the original's fildll.
    rng = rng * kLcgMult + 1u;
    const double r     = (double)(int32_t)rng * kLcgScale;
    const float  noise = (float)((r - kFeedbackCenter) * kNoiseScale);

    // ── 2. 2x oversampled write loop (original loop with cVar1 = 2) ───────
    //    Same input both iterations; the filter states update each iteration.
    for (int i = 0; i < 2; ++i)
    {
        ++writeIdx;   // 16-bit wrap, like the original's incw

        // Input sums: (in + feedback) + noise
        const float sumL = (inL + fbL) + noise;
        const float sumR = (inR + fbR) + noise;

        // All-pole stage: x[n] = sum + a1*x[n-1] + a2*x[n-2]
        const float xL = (lpA1 * x1L + sumL) + lpA2 * x2L;
        const float xR = (lpA1 * x1R + sumR) + lpA2 * x2R;

        // Numerator: y[n] = (x[n] + 2*x[n-1] + x[n-2]) / D  (N2 == N0)
        const float yL = (lpN0 * xL + lpN1 * x1L) + lpN0 * x2L;
        const float yR = (lpN0 * xR + lpN1 * x1R) + lpN0 * x2R;

        x2L = x1L; x1L = xL;
        x2R = x1R; x1R = xR;

        bufL[writeIdx] = yL;
        bufR[writeIdx] = yR;
    }

    // ── 3. LFO (original 0x48458e block) ──────────────────────────────────
    //    lfo0 = |(int32)(phase - 2^31) / 2^31| - 0.5   (triangle, +-0.5)
    //    NOTE: the original's 0.7 soft-clip branch is dead code (|lfo0| <= 0.5
    //    always), so it is omitted here - behaviour is identical.
    const int32_t ph0  = (int32_t)(phase - 0x80000000u);
    const float   lfo0 = std::fabs((float)ph0 / 2147483648.0f) - (float)kFeedbackCenter;
    phase = phase + (uint32_t)phaseInc;
    const float lfo = (float)(kLfoDepthScale * (double)lfo0);   // 2.05 * lfo0

    // ── 4. Tap reads ──────────────────────────────────────────────────────
    //    Left tap:  pos = (lfo + 0.5) * delayLen
    //    Right tap: pos = ((1 - 2*Spread) * lfo + 0.5) * delayLen
    const float pos1 = (lfo + (float)kFeedbackCenter) * delayLen;
    const float tapL = readTap(bufL, pos1);

    const float pos2 = ((1.0f - 2.0f * spreadNorm) * lfo + (float)kFeedbackCenter) * delayLen;
    const float tapR = readTap(bufR, pos2);

    // ── 5. Dry/wet output (original 0x484792) ─────────────────────────────
    outL = tapL * wet + inL * dry;
    outR = tapR * wet + inR * dry;

    // ── 6. Feedback resonator, once per sample (original 0x4847ca) ────────
    //    y[n] = tap - b1*y[n-1] - b2*y[n-2]
    //    fb   = c0*y[n] + 0*y[n-1] + (-c0)*y[n-2]
    //    then scaled by 1.45 * 2 * (Feedback - 0.5)
    const float yL = (tapL - rB1 * y1L) - rB2 * y2L;
    const float fbRawL = (rC0 * yL) + (y2L * (-rC0));
    y2L = y1L; y1L = yL;

    const float yR = (tapR - rB1 * y1R) - rB2 * y2R;
    const float fbRawR = (rC0 * yR) + (y2R * (-rC0));
    y2R = y1R; y1R = yR;

    // Feedback gain (original 0x4848a6): 1.45 * (2 * ((Feedback_norm - 0.5) * fb))
    //
    // ── RE-03 FIX: feedback soft limiter ─────────────────
    // The original has NO limiter anywhere in the loop. Its feedback
    // resonator has a unity gain peak (~1.0 @ 1.9 kHz) and the injection
    // gain reaches 1.45 at +/-100% Feedback, so the closed loop gain
    // exceeds 1 above ~|69%| Fdeedback and the original runs away
    // exponentially (seeded by its own in-loop LCG dither; the LFO-swept
    // delay glides the howl through the 1.5-3 kHz band - the "wah-wah"
    // scream). tanh() has unity slope at 0, so small-signal behaviour is
    // unchanged; it only bounds large excursions, converting the runaway
    // into a sustained, finite-amplitude limit cycle.
    const double fbScaled = ((double)feedbackNorm - kFeedbackCenter) * (double)fbRawL;
    fbL = (float)std::tanhf(1.45 * (2.0 * fbScaled));
    const double fbScaledR = ((double)feedbackNorm - kFeedbackCenter) * (double)fbRawR;
    fbR = (float)std::tanhf(1.45 * (2.0 * fbScaledR));
}

