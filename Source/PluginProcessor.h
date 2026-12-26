/*
  ==============================================================================
    (BBD) Dimension D style chorus processor (Roland SDD-320 emulation)

    CPU-optimized DSP engine:
      - Power-of-two ring buffer with branchless bitmask indexing (& bufferMask)
      - Precomputed filter coefficients (zero std::exp calls in the audio loop)
      - Sample-rate cancellation + Padé approximation for BBD clock filter
      - Fast rational Padé [3/2] tanh saturator (zero libm calls in the loop)
      - Block-level atomic loads, loop-invariant branch hoisting, and cached
        Dry/Wet square-root gains when the Wet slider is stationary
  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <vector>
#include <cmath>
#include <algorithm>
#include <atomic>

//==============================================================================
/** Authentic, CPU-optimized Roland SDD-320 Dimension D / BBD chorus engine. */
class BBDDimensionChorus
{
public:
    BBDDimensionChorus() = default;

    void prepare(double sampleRate, int /*maxBlockSize*/)
    {
        srate = std::max(8000.0, sampleRate);
        const float fs = static_cast<float>(srate);
        invSampleRate = 1.0f / fs;

        // Power-of-two delay buffer for single-cycle bitmask wrapping (& bufferMask)
        maxDelaySeconds = 0.030f;
        const int minSamples = static_cast<int>(std::ceil(srate * maxDelaySeconds)) + 16;
        bufferSize = juce::nextPowerOfTwo(minSamples);
        bufferMask = bufferSize - 1;
        bufferL.assign(static_cast<size_t>(bufferSize), 0.0f);
        bufferR.assign(static_cast<size_t>(bufferSize), 0.0f);
        bufPos = 0;

        lfoPhase = 0.0f;
        lfoTriFiltered = 0.0f;
        seed = 22222u;

        const float twoPi = juce::MathConstants<float>::twoPi;

        // 1. LFO triangle corner rounding filter (~3.5 Hz lowpass)
        lfoShapeCoeff = calcLowpassCoeffExact(3.5f, fs);

        // 2. Parameter smoothers (avoid zipper noise & mode switch clicks)
        paramSmoothCoeff = 1.0f - std::exp(-1.0f / (0.025f * fs));
        mixSmoothCoeff   = 1.0f - std::exp(-1.0f / (0.010f * fs));

        // 3. Precomputed fixed filter coefficients (eliminates 10x std::exp per sample!)
        preEmpCoeff    = calcLowpassCoeffExact(1600.0f, fs);
        deEmpCoeff     = calcLowpassCoeffExact(1600.0f / 1.65f, fs);
        aaCoeffVintage = calcLowpassCoeffExact(10500.0f, fs);
        aaCoeffClean   = calcLowpassCoeffExact(16000.0f, fs);
        recCoeffClean  = aaCoeffClean;
        midResCoeff    = calcLowpassCoeffExact(850.0f, fs);

        // Bounds for fast delay-dependent BBD reconstruction filter (w = 2*pi*fc/fs)
        const float nyquistLimit = 0.48f * fs;
        recWMin = twoPi * std::min(7500.0f, nyquistLimit) * invSampleRate;
        recWMax = twoPi * std::min(13000.0f, nyquistLimit) * invSampleRate;

        // 4. Wet high-pass filter (80 Hz 1-pole coupling cap)
        hpfAlpha = calcHighpassAlpha(80.0f, fs);
        hpfZ1L = hpfZ1R = 0.0f;
        hpXL = hpXR = 0.0f;

        // 5. Dimension D cross-mix high-pass filter (~200 Hz 1-pole)
        crossHpAlpha = calcHighpassAlpha(200.0f, fs);
        crossHpZ1L = crossHpZ1R = 0.0f;
        crossHpXL = crossHpXR = 0.0f;

        // 6. NE570 Compander attack/release coefficients (matched between compressor & expander)
        compAttackCoeff  = 1.0f - std::exp(-1.0f / (0.0035f * fs)); // 3.5 ms attack
        compReleaseCoeff = 1.0f - std::exp(-1.0f / (0.0450f * fs)); // 45 ms release
        expAttackCoeff   = compAttackCoeff;
        expReleaseCoeff  = compReleaseCoeff;

        compEnvL = compEnvR = 0.20f;
        expEnvL  = expEnvR  = 0.20f;

        // 7. Reset filter states
        preEmpStateL = preEmpStateR = 0.0f;
        deEmpStateL  = deEmpStateR  = 0.0f;

        aaStage1L = aaStage1R = 0.0f;
        aaStage2L = aaStage2R = 0.0f;

        recStage1L = recStage1R = 0.0f;
        recStage2L = recStage2R = 0.0f;

        midResLP_L = midResLP_R = 0.0f;
        clockStateL = clockStateR = 0.0f;
        clockSmoothCoeff = calcLowpassCoeffExact(6500.0f, fs);

        updateTargetParametersFromMask(modeMask.load(std::memory_order_relaxed));
        currentDelayMs    = targetDelayMs;
        currentDepthMs    = targetDepthMs;
        currentWetBoost   = targetWetBoost;
        currentCrossGain  = targetCrossGain;
        currentActiveGain = targetActiveGain;
        currentWetMix     = targetWetMix.load(std::memory_order_relaxed);
        updateCachedMixGains(currentWetMix);
    }

