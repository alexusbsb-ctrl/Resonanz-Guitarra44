#pragma once

#include <array>
#include <cstddef>

namespace resonanz
{
inline constexpr std::array<const char*, 20> kPresetParameterIds {
    "pickPos", "pickupPos", "brightness", "damping", "sustain", "stiffness",
    "palmMute", "drive", "tone", "playMode", "strumDir", "strumSpeed",
    "strumHumanize", "arpPattern", "arpRate", "arpOctaves", "arpGate",
    "outputGain", "limiterCeiling", "limiterMode"
};

struct FactoryPreset
{
    const char* name;
    std::array<float, 20> values;
};

constexpr FactoryPreset makePreset (const char* name, float pick, float pickup,
                                    float bright, float damping, float sustain,
                                    float stiffness, float mute, float drive,
                                    float tone, float output = 0.0f)
{
    return { name, { pick, pickup, bright, damping, sustain, stiffness, mute, drive, tone,
                     0.0f, 2.0f, 26.0f, 0.25f, 0.0f, 3.0f, 1.0f, 0.72f,
                     output, -0.3f, 0.0f } };
}

// Presets calibrados para o motor hibrido (Eletrico + Ressonancia Modal Acustica):
// - Default: Guitarra eletrica articulada com drive organico
// - Martin D-28: Dreadnought Rosewood (graves profundos 96Hz, medios esculpidos, sustain longo)
// - Martin D-18: Dreadnought Mahogany (ataque seco, medios quentes e amadeirados, decaimento rapido)
// - Martin 000-28: Auditorium compacto (corpo 112Hz, resposta imediata para fingerstyle)
// - Taylor 814ce: Grand Auditorium moderno (agudos cristalinos, brilho harmonico estendido)
// - Taylor GS Mini: Corpo reduzido 122Hz (foco medio-agudo percusivo e ataque agil)
// Guitarras eletricas Fender (drive > 0, usam o modo eletrico: captador + preamp + gabinete):
// - Stratocaster: single-coils vitreos, posicao intermediaria, sustain equilibrado
// - Telecaster: captador da ponte, twang cortante e ataque muito brilhante
// - Jazzmaster: captadores largos, timbre quente e aberto, decaimento mais curto
// - Jaguar: escala curta, ataque percussivo e fino, sustain curto
// - Mustang: escala curta, medios encorpados e drive mais presente
inline constexpr std::array<FactoryPreset, 11> kFactoryPresets {{
    makePreset ("Default",                    0.22f, 0.14f, 0.65f, 0.32f, 0.72f, 0.20f, 0.00f, 0.24f, 0.68f,  0.0f),
    makePreset ("Martin D-28 (inspirado)",    0.29f, 0.15f, 0.66f, 0.22f, 0.90f, 0.14f, 0.00f, 0.00f, 0.76f,  0.5f),
    makePreset ("Martin D-18 (inspirado)",    0.25f, 0.16f, 0.52f, 0.44f, 0.64f, 0.11f, 0.02f, 0.00f, 0.52f,  1.2f),
    makePreset ("Martin 000-28 (inspirado)",  0.36f, 0.21f, 0.58f, 0.32f, 0.78f, 0.09f, 0.00f, 0.00f, 0.68f,  0.8f),
    makePreset ("Taylor 814ce (inspirado)",   0.18f, 0.18f, 0.92f, 0.16f, 0.88f, 0.19f, 0.00f, 0.00f, 0.95f, -0.5f),
    makePreset ("Taylor GS Mini (inspirado)", 0.23f, 0.24f, 0.76f, 0.50f, 0.54f, 0.10f, 0.04f, 0.00f, 0.82f,  1.5f),
    makePreset ("Fender Stratocaster (inspirado)", 0.180f, 0.200f, 0.80f, 0.26f, 0.74f, 0.20f, 0.00f, 0.12f, 0.80f,  0.0f),
    makePreset ("Fender Telecaster (inspirado)",   0.120f, 0.090f, 0.90f, 0.30f, 0.68f, 0.24f, 0.00f, 0.18f, 0.86f, -0.5f),
    makePreset ("Fender Jazzmaster (inspirado)",   0.260f, 0.240f, 0.60f, 0.40f, 0.60f, 0.18f, 0.00f, 0.14f, 0.62f,  0.5f),
    makePreset ("Fender Jaguar (inspirado)",       0.150f, 0.120f, 0.84f, 0.50f, 0.50f, 0.14f, 0.03f, 0.16f, 0.78f,  0.0f),
    makePreset ("Fender Mustang (inspirado)",      0.220f, 0.170f, 0.68f, 0.44f, 0.56f, 0.12f, 0.00f, 0.30f, 0.66f, -1.0f)
}};

// Indices 1..5 sao violoes (drive zero); 6..10 sao guitarras eletricas Fender.
inline constexpr std::size_t kFirstElectricPresetIndex = 6;

constexpr bool isValidPresetIndex (int index) noexcept
{
    return index >= 0 && index < static_cast<int> (kFactoryPresets.size());
}

template <typename Apply>
bool visitPresetParameters (int index, Apply&& apply)
{
    if (! isValidPresetIndex (index))
        return false;
    const auto& preset = kFactoryPresets[static_cast<std::size_t> (index)];
    for (std::size_t i = 0; i < kPresetParameterIds.size(); ++i)
        apply (kPresetParameterIds[i], preset.values[i]);
    return true;
}
} // namespace resonanz