#pragma once

#include <algorithm>
#include <cmath>

namespace resonanz::dsp
{

/**
 * Estagio de timbre e ressonancia do Resonanz Guitar:
 * - Modo Acustico (drive <= 0.005): Modelagem modal de caixa de madeira (ressonancia de
 *   Helmholtz da boca + modo principal do tampo + brilho de cavalete/bracing) sem corte
 *   de gabinete eletrico.
 * - Modo Eletrico (drive > 0.005): Preamp assimetrico valvulado + Tone passivo + Gabinete 1x12.
 */
class ElectricGuitarAmp
{
public:
    void prepare (double newSampleRate) noexcept
    {
        sampleRate = (newSampleRate > 8000.0 && std::isfinite (newSampleRate)) ? newSampleRate : 44100.0;
        reset();
        updateFilters (0.65f, 0.14f, 0.65f);
    }

    void reset() noexcept
    {
        toneZ1 = toneZ2 = 0.0f;
        cabZ1 = cabZ2 = 0.0f;
        bodyZ1 = bodyZ2 = 0.0f;
        helmZ1 = helmZ2 = 0.0f;
        topZ1 = topZ2 = 0.0f;
        bridgeZ1 = bridgeZ2 = 0.0f;
        airZ1 = airZ2 = 0.0f;
    }

    void updateFilters (float toneNormalized, float bodyParam = 0.18f, float brightnessParam = 0.65f) noexcept
    {
        constexpr float twoPi = 6.28318530717958647692f;
        const float sr = static_cast<float> (sampleRate);
        const float clampedTone = std::clamp (toneNormalized, 0.0f, 1.0f);
        const float clampedBright = std::clamp (brightnessParam, 0.0f, 1.0f);

        // --- FILTROS DO MODO ELETRICO ---
        const float toneHz = std::clamp (1200.0f * std::pow (6.0f, clampedTone), 900.0f, sr * 0.40f);
        computeLowpass (toneHz, 0.78f, toneB0, toneB1, toneB2, toneA1, toneA2);

        const float cabHz = std::clamp (5400.0f, 1500.0f, sr * 0.40f);
        computeLowpass (cabHz, 0.85f, cabB0, cabB1, cabB2, cabA1, cabA2);

        computePeaking (145.0f, 1.1f, 2.5f, bodyB0, bodyB1, bodyB2, bodyA1, bodyA2);

        // --- FILTROS DO MODO ACUSTICO (Ressonancia Modal de Madeira) ---
        // bodyParam (pickupPos: 0.15 .. 0.25) diferencia corpos grandes (Dreadnought) de menores (000 / GS Mini)
        const float sizeNorm = std::clamp ((bodyParam - 0.15f) / 0.10f, 0.0f, 1.0f);

        // 1. Modo de ar (Helmholtz da boca do violao): ~96 Hz (Dreadnought) ate ~124 Hz (GS Mini)
        const float helmHz = 96.0f + sizeNorm * 28.0f;
        const float helmGainDb = 5.5f - sizeNorm * 1.4f;
        computePeaking (helmHz, 3.2f, helmGainDb, helmB0, helmB1, helmB2, helmA1, helmA2);

        // 2. Modo principal do tampo (Spruce/Mahogany/Rosewood): ~195 Hz ate ~245 Hz
        // Quando tone e mais baixo (ex: D-18 Mahogany), enfatiza medios quentes;
        // quando tone e mais alto (ex: D-28 Rosewood / Taylor), esculpe um leve "scoop" elegante.
        const float topHz = 195.0f + sizeNorm * 48.0f;
        const float topGainDb = (clampedTone < 0.66f) ? 3.2f : -1.6f;
        computePeaking (topHz, 2.4f, topGainDb, topB0, topB1, topB2, topA1, topA2);

        // 3. Ressonancia de cavalete e brilho das cordas de bronze (2.6 kHz .. 4.4 kHz)
        const float bridgeHz = 2600.0f + clampedTone * 1700.0f;
        const float bridgeGainDb = -1.5f + clampedBright * 5.2f;
        computePeaking (bridgeHz, 1.35f, bridgeGainDb, bridgeB0, bridgeB1, bridgeB2, bridgeA1, bridgeA2);

        // 4. Filtro de ar/seda no topo (suaviza apenas aspereza extrema acima de 9.5 kHz .. 14 kHz)
        const float airHz = std::clamp (7500.0f + clampedTone * 6500.0f, 4500.0f, sr * 0.44f);
        computeLowpass (airHz, 0.72f, airB0, airB1, airB2, airA1, airA2);
        (void) twoPi;
    }