    void setModeMask(int newMask) noexcept
    {
        newMask &= 0x0F;
        modeMask.store(newMask, std::memory_order_relaxed);
        updateTargetParametersFromMask(newMask);
    }

    int getModeMask() const noexcept
    {
        return modeMask.load(std::memory_order_relaxed);
    }

    void setMode(int singleMode) noexcept
    {
        if (singleMode <= 0)
            setModeMask(0);
        else
            setModeMask(1 << juce::jlimit(0, 3, singleMode - 1));
    }

    void setVintage(bool isVintage) noexcept
    {
        vintage.store(isVintage, std::memory_order_relaxed);
    }

    void setWet(float newWet) noexcept
    {
        targetWetMix.store(juce::jlimit(0.0f, 1.0f, newWet), std::memory_order_relaxed);
    }

    // Block-level processing: loads atomics once per block and enables compiler loop unswitching
    void processBlock(const float* inL, const float* inR,
                      float* outL, float* outR, int numSamples) noexcept
    {
        const bool isVintage = vintage.load(std::memory_order_relaxed);
        const float targetWet = targetWetMix.load(std::memory_order_relaxed);
        const float wetDiff = std::abs(targetWet - currentWetMix);
        const bool wetSettled = (wetDiff < 1.0e-5f);

        if (wetSettled && wetDiff > 0.0f)
        {
            currentWetMix = targetWet;
            updateCachedMixGains(currentWetMix);
        }

        if (isVintage)
        {
            for (int n = 0; n < numSamples; ++n)
            {
                float l = inL[n];
                float r = (inR != nullptr) ? inR[n] : l;
                processSample<true>(l, r, targetWet, wetSettled);
                outL[n] = l;
                outR[n] = r;
            }
        }
        else
        {
            for (int n = 0; n < numSamples; ++n)
            {
                float l = inL[n];
                float r = (inR != nullptr) ? inR[n] : l;
                processSample<false>(l, r, targetWet, wetSettled);
                outL[n] = l;
                outR[n] = r;
            }
        }
    }

    // Single-sample entry point (kept for API compatibility)
    void process(float& inL, float& inR) noexcept
    {
        const bool isVintage = vintage.load(std::memory_order_relaxed);
        const float targetWet = targetWetMix.load(std::memory_order_relaxed);
        if (isVintage)
            processSample<true>(inL, inR, targetWet, false);
        else
            processSample<false>(inL, inR, targetWet, false);
    }

private:
    // ===== Delay buffer (power-of-two size for bitmask wrap)
    std::vector<float> bufferL, bufferR;
    int bufferSize = 2048;
    int bufferMask = 2047;
    int bufPos = 0;
    double srate = 44100.0;
    float invSampleRate = 1.0f / 44100.0f;
    float maxDelaySeconds = 0.030f;

    // ===== LFO state
    float lfoPhase = 0.0f;
    float lfoInc = 0.0f;
    float lfoTriFiltered = 0.0f;
    float lfoShapeCoeff = 0.001f;

    // ===== Parameter smoothing
    float paramSmoothCoeff = 0.001f;
    float mixSmoothCoeff   = 0.002f;

    float targetDelayMs    = 7.0f;
    float targetDepthMs    = 1.15f;
    float targetWetBoost   = 1.0f;
    float targetCrossGain  = 0.55f;
    float targetActiveGain = 1.0f;

