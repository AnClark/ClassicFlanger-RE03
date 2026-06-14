#ifndef ORIGINAL_DSP_HPP_INCLUDED
#define ORIGINAL_DSP_HPP_INCLUDED

/**
 * @file OriginalDSP.hpp
 * @brief Bit-faithful re-implementation of the original Classic Flanger DSP.
 *
 * Every formula, constant and state layout was reverse-engineered from the
 * original Kjaerhus Classic Flanger VST 2.0 binary (32-bit, x87 FPU).
 * Three levels mirror the original:
 *
 *  - recalcCoefficients(): filter coefficients, depend only on sample rate
 *                          (original 0x483bec, dirty-flag based).
 *  - updateBlock():        per-block parameter derivation
 *                          (original FUN_004840f8, once per process block).
 *  - processSample():      per-sample processing with the 2x oversampled
 *                          input filter loop (original 0x484428).
 *
 * Known intentional deviations (approved):
 *  1. The tap interpolation fraction uses a SIGNED truncation of the tap
 *     position. The original zero-extends the stored WORD, producing
 *     ~65536x spikes when the position goes negative.
 *  2. A tanh() soft limiter bounds the feedback signal. The original has no
 *     limiter at all; its loop gain exceeds 1 above ~|69%| Feedback
 *     (unity-peak resonator x 1.45 injection gain) and runs away to float
 *     overflow. tanh has unity slope at 0, so small-signal behaviour is
 *     unchanged - only the runaway region differs.
 * Everything else should be pixel-identical (up to x87-vs-SSE ULP noise).
 */

#include <cstdint>
#include <cstring>
#include "Structures.h"

/** @brief Host tempo/position info needed for the original's Sync mode. */
struct TempoInfo
{
    bool   valid = false;  ///< Tempo usable (original: kVstTempoValid flag).
    double bpm   = 120.0;  ///< Beats per minute.
    double frame = 0.0;    ///< Host transport position in frames (samplePos).
};

/**
 * @class FlangerState
 * @brief Complete DSP state of the original Classic Flanger.
 *
 * Comments reference original struct offsets (this + offset) for traceability.
 */
class FlangerState
{
public:
    /** @brief Size of each delay buffer (original: 0x40000 bytes / 4). */
    static constexpr int kDelayBufferSize = 65536;

    // ── Delay buffers (original: this+0xf4 / this+0x400f4) ────────────────
    float bufL[kDelayBufferSize] {};  ///< Left channel 2x-oversampled delay line.
    float bufR[kDelayBufferSize] {};  ///< Right channel 2x-oversampled delay line.

    // ── LFO / phase (original: 0x80188 phase, 0x8018c prev, 0xe0 inc) ─────
    uint32_t phase     {};   ///< 32-bit phase accumulator (original 0x80188).
    uint32_t phasePrev {};   ///< Previous sync-alignment value (original 0x8018c).
    int32_t  phaseInc  {};   ///< Phase increment per sample (original 0xe0).

    // ── Delay (original: 0xea writeIdx, 0xec baseDelay, 0x8017c len) ─────
    uint16_t writeIdx  {};   ///< Circular write index (original 0xea).
    uint16_t baseDelay {};   ///< Base delay in 2x-entries (original 0xec).
    float    delayLen  {};   ///< Modulated delay length = baseDelay * Depth.

    // ── Input low-pass filter states (x[n-1], x[n-2] per channel) ─────────
    // original: L = 0x80124/0x80144, R = 0x8014c/0x80150
    float x1L {}, x2L {};
    float x1R {}, x2R {};

    // ── Feedback resonator states (original: L = 0x80128/0x8012c,
    //    R = 0x80130/0x80134; feedback outputs 0x80180/0x80184) ───────────
    float y1L {}, y2L {};
    float y1R {}, y2R {};
    float fbL {}, fbR {};

    // ── Coefficients (sample-rate dependent; original 0x483bec) ──────────
    float lpA1 {}, lpA2 {};   ///< All-pole denominator (original 0x80100/0x80104).
    float lpN0 {}, lpN1 {};   ///< Numerator (1/D, 2/D); N2 == N0 (0x800f8/fc/154).
    float rB1 {}, rB2 {};     ///< Feedback resonator denominator (0x80114/0x80118).
    float rC0 {};             ///< Resonator numerator c0 (0x80108); c1=0, c2=-c0.

    // ── Block gains (original 0x8015c wet / 0x80160 dry) ──────────────────
    float wet {}, dry {};

    // ── Per-block derived values consumed by processSample() ──────────────
    float feedbackNorm {};  ///< (Feedback% + 100) / 200  -> normalized [0,1]
    float spreadNorm {};    ///< Spread switch (0 or 1, continuous-capable)

    // ── Delay scale (original 0x800f4 = 0.0178125 * sr / 32768) ───────────
    float delayScale {};

    // ── Noise generator (original: global LCG at 0x486008) ───────────────
    uint32_t rng {};          ///< LCG state; initial value 0 as in the original.

    /** @brief Clears all buffers and state (original reset at 0x483fb8). */
    void reset();

    /**
     * @brief Recomputes filter coefficients from the sample rate.
     *        Original function 0x483bec (coefficients depend only on sr).
     */
    void recalcCoefficients(double sampleRate);

    /**
     * @brief Per-block parameter derivation (original FUN_004840f8).
     *
     * Takes PHYSICAL parameter values (ms / Hz / % / dB / switch) and maps
     * them directly onto the original's formulas - there is no normalized
     * intermediate array. The exponential Delay/Rate mappings are combined
     * into a single pow() (mathematically identical to the original's
     * base^normalized form, differing only by ULP-level rounding).
     *
     * @param params     Physical parameter array (see paramInfo ranges).
     * @param sampleRate Host sample rate in Hz.
     * @param tempo      Host tempo/position (used only when Sync is on).
     */
    void updateBlock(const float params[NUM_PARAMS], double sampleRate, const TempoInfo& tempo);

    /**
     * @brief Processes one stereo sample (original processSample at 0x484428).
     *
     * Operation order matches the original exactly:
     * noise -> 2x write loop -> LFO update -> tap reads -> output -> feedback.
     * Uses the block-level members (wet/dry/delayLen/feedbackNorm/spreadNorm)
     * prepared by updateBlock().
     */
    void processSample(float inL, float inR, float& outL, float& outR);

    // (public for offline validation tests)
    /**
     * @brief Reads one tap with linear interpolation (original 0x484659 block).
     *
     * The integer part truncates toward zero (x87 fistp with RC=11) and is
     * stored in a 16-bit field; index arithmetic wraps at 16 bits like the
     * original's 16-bit register ops. The fraction uses a SIGNED conversion
     * (intentional fix of the original's WORD zero-extension defect).
     */
    inline float readTap(const float* buf, float pos) const
    {
        const int32_t  t     = (int32_t)pos;                 // trunc toward zero
        const uint16_t e     = (uint16_t)t;
        const float    eeF   = (t < 0) ? (float)t : (float)e; // signed fix for t < 0
        const float    frac  = pos - eeF;

        const uint16_t i0 = (uint16_t)((uint16_t)writeIdx - baseDelay + e);
        const uint16_t i1 = (uint16_t)(i0 + 1);

        return buf[i0] * (1.0f - frac) + buf[i1] * frac;
    }
};

#endif // ORIGINAL_DSP_HPP_INCLUDED
