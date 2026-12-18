#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_basics/utilities/juce_Reverb.h>
#include <juce_dsp/juce_dsp.h>
#include "DSP/GuitarSynthEngine.h"
#include "FactoryPresets.h"

#include <array>
#include <vector>

class ResonanzGuitarAudioProcessor final : public juce::AudioProcessor
{
public:
    ResonanzGuitarAudioProcessor();
    ~ResonanzGuitarAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Resonanz Guitar"; }

    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }

    int getNumPrograms() override { return static_cast<int> (resonanz::kFactoryPresets.size()); }
    int getCurrentProgram() override { return currentProgram.load (std::memory_order_relaxed); }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }

    // Chamado apenas pela thread da interface; processBlock consome a fila lock-free.
    void queueUiNote (int stringIndex, int midiNote, float velocity) noexcept;

    float getOutputPeakLinear() const noexcept { return outputSafety.getPeakLinear(); }
    float getLimiterGainReductionDb() const noexcept { return outputSafety.getGainReductionDb(); }
    uint64_t getSanitizedFaultCount() const noexcept
    {
        return engine.getSafetyStage().getSanitizedFaultCount() + outputSafety.getSanitizedFaultCount();
    }
    int getActiveVoiceCount() const noexcept { return engine.getActiveVoiceCount(); }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    resonanz::dsp::SynthParams readParameters() const noexcept;
    std::atomic<int> currentProgram { 0 };

    struct UiNoteEvent
    {
        int stringIndex = -1;
        int midiNote = 60;
        float velocity = 0.8f;
    };

    juce::AudioProcessorValueTreeState apvts;
    resonanz::dsp::GuitarSynthEngine engine;
    resonanz::dsp::SafetyOutputStage outputSafety; // Protecao final, depois de todos os efeitos.
    juce::AbstractFifo uiNoteFifo { 256 };
    std::array<UiNoteEvent, 256> uiNoteEvents {};

    // Ponteiros atomicos rapidos para leitura lock-free no processBlock
    std::atomic<float>* pickPosParam = nullptr;
    std::atomic<float>* pickupPosParam = nullptr;
    std::atomic<float>* brightnessParam = nullptr;
    std::atomic<float>* dampingParam = nullptr;
    std::atomic<float>* sustainParam = nullptr;
    std::atomic<float>* stiffnessParam = nullptr;
    std::atomic<float>* palmMuteParam = nullptr;
    std::atomic<float>* driveParam = nullptr;
    std::atomic<float>* toneParam = nullptr;

    std::atomic<float>* playModeParam = nullptr;
    std::atomic<float>* strumDirParam = nullptr;
    std::atomic<float>* strumSpeedParam = nullptr;
    std::atomic<float>* strumHumanizeParam = nullptr;
    std::atomic<float>* arpPatternParam = nullptr;
    std::atomic<float>* arpRateParam = nullptr;
    std::atomic<float>* arpOctavesParam = nullptr;
    std::atomic<float>* arpGateParam = nullptr;

    std::atomic<float>* outputGainParam = nullptr;
    std::atomic<float>* limiterCeilingParam = nullptr;
    std::atomic<float>* limiterModeParam = nullptr;

    // Cadeia de efeitos aplicada depois do preset/modelagem da guitarra.
    std::atomic<float>* effectTypeParam = nullptr;
    std::atomic<float>* effectMixParam = nullptr;
    std::atomic<float>* effectAmountParam = nullptr;
    std::atomic<float>* effectRateParam = nullptr;
    std::atomic<float>* effectTimeParam = nullptr;
    void processEffects (juce::AudioBuffer<float>& buffer) noexcept;
    double effectSampleRate = 44100.0;
    std::vector<float> effectDelayL, effectDelayR;
    juce::Reverb reverb;
    float delayToneL = 0.0f, delayToneR = 0.0f;
    double delaySamplesSmoothed = 0.0;
    std::size_t effectWriteIndex = 0;
    double effectLfoPhase = 0.0;
    float effectLowL = 0.0f, effectLowR = 0.0f;
    std::array<float, 4> phaserL {}, phaserR {};
    int previousEffectType = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ResonanzGuitarAudioProcessor)
};