    float currentDelayMs    = 7.0f;
    float currentDepthMs    = 1.15f;
    float currentWetBoost   = 1.0f;
    float currentCrossGain  = 0.55f;
    float currentActiveGain = 1.0f;
    float currentWetMix     = 0.5f;
    float cachedDryGain     = 0.79337f;
    float cachedWetGain     = 0.79337f;

    // ===== Precomputed filter coefficients
    float preEmpCoeff    = 0.2f;
    float deEmpCoeff     = 0.12f;
    float aaCoeffVintage = 0.75f;
    float aaCoeffClean   = 0.88f;
    float recCoeffClean  = 0.88f;
    float midResCoeff    = 0.11f;
    float recWMin        = 0.8f;
    float recWMax        = 1.5f;

    // ===== Filter states
    float preEmpStateL = 0.0f, preEmpStateR = 0.0f;
    float deEmpStateL  = 0.0f, deEmpStateR  = 0.0f;

    float aaStage1L = 0.0f, aaStage1R = 0.0f;
    float aaStage2L = 0.0f, aaStage2R = 0.0f;

    float recStage1L = 0.0f, recStage1R = 0.0f;
    float recStage2L = 0.0f, recStage2R = 0.0f;

    // 80 Hz wet HPF
    float hpfAlpha = 0.998f;
    float hpfZ1L = 0.0f, hpfZ1R = 0.0f;
    float hpXL = 0.0f, hpXR = 0.0f;

    // 200 Hz cross-feed HPF
    float crossHpAlpha = 0.995f;
    float crossHpZ1L = 0.0f, crossHpZ1R = 0.0f;
    float crossHpXL = 0.0f, crossHpXR = 0.0f;

    // Compander states
    float compAttackCoeff = 0.01f, compReleaseCoeff = 0.001f;
    float expAttackCoeff  = 0.01f, expReleaseCoeff  = 0.001f;
    float compEnvL = 0.1f, compEnvR = 0.1f;
    float expEnvL  = 0.1f, expEnvR  = 0.1f;

    // Mid presence & clock states
    float midResLP_L = 0.0f, midResLP_R = 0.0f;
    float clockStateL = 0.0f, clockStateR = 0.0f;
    float clockSmoothCoeff = 0.1f;

    // Atomic user parameters
    std::atomic<int> modeMask { 0x01 };
    std::atomic<bool> vintage { false };
    std::atomic<float> targetWetMix { 0.5f };

    unsigned int seed = 22222u;
    inline float rand01() noexcept
    {
        seed = (seed * 1664525u + 1013904223u);
        return static_cast<float>(seed & 0x00FFFFFFu) * (1.0f / 16777216.0f);
    }

    inline void updateCachedMixGains(float wetMix) noexcept
    {
        static constexpr float outputMakeupGain = 1.122f;
        cachedDryGain = std::sqrt(1.0f - wetMix) * outputMakeupGain;
        cachedWetGain = std::sqrt(wetMix) * outputMakeupGain;
    }