    float processSample (float x, float driveAmount) noexcept
    {
        const float drive = std::clamp (driveAmount, 0.0f, 1.0f);

        // MODO ACUSTICO: Caixa de ressonancia de madeira + brilho natural sem gabinete eletrico
        if (drive <= 0.005f)
        {
            const float m1 = runBiquad (x, helmB0, helmB1, helmB2, helmA1, helmA2, helmZ1, helmZ2);
            const float m2 = runBiquad (m1, topB0, topB1, topB2, topA1, topA2, topZ1, topZ2);
            const float m3 = runBiquad (m2, bridgeB0, bridgeB1, bridgeB2, bridgeA1, bridgeA2, bridgeZ1, bridgeZ2);
            const float out = runBiquad (m3, airB0, airB1, airB2, airA1, airA2, airZ1, airZ2);
            // Compressao natural sutil da madeira do tampo
            return std::tanh (out * 0.92f) * 1.18f;
        }

        // MODO ELETRICO: Preamp valvulado assimetrico + Tone + Gabinete 1x12
        const float preGain = 1.0f + drive * drive * 8.5f;
        const float driven = x * preGain;

        const float bias = 0.08f * drive;
        float shaped = std::tanh (driven + bias) - std::tanh (bias);
        shaped *= 1.0f / (1.0f + 0.55f * drive);

        const float withBody = runBiquad (shaped, bodyB0, bodyB1, bodyB2, bodyA1, bodyA2, bodyZ1, bodyZ2);
        const float withTone = runBiquad (withBody, toneB0, toneB1, toneB2, toneA1, toneA2, toneZ1, toneZ2);
        return runBiquad (withTone, cabB0, cabB1, cabB2, cabA1, cabA2, cabZ1, cabZ2);
    }

private:
    void computeLowpass (float cutoffHz, float q, float& b0, float& b1, float& b2, float& a1, float& a2) const noexcept
    {
        constexpr float twoPi = 6.28318530717958647692f;
        const float omega = twoPi * cutoffHz / static_cast<float> (sampleRate);
        const float sinW = std::sin (omega);
        const float cosW = std::cos (omega);
        const float alpha = sinW / (2.0f * q);
        const float a0 = 1.0f + alpha;

        b0 = ((1.0f - cosW) * 0.5f) / a0;
        b1 = (1.0f - cosW) / a0;
        b2 = b0;
        a1 = (-2.0f * cosW) / a0;
        a2 = (1.0f - alpha) / a0;
    }

    void computePeaking (float centerHz, float q, float gainDb, float& b0, float& b1, float& b2, float& a1, float& a2) const noexcept
    {
        constexpr float twoPi = 6.28318530717958647692f;
        const float sr = static_cast<float> (sampleRate);
        const float freq = std::clamp (centerHz, 40.0f, sr * 0.42f);
        const float omega = twoPi * freq / sr;
        const float sinW = std::sin (omega);
        const float cosW = std::cos (omega);
        const float a = std::pow (10.0f, gainDb / 40.0f);
        const float alpha = sinW / (2.0f * q);
        const float a0 = 1.0f + alpha / a;

        b0 = (1.0f + alpha * a) / a0;
        b1 = (-2.0f * cosW) / a0;
        b2 = (1.0f - alpha * a) / a0;
        a1 = (-2.0f * cosW) / a0;
        a2 = (1.0f - alpha / a) / a0;
    }

    static inline float runBiquad (float x, float b0, float b1, float b2, float a1, float a2, float& z1, float& z2) noexcept
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        if (! std::isfinite (y) || std::abs (y) < 1.0e-15f)
        {
            z1 = 0.0f;
            z2 = 0.0f;
            return 0.0f;
        }
        return y;
    }

    double sampleRate = 44100.0;
    float toneB0 = 1.0f, toneB1 = 0.0f, toneB2 = 0.0f, toneA1 = 0.0f, toneA2 = 0.0f;
    float cabB0 = 1.0f, cabB1 = 0.0f, cabB2 = 0.0f, cabA1 = 0.0f, cabA2 = 0.0f;
    float bodyB0 = 1.0f, bodyB1 = 0.0f, bodyB2 = 0.0f, bodyA1 = 0.0f, bodyA2 = 0.0f;

    float helmB0 = 1.0f, helmB1 = 0.0f, helmB2 = 0.0f, helmA1 = 0.0f, helmA2 = 0.0f;
    float topB0 = 1.0f, topB1 = 0.0f, topB2 = 0.0f, topA1 = 0.0f, topA2 = 0.0f;
    float bridgeB0 = 1.0f, bridgeB1 = 0.0f, bridgeB2 = 0.0f, bridgeA1 = 0.0f, bridgeA2 = 0.0f;
    float airB0 = 1.0f, airB1 = 0.0f, airB2 = 0.0f, airA1 = 0.0f, airA2 = 0.0f;

    float toneZ1 = 0.0f, toneZ2 = 0.0f;
    float cabZ1 = 0.0f, cabZ2 = 0.0f;
    float bodyZ1 = 0.0f, bodyZ2 = 0.0f;
    float helmZ1 = 0.0f, helmZ2 = 0.0f;
    float topZ1 = 0.0f, topZ2 = 0.0f;
    float bridgeZ1 = 0.0f, bridgeZ2 = 0.0f;
    float airZ1 = 0.0f, airZ2 = 0.0f;
};

} // namespace resonanz::dsp