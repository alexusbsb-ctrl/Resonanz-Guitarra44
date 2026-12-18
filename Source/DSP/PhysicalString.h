#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace resonanz::dsp
{

struct StringParams
{
    float pickPosition = 0.22f;    // 0.08 (ponte/brilhante) .. 0.48 (braco/quente)
    float pickupPosition = 0.14f;  // 0.08 (bridge/corpo grande) .. 0.28 (neck/corpo compacto)
    float brightness = 0.65f;      // 0.0 .. 1.0 (dureza da palheta / brilho harmonico)
    float damping = 0.35f;         // 0.0 .. 1.0 (amortecimento das agudas na corda)
    float sustain = 0.72f;         // 0.0 .. 1.0 (tempo de sustentacao)
    float stiffness = 0.18f;       // 0.0 .. 1.0 (rigidez/inarmonicidade de corda de aco)
    float palmMute = 0.0f;         // 0.0 .. 1.0 (abafamento de palma)
};

/**
 * Modelo fisico de corda (Digital Waveguide / Karplus-Strong de alta definicao).
 * - Interpolacao fracionaria Allpass de Thiran (preserva 100% dos harmonicos agudos)
 * - Excitacao hibrida: ruido filtrado + transiente mecanico de palheta
 * - Filtro de amortecimento dependente da frequencia e invariante ao sample rate
 * - Dispersao allpass para inarmonicidade real de cordas de aco/bronze
 * - Modo dual: captacao magnetica (eletrica) ou transdutor de cavalete/corpo (acustica)
 */
class PhysicalString
{
public:
    void prepare (double newSampleRate)
    {
        sampleRate = (newSampleRate > 8000.0 && std::isfinite (newSampleRate)) ? newSampleRate : 44100.0;
        const std::size_t maxDelaySamples = static_cast<std::size_t> (std::ceil (sampleRate / 25.0)) + 16;
        delayLine.assign (maxDelaySamples, 0.0f);
        reset();
    }

    void reset() noexcept
    {
        std::fill (delayLine.begin(), delayLine.end(), 0.0f);
        writeIndex = 0;
        active = false;
        noteHeld = false;
        midiNote = -1;
        ageSamples = 0;
        lpState = 0.0f;
        thiranPrevIn = 0.0f;
        thiranPrevOut = 0.0f;
        apPrevIn = 0.0f;
        apPrevOut = 0.0f;
        dcPrevIn = 0.0f;
        dcPrevOut = 0.0f;
        coilZ1 = 0.0f;
        coilZ2 = 0.0f;
        coilY1 = 0.0f;
        coilY2 = 0.0f;
        energyEstimate = 0.0f;
        releaseGain = 1.0f;
        baseFrequencyHz = 110.0f;
        currentPitchRatio = 1.0f;
    }

    void trigger (int noteNumber, float velocity, const StringParams& params, uint32_t seedOffset) noexcept
    {
        if (delayLine.empty())
            return;

        midiNote = noteNumber;
        noteHeld = true;
        active = true;
        ageSamples = 0;
        releaseGain = 1.0f;
        lpState = 0.0f;
        thiranPrevIn = 0.0f;
        thiranPrevOut = 0.0f;
        apPrevIn = 0.0f;
        apPrevOut = 0.0f;
        dcPrevIn = 0.0f;
        dcPrevOut = 0.0f;
        coilZ1 = 0.0f;
        coilZ2 = 0.0f;
        coilY1 = 0.0f;
        coilY2 = 0.0f;

        baseFrequencyHz = 440.0f * std::pow (2.0f, (static_cast<float> (noteNumber) - 69.0f) / 12.0f);
        baseFrequencyHz = std::clamp (baseFrequencyHz, 35.0f, 2600.0f);

        const float clampedVel = std::clamp (velocity, 0.08f, 1.0f);
        const float periodSamples = static_cast<float> (sampleRate) / (baseFrequencyHz * currentPitchRatio);
        const int fillLen = std::clamp (static_cast<int> (std::ceil (periodSamples)), 8, static_cast<int> (delayLine.size()) - 4);

        uint32_t rng = 2166136261u ^ (static_cast<uint32_t> (noteNumber) * 16777619u) ^ (seedOffset * 747796405u + 2891336453u);
        auto nextNoise = [&rng]() noexcept -> float
        {
            rng ^= rng << 13;
            rng ^= rng >> 17;
            rng ^= rng << 5;
            return (static_cast<float> (rng & 0x00FFFFFFu) / 8388608.0f) - 1.0f;
        };

        // Brilho da palheta escalonado pela dinamica (velocity)
        const float pickBright = std::clamp (0.18f + 0.78f * params.brightness * (0.40f + 0.60f * clampedVel), 0.10f, 0.98f);
        const int pickCombDelay = std::max (1, static_cast<int> (std::round (periodSamples * std::clamp (params.pickPosition, 0.06f, 0.48f))));

        std::fill (delayLine.begin(), delayLine.end(), 0.0f);
        writeIndex = 0;

        float pickLp = 0.0f;
        float dcSum = 0.0f;
        const int clickSamples = std::max (2, std::min (fillLen / 6, static_cast<int> (sampleRate * 0.00045)));

        for (int i = 0; i < fillLen; ++i)
        {
            const float white = nextNoise();
            const float env = std::sin (3.14159265f * static_cast<float> (i) / static_cast<float> (fillLen));
            // Pulso mecanico de contato da palheta nos primeiros sub-milissegundos
            const float pickTransient = (i < clickSamples)
                ? (1.0f - static_cast<float> (i) / static_cast<float> (clickSamples)) * (0.55f * params.brightness * clampedVel)
                : 0.0f;

            const float raw = white * (0.72f + 0.28f * env) + pickTransient;
            pickLp = pickLp + pickBright * (raw - pickLp);
            delayLine[static_cast<std::size_t> (i)] = pickLp;
            dcSum += pickLp;
        }

        const float dcMean = dcSum / static_cast<float> (fillLen);
        for (int i = 0; i < fillLen; ++i)
            delayLine[static_cast<std::size_t> (i)] -= dcMean;

        // Comb filter da posicao de palhetada (define quais harmonicos sao cancelados)
        const float ampScale = 0.58f * std::pow (clampedVel, 0.82f);
        for (int i = fillLen - 1; i >= 0; --i)
        {
            const float delayed = (i >= pickCombDelay) ? delayLine[static_cast<std::size_t> (i - pickCombDelay)] : 0.0f;
            delayLine[static_cast<std::size_t> (i)] = (delayLine[static_cast<std::size_t> (i)] - 0.85f * delayed) * ampScale;
        }

        writeIndex = static_cast<std::size_t> (fillLen) % delayLine.size();
        energyEstimate = ampScale;

        updateCoilFilter (params);
    }

    void release() noexcept
    {
        noteHeld = false;
    }

    void setPitchBendRatio (float ratio) noexcept
    {
        currentPitchRatio = std::clamp (ratio, 0.5f, 2.0f);
    }

    float processSample (const StringParams& params, bool acousticMode = false) noexcept
    {
        if (! active || delayLine.empty())
            return 0.0f;

        ++ageSamples;

        const float freq = std::clamp (baseFrequencyHz * currentPitchRatio, 35.0f, 3200.0f);
        const float totalDelay = std::clamp (static_cast<float> (sampleRate) / freq, 4.0f, static_cast<float> (delayLine.size()) - 4.0f);

        // Compensa atraso de fase do filtro LP + dispersao allpass para afinacao exata
        const float stiffnessComp = std::clamp (params.stiffness * 0.35f, 0.0f, 0.38f);
        const float effectiveDelay = std::max (2.5f, totalDelay - 0.5f - stiffnessComp);
        const float delayed = readDelayThiran (effectiveDelay);

        // Captacao: no modo acustico simula o movimento do cavalete (saddle) com comb filter mais suave;
        // no modo eletrico simula o captador magnetico com cancelamento de fase pronunciado.
        const float tapRatio = std::clamp (params.pickupPosition, 0.06f, 0.35f);
        const float pickupTapDelay = std::clamp (effectiveDelay * tapRatio, 1.5f, effectiveDelay - 1.0f);
        const float tapSample = readDelayLinear (pickupTapDelay);
        const float transduced = acousticMode
            ? (delayed - 0.38f * tapSample)
            : (delayed - 0.74f * tapSample);

        // Decaimento dependente da frequencia (graves sustentam mais que agudos)
        const float baseDecaySec = 0.70f + 5.2f * std::clamp (params.sustain, 0.0f, 1.0f);
        const float palmFactor = 1.0f - 0.87f * std::clamp (params.palmMute, 0.0f, 1.0f);
        const float noteDecaySec = std::max (0.045f, baseDecaySec * palmFactor * std::pow (110.0f / freq, 0.38f));

        float loopGain = std::pow (10.0f, -3.0f / std::max (1.0f, freq * noteDecaySec));
        if (! noteHeld)
        {
            releaseGain *= static_cast<float> (std::exp (-1.0 / (0.080 * sampleRate)));
            loopGain *= (0.935f + 0.060f * releaseGain);
        }
        loopGain = std::clamp (loopGain, 0.70f, 0.9993f);

        // Filtro LP de 1 polo no loop (amortecimento natural das altas frequencias)
        const float dampAmt = std::clamp (params.damping + 0.46f * params.palmMute, 0.015f, 0.92f);
        const float lpAlpha = std::clamp (0.93f - 0.76f * dampAmt, 0.08f, 0.96f);
        lpState = lpState + lpAlpha * (delayed - lpState);
        if (std::abs (lpState) < 1.0e-15f || ! std::isfinite (lpState))
            lpState = 0.0f;

        // Filtro allpass de 1a ordem para rigidez metalica (inarmonicidade das cordas de aco/bronze)
        const float stiffnessCoeff = std::clamp (params.stiffness * 0.44f, 0.0f, 0.46f);
        const float apOut = stiffnessCoeff * (lpState - apPrevOut) + apPrevIn;
        apPrevIn = lpState;
        apPrevOut = (std::abs (apOut) < 1.0e-15f || ! std::isfinite (apOut)) ? 0.0f : apOut;

        // DC blocker interno no waveguide
        const float dcOut = apPrevOut - dcPrevIn + 0.9965f * dcPrevOut;
        dcPrevIn = apPrevOut;
        dcPrevOut = (std::abs (dcOut) < 1.0e-15f || ! std::isfinite (dcOut)) ? 0.0f : dcOut;

        const float feedbackSample = std::clamp (dcPrevOut * loopGain, -4.0f, 4.0f);
        delayLine[writeIndex] = feedbackSample;
        writeIndex = (writeIndex + 1) % delayLine.size();

        // No modo acustico, preserva todo o espectro harmonico da corda para o ressonador de corpo;
        // no modo eletrico, aplica a ressonancia de bobina do captador magnetico.
        const float out = acousticMode ? transduced : processCoilFilter (transduced);

        energyEstimate = 0.997f * energyEstimate + 0.003f * std::abs (out);
        if (ageSamples > static_cast<uint64_t> (sampleRate * 0.05) && energyEstimate < 1.0e-5f)
        {
            active = false;
            return 0.0f;
        }

        return out;
    }

    bool isActive() const noexcept { return active; }
    bool isHeld() const noexcept { return noteHeld; }
    int getMidiNote() const noexcept { return midiNote; }
    uint64_t getAgeSamples() const noexcept { return ageSamples; }


private:
    float readDelayLinear (float delaySamples) const noexcept
    {
        if (delayLine.empty())
            return 0.0f;

        const float delay = std::clamp (delaySamples, 0.0f,
                                        static_cast<float> (delayLine.size() - 2));
        const auto whole = static_cast<std::size_t> (delay);
        const float fraction = delay - static_cast<float> (whole);
        const auto i0 = (writeIndex + delayLine.size() - whole) % delayLine.size();
        const auto i1 = (i0 + delayLine.size() - 1) % delayLine.size();
        return delayLine[i0] * (1.0f - fraction) + delayLine[i1] * fraction;
    }

    float readDelayThiran (float delaySamples) noexcept
    {
        if (delayLine.empty())
            return 0.0f;

        const float delay = std::clamp (delaySamples, 1.0f,
                                        static_cast<float> (delayLine.size() - 2));
        const auto whole = static_cast<std::size_t> (delay);
        const float fraction = delay - static_cast<float> (whole);
        const auto index = (writeIndex + delayLine.size() - whole) % delayLine.size();
        const float input = delayLine[index];
        const float coefficient = (1.0f - fraction) / (1.0f + fraction);
        const float output = coefficient * (input - thiranPrevOut) + thiranPrevIn;
        thiranPrevIn = input;
        thiranPrevOut = std::isfinite (output) ? output : 0.0f;
        return thiranPrevOut;
    }

    void updateCoilFilter (const StringParams& params) noexcept
    {
        // Modelo simples de ressonancia de captador magnetico, ajustado por posicao/brilho.
        const float resonance = 2600.0f + 5200.0f * std::clamp (params.brightness, 0.0f, 1.0f)
                              - 1800.0f * std::clamp (params.pickupPosition, 0.06f, 0.35f);
        const float q = 0.65f + 1.1f * std::clamp (params.brightness, 0.0f, 1.0f);
        const float omega = 6.28318530718f * std::clamp (resonance, 500.0f,
                                  static_cast<float> (sampleRate * 0.42)) /
                                  static_cast<float> (sampleRate);
        const float alpha = std::sin (omega) / (2.0f * q);
        const float a0 = 1.0f + alpha;
        coilB0 = 1.0f / a0;
        coilB1 = (-2.0f * std::cos (omega)) / a0;
        coilB2 = 1.0f / a0;
        coilA1 = (-2.0f * std::cos (omega)) / a0;
        coilA2 = (1.0f - alpha) / a0;
    }

    float processCoilFilter (float input) noexcept
    {
        const float output = coilB0 * input + coilB1 * coilZ1 + coilB2 * coilZ2
                           - coilA1 * coilY1 - coilA2 * coilY2;
        coilZ2 = coilZ1;
        coilZ1 = input;
        coilY2 = coilY1;
        coilY1 = std::isfinite (output) ? output : 0.0f;
        return coilY1;
    }

    double sampleRate = 44100.0;
    std::vector<float> delayLine;
    std::size_t writeIndex = 0;
    bool active = false;
    bool noteHeld = false;
    int midiNote = -1;
    uint64_t ageSamples = 0;
    float lpState = 0.0f;
    float thiranPrevIn = 0.0f, thiranPrevOut = 0.0f;
    float apPrevIn = 0.0f, apPrevOut = 0.0f;
    float dcPrevIn = 0.0f, dcPrevOut = 0.0f;
    float coilZ1 = 0.0f, coilZ2 = 0.0f;
    float coilY1 = 0.0f, coilY2 = 0.0f;
    float coilB0 = 1.0f, coilB1 = 0.0f, coilB2 = 0.0f;
    float coilA1 = 0.0f, coilA2 = 0.0f;
    float energyEstimate = 0.0f;
    float releaseGain = 1.0f;
    float baseFrequencyHz = 110.0f;
    float currentPitchRatio = 1.0f;
};

} // namespace resonanz::dsp