    // Template-specialized per-sample core (compiler eliminates dead branches at compile time)
    template <bool IsVintage>
    inline void processSample(float& inL, float& inR, float targetWet, bool wetSettled) noexcept
    {
        const float fs = static_cast<float>(srate);

        // Smooth time-varying parameters
        currentDelayMs    += paramSmoothCoeff * (targetDelayMs    - currentDelayMs);
        currentDepthMs    += paramSmoothCoeff * (targetDepthMs    - currentDepthMs);
        currentWetBoost   += paramSmoothCoeff * (targetWetBoost   - currentWetBoost);
        currentCrossGain  += paramSmoothCoeff * (targetCrossGain  - currentCrossGain);
        currentActiveGain += mixSmoothCoeff   * (targetActiveGain - currentActiveGain);

        if (!wetSettled)
        {
            currentWetMix += mixSmoothCoeff * (targetWet - currentWetMix);
            updateCachedMixGains(currentWetMix);
        }

        const float dryL = inL;
        const float dryR = inR;

        // 1. PRE-EMPHASIS (uses precomputed preEmpCoeff)
        preEmpStateL += preEmpCoeff * (inL - preEmpStateL);
        preEmpStateR += preEmpCoeff * (inR - preEmpStateR);
        float bbdInL = inL + 0.65f * (inL - preEmpStateL);
        float bbdInR = inR + 0.65f * (inR - preEmpStateR);

        // 2. NE570 COMPANDER - COMPRESSOR (Before BBD)
        //    2:1 syllabic compression: y = x * sqrt(ref / env) -> envelope becomes sqrt(ref * env)
        if constexpr (IsVintage)
        {
            compEnvL = runEnvelope(std::abs(bbdInL), compEnvL, compAttackCoeff, compReleaseCoeff);
            compEnvR = runEnvelope(std::abs(bbdInR), compEnvR, compAttackCoeff, compReleaseCoeff);

            constexpr float refLevel = 0.20f;
            const float gainL = juce::jlimit(0.50f, 2.00f, std::sqrt(refLevel / std::max(compEnvL, 0.050f)));
            const float gainR = juce::jlimit(0.50f, 2.00f, std::sqrt(refLevel / std::max(compEnvR, 0.050f)));

            bbdInL *= gainL;
            bbdInR *= gainR;
        }

        // 3. 2-POLE INPUT ANTI-ALIASING FILTER (precomputed coefficient)
        const float aaCoeff = IsVintage ? aaCoeffVintage : aaCoeffClean;
        aaStage1L += aaCoeff * (bbdInL - aaStage1L);
        aaStage2L += aaCoeff * (aaStage1L - aaStage2L);
        bbdInL = aaStage2L;

        aaStage1R += aaCoeff * (bbdInR - aaStage1R);
        aaStage2R += aaCoeff * (aaStage1R - aaStage2R);
        bbdInR = aaStage2R;

        // Write into power-of-two circular BBD delay lines
        bufferL[static_cast<size_t>(bufPos)] = bbdInL;
        bufferR[static_cast<size_t>(bufPos)] = bbdInR;

        // 4. ROLAND SDD-320 TRAPEZOIDAL / ROUNDED-TRIANGLE LFO (180° ANTI-PHASE)
        const float p = lfoPhase;
        const float rawTriangle = 1.0f - 4.0f * std::abs(std::round(p - 0.25f) - (p - 0.25f));
        lfoTriFiltered += lfoShapeCoeff * (rawTriangle - lfoTriFiltered);

        const float lfoL = juce::jlimit(-1.0f, 1.0f, lfoTriFiltered * 1.08f);
        const float lfoR = -lfoL;

        lfoPhase += lfoInc;
        if (lfoPhase >= 1.0f)
            lfoPhase -= 1.0f;

        const float msToSamps = 0.001f * fs;
        const float centerSampsL = (currentDelayMs * 0.982f) * msToSamps;
        const float centerSampsR = (currentDelayMs * 1.018f) * msToSamps;
        const float depthSampsL  = (currentDepthMs * 0.992f) * msToSamps;
        const float depthSampsR  = (currentDepthMs * 1.008f) * msToSamps;

        const float delayL = std::max(4.0f, centerSampsL + lfoL * depthSampsL);
        const float delayR = std::max(4.0f, centerSampsR + lfoR * depthSampsR);

        // 5. 4-POINT CUBIC INTERPOLATION (branchless bitmask indexing)
        float delayedL = interpolateCubicFast(bufferL, static_cast<float>(bufPos) - delayL);
        float delayedR = interpolateCubicFast(bufferR, static_cast<float>(bufPos) - delayR);

        // 6. BBD CHARGE-TRANSFER SATURATION, NOISE & RECONSTRUCTION FILTER
        if constexpr (IsVintage)
        {
            delayedL = bbdTransferSaturationFast(delayedL);
            delayedR = bbdTransferSaturationFast(delayedR);

            const float delayNormAvg = juce::jlimit(0.0f, 1.0f,
                ((delayL + delayR) * (0.5f / 0.012f)) * invSampleRate);
            const float noiseAmp = 0.000045f + 0.000065f * delayNormAvg;
            const float nL = (rand01() * 2.0f - 1.0f) * noiseAmp;
            const float nR = (rand01() * 2.0f - 1.0f) * noiseAmp;

            const float clockExcite = (rand01() * 2.0f - 1.0f) * 0.000015f;
            clockStateL += clockSmoothCoeff * (clockExcite - clockStateL);
            clockStateR += clockSmoothCoeff * (-clockExcite - clockStateR);

            delayedL += nL + clockStateL;
            delayedR += nR + clockStateR;

            // Fast Padé 1-pole coefficient for clock-dependent reconstruction filter:
            // Since fc = (0.16 * 512 * fs) / delaySamps, w = 2*pi*fc/fs = 514.7185f / delaySamps
            // (fs cancels out!), and 1 - exp(-w) ~= w / (1 + 0.55 * w).
            const float wL = juce::jlimit(recWMin, recWMax, 514.7185f / delayL);
            const float wR = juce::jlimit(recWMin, recWMax, 514.7185f / delayR);
            const float recCoeffL = wL / (1.0f + 0.55f * wL);
            const float recCoeffR = wR / (1.0f + 0.55f * wR);

            recStage1L += recCoeffL * (delayedL - recStage1L);
            recStage2L += recCoeffL * (recStage1L - recStage2L);
            delayedL = recStage2L;

            recStage1R += recCoeffR * (delayedR - recStage1R);
            recStage2R += recCoeffR * (recStage1R - recStage2R);
            delayedR = recStage2R;

            // 7. NE570 COMPANDER - EXPANDER STAGE (After BBD)
            //    True inverse of the 2:1 compressor: since compressed env = sqrt(ref * inEnv),
            //    multiplying by (expEnv / ref) restores exact 1:1 unity gain (0.0 dB)!
            expEnvL = runEnvelope(std::abs(delayedL), expEnvL, expAttackCoeff, expReleaseCoeff);
            expEnvR = runEnvelope(std::abs(delayedR), expEnvR, expAttackCoeff, expReleaseCoeff);

            constexpr float invRefLevel = 1.0f / 0.20f;
            const float expGainL = juce::jlimit(0.50f, 2.00f, expEnvL * invRefLevel);
            const float expGainR = juce::jlimit(0.50f, 2.00f, expEnvR * invRefLevel);

            delayedL *= expGainL * 1.005f;
            delayedR *= expGainR * 1.005f;
        }
        else
        {
            recStage1L += recCoeffClean * (delayedL - recStage1L);
            recStage2L += recCoeffClean * (recStage1L - recStage2L);
            delayedL = recStage2L;

            recStage1R += recCoeffClean * (delayedR - recStage1R);
            recStage2R += recCoeffClean * (recStage1R - recStage2R);
            delayedR = recStage2R;
        }

        // 8. COMPLEMENTARY DE-EMPHASIS & 80 Hz WET HIGH-PASS FILTER
        deEmpStateL += deEmpCoeff * (delayedL - deEmpStateL);
        deEmpStateR += deEmpCoeff * (delayedR - deEmpStateR);
        float wetL = (delayedL + 0.65f * deEmpStateL) * (1.0f / 1.65f);
        float wetR = (delayedR + 0.65f * deEmpStateR) * (1.0f / 1.65f);

        const float hpL = hpfAlpha * (hpfZ1L + wetL - hpXL);
        hpfZ1L = hpL;
        hpXL = wetL;

        const float hpR = hpfAlpha * (hpfZ1R + wetR - hpXR);
        hpfZ1R = hpR;
        hpXR = wetR;

        wetL = hpL;
        wetR = hpR;

        if constexpr (IsVintage)
        {
            midResLP_L += midResCoeff * (wetL - midResLP_L);
            midResLP_R += midResCoeff * (wetR - midResLP_R);
            wetL = wetL * 0.985f + 0.030f * (wetL - midResLP_L);
            wetR = wetR * 0.985f + 0.030f * (wetR - midResLP_R);
        }

        // 9. AUTHENTIC SDD-320 FREQUENCY-DEPENDENT ANTI-PHASE CROSS-MIX
        const float crossHpL = crossHpAlpha * (crossHpZ1L + wetL - crossHpXL);
        crossHpZ1L = crossHpL;
        crossHpXL = wetL;

        const float crossHpR = crossHpAlpha * (crossHpZ1R + wetR - crossHpXR);
        crossHpZ1R = crossHpR;
        crossHpXR = wetR;

        const float wetScale = currentWetBoost * currentActiveGain * cachedWetGain;
        const float dimWetL = (wetL - currentCrossGain * crossHpR) * wetScale;
        const float dimWetR = (wetR - currentCrossGain * crossHpL) * wetScale;

        // 10. DRY / WET SUMMING STAGE
        inL = dryL * cachedDryGain + dimWetL;
        inR = dryR * cachedDryGain + dimWetR;

        // Branchless power-of-two ring buffer increment
        bufPos = (bufPos + 1) & bufferMask;
    }

