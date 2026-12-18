#pragma once
#include <JuceHeader.h>

struct GuitarParams
{
    float pluckPos = 0.15f, brightness = 0.6f, decay = 0.8f, damping = 0.3f;
    float pickupPos = 0.2f, body = 0.4f, drive = 0.3f, tone = 0.6f;
};

class GuitarSound : public juce::SynthesiserSound
{
public:
    bool appliesToNote (int) override { return true; }
    bool appliesToChannel (int) override { return true; }
};

// Extended Karplus-Strong / digital waveguide string model:
// fractional delay line + loss filter + allpass dispersion + pluck & pickup comb filters.
class GuitarVoice : public juce::SynthesiserVoice
{
public:
    explicit GuitarVoice (const GuitarParams& p) : params (p) {}
    bool canPlaySound (juce::SynthesiserSound* s) override { return dynamic_cast<GuitarSound*> (s) != nullptr; }
    void startNote (int note, float velocity, juce::SynthesiserSound*, int) override;
    void stopNote (float, bool allowTailOff) override;
    void pitchWheelMoved (int v) override { bend = (v - 8192) / 8192.0f * 2.0f; }
    void controllerMoved (int, int) override {}
    void renderNextBlock (juce::AudioBuffer<float>&, int start, int num) override;

private:
    float readDelay (float d) const;
    const GuitarParams& params;
    std::vector<float> line;
    int writeIdx = 0;
    float delaySamples = 100.0f, baseFreq = 110.0f, bend = 0.0f;
    float lpState = 0.0f, apState = 0.0f, apIn = 0.0f, dcX = 0.0f, dcY = 0.0f;
    float loopGain = 0.996f, released = 1.0f;
    bool releasing = false;
    int silentCount = 0;
    juce::Random rng;
    std::vector<float> pickupBuf; int pickupIdx = 0;
};
