#include "GuitarVoice.h"

void GuitarVoice::startNote (int note, float velocity, juce::SynthesiserSound*, int)
{
    const double sr = getSampleRate();
    baseFreq = (float) juce::MidiMessage::getMidiNoteInHertz (note);
    delaySamples = (float) (sr / baseFreq);
    const int size = (int) delaySamples + 8;
    line.assign ((size_t) juce::jmax (size, 16), 0.0f);
    pickupBuf.assign (line.size(), 0.0f);
    writeIdx = pickupIdx = 0;
    lpState = apState = apIn = dcX = dcY = 0.0f;
    releasing = false; released = 1.0f; silentCount = 0;

    // Excitation: filtered noise burst shaped by pluck position (comb filter)
    const int N = (int) delaySamples;
    const int pluckOff = juce::jlimit (1, N - 1, (int) (params.pluckPos * N));
    std::vector<float> exc ((size_t) N);
    float lp = 0.0f;
    const float bright = 0.15f + 0.85f * params.brightness * (0.5f + 0.5f * velocity);
    for (int i = 0; i < N; ++i)
    {
        lp += bright * ((rng.nextFloat() * 2.0f - 1.0f) - lp);
        exc[(size_t) i] = lp;
    }
    for (int i = 0; i < N; ++i)
    {
        float v = exc[(size_t) i] - (i >= pluckOff ? exc[(size_t) (i - pluckOff)] : 0.0f);
        line[(size_t) i] = v * velocity;
    }
    writeIdx = N % (int) line.size();

    // Frequency-dependent decay: T60 between ~0.5 s and ~12 s
    const float t60 = 0.5f + params.decay * params.decay * 12.0f * juce::jlimit (0.3f, 1.0f, 220.0f / baseFreq + 0.3f);
    loopGain = std::pow (0.001f, 1.0f / (baseFreq * t60));
}

void GuitarVoice::stopNote (float, bool allowTailOff)
{
    if (allowTailOff) releasing = true;
    else { clearCurrentNote(); line.clear(); }
}

float GuitarVoice::readDelay (float d) const
{
    const int size = (int) line.size();
    float rp = (float) writeIdx - d;
    while (rp < 0) rp += (float) size;
    const int i0 = (int) rp;
    const float frac = rp - (float) i0;
    const int i1 = (i0 + 1) % size;
    return line[(size_t) i0] + frac * (line[(size_t) i1] - line[(size_t) i0]);
}

void GuitarVoice::renderNextBlock (juce::AudioBuffer<float>& out, int start, int num)
{
    if (! isVoiceActive() || line.empty()) return;

    const float sr = (float) getSampleRate();
    const float freq = baseFreq * std::pow (2.0f, bend / 12.0f);
    const float lossCoef = 0.2f + 0.75f * (1.0f - params.damping);   // one-pole lowpass amount
    const float apCoef = -0.12f;                                       // string stiffness/dispersion
    float d = sr / freq - 0.5f - 1.0f;                                 // compensate filter delay
    d = juce::jlimit (2.0f, (float) line.size() - 3.0f, d);
    const int pickupOff = juce::jlimit (1, (int) d - 1, (int) (params.pickupPos * d));
    const int size = (int) line.size();

    for (int s = 0; s < num; ++s)
    {
        float x = readDelay (d);
        lpState += lossCoef * (x - lpState);                           // loss filter
        float ap = apCoef * lpState + apIn - apCoef * apState;          // allpass dispersion
        apIn = lpState; apState = ap;

        if (releasing) released *= 0.9992f;
        float y = ap * loopGain * (releasing ? 0.995f : 1.0f);
        line[(size_t) writeIdx] = y;
        writeIdx = (writeIdx + 1) % size;

        // Pickup position comb
        pickupBuf[(size_t) pickupIdx] = x;
        int pr = pickupIdx - pickupOff; if (pr < 0) pr += size;
        float pick = x - 0.85f * pickupBuf[(size_t) pr];
        pickupIdx = (pickupIdx + 1) % size;

        // DC blocker
        float dc = pick - dcX + 0.995f * dcY; dcX = pick; dcY = dc;
        const float sample = dc * released;

        for (int c = 0; c < out.getNumChannels(); ++c)
            out.addSample (c, start + s, sample);

        silentCount = std::abs (sample) < 1.0e-5f ? silentCount + 1 : 0;
    }
    if (silentCount > (int) sr / 4 || released < 0.001f) { clearCurrentNote(); line.clear(); }
}