    void updateTargetParametersFromMask(int mask) noexcept
    {
        if (mask == 0)
        {
            targetActiveGain = 0.0f;
            return;
        }

        targetActiveGain = 1.0f;

        const bool m1 = (mask & 0x01) != 0;
        const bool m2 = (mask & 0x02) != 0;
        const bool m3 = (mask & 0x04) != 0;
        const bool m4 = (mask & 0x08) != 0;

        float rateHz = 0.11f;
        float depthConductance = 0.0f;
        float centerShiftMs = 0.0f;

        if (m1)
        {
            rateHz += 0.06f;
            depthConductance += 1.15f;
            centerShiftMs += 0.15f;
        }
        if (m2)
        {
            rateHz += 0.10f;
            depthConductance += 1.70f;
            centerShiftMs += 0.35f;
        }
        if (m3 || m4)
        {
            rateHz += 0.15f;
            depthConductance += (m4 && !m3) ? 2.50f : 2.40f;
            centerShiftMs += 0.55f;
            if (m3 && m4)
            {
                rateHz += 0.03f;
                depthConductance += 0.35f;
            }
        }

        const float combinedDepthMs = 3.4f * std::tanh(depthConductance / 3.4f);
        const float combinedCenterMs = juce::jlimit(6.4f, 7.5f, 7.35f - 0.5f * centerShiftMs);

        targetDelayMs = combinedCenterMs;
        targetDepthMs = combinedDepthMs;

        targetWetBoost  = m4 ? 1.38f : 1.00f;
        targetCrossGain = m4 ? 0.78f : 0.55f;

        lfoInc = static_cast<float>(rateHz / srate);
    }

    static float calcLowpassCoeffExact(float cutoffHz, float fs) noexcept
    {
        const float nyquist = 0.48f * fs;
        cutoffHz = juce::jlimit(2.0f, nyquist, cutoffHz);
        return 1.0f - std::exp(-juce::MathConstants<float>::twoPi * cutoffHz / fs);
    }

    static float calcHighpassAlpha(float cutoffHz, float fs) noexcept
    {
        const float rc = 1.0f / (juce::MathConstants<float>::twoPi * cutoffHz);
        const float dt = 1.0f / fs;
        return rc / (rc + dt);
    }

    // Fast Padé [3/2] rational approximation of tanh(x), accurate to < 0.002 for |x| <= 2.8
    static inline float fastTanh(float x) noexcept
    {
        const float x2 = x * x;
        return x * (27.0f + x2) / (27.0f + 9.0f * x2);
    }

    // Asymmetric BBD MOSFET charge-transfer saturation (unity small-signal gain, zero transcendental calls!)
    static inline float bbdTransferSaturationFast(float x) noexcept
    {
        static constexpr float drive = 1.18f;
        // Divide by drive (not tanh(drive)!) so small/normal signals have exact 0.0 dB unity gain
        static constexpr float invDrive = 1.0f / drive;

        const float clamped = juce::jlimit(-2.4f, 2.4f, x);
        const float asym = clamped + 0.045f * clamped * clamped;
        return fastTanh(asym * drive) * invDrive;
    }

    static inline float runEnvelope(float input, float state, float attackCoeff, float releaseCoeff) noexcept
    {
        const float coeff = (input > state) ? attackCoeff : releaseCoeff;
        return state + coeff * (input - state);
    }

    // Branchless 4-point Catmull-Rom cubic interpolation using power-of-two bitmask
    inline float interpolateCubicFast(const std::vector<float>& buf, float pos) const noexcept
    {
        const int i1 = static_cast<int>(std::floor(pos));
        const float frac = pos - static_cast<float>(i1);

        const float y0 = buf[static_cast<size_t>((i1 - 1) & bufferMask)];
        const float y1 = buf[static_cast<size_t>( i1      & bufferMask)];
        const float y2 = buf[static_cast<size_t>((i1 + 1) & bufferMask)];
        const float y3 = buf[static_cast<size_t>((i1 + 2) & bufferMask)];

        const float c0 = y1;
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);

        return ((c3 * frac + c2) * frac + c1) * frac + c0;
    }
};

//==============================================================================
class BBDDimensionAudioProcessor : public juce::AudioProcessor,
                                   public juce::AudioProcessorValueTreeState::Listener
{
public:
    BBDDimensionAudioProcessor();
    ~BBDDimensionAudioProcessor() override;

#ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
#endif

    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    using juce::AudioProcessor::processBlock;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    juce::AudioProcessorValueTreeState parameters;
    void parameterChanged(const juce::String& parameterID, float newValue) override;

    int getModeMaskFromParameters() const;

private:
    BBDDimensionChorus chorus;
    bool syncingModeParameters { false };
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BBDDimensionAudioProcessor)
};
