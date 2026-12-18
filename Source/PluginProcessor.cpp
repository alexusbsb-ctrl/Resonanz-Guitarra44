#include "PluginProcessor.h"
#include "PluginEditor.h"

ResonanzGuitarAudioProcessor::ResonanzGuitarAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "RESONANZ_PARAMS", createParameterLayout())
{
    pickPosParam        = apvts.getRawParameterValue ("pickPos");
    pickupPosParam      = apvts.getRawParameterValue ("pickupPos");
    brightnessParam     = apvts.getRawParameterValue ("brightness");
    dampingParam        = apvts.getRawParameterValue ("damping");
    sustainParam        = apvts.getRawParameterValue ("sustain");
    stiffnessParam      = apvts.getRawParameterValue ("stiffness");
    palmMuteParam       = apvts.getRawParameterValue ("palmMute");
    driveParam          = apvts.getRawParameterValue ("drive");
    toneParam           = apvts.getRawParameterValue ("tone");

    playModeParam       = apvts.getRawParameterValue ("playMode");
    strumDirParam       = apvts.getRawParameterValue ("strumDir");
    strumSpeedParam     = apvts.getRawParameterValue ("strumSpeed");
    strumHumanizeParam  = apvts.getRawParameterValue ("strumHumanize");
    arpPatternParam     = apvts.getRawParameterValue ("arpPattern");
    arpRateParam        = apvts.getRawParameterValue ("arpRate");
    arpOctavesParam     = apvts.getRawParameterValue ("arpOctaves");
    arpGateParam        = apvts.getRawParameterValue ("arpGate");

    outputGainParam     = apvts.getRawParameterValue ("outputGain");
    limiterCeilingParam = apvts.getRawParameterValue ("limiterCeiling");
    limiterModeParam    = apvts.getRawParameterValue ("limiterMode");
    effectTypeParam     = apvts.getRawParameterValue ("effectType");
    effectMixParam      = apvts.getRawParameterValue ("effectMix");
    effectAmountParam   = apvts.getRawParameterValue ("effectAmount");
    effectRateParam     = apvts.getRawParameterValue ("effectRate");
    effectTimeParam     = apvts.getRawParameterValue ("effectTime");
}

const juce::String ResonanzGuitarAudioProcessor::getProgramName (int index)
{
    if (! resonanz::isValidPresetIndex (index))
        return {};
    return juce::String::fromUTF8 (resonanz::kFactoryPresets[static_cast<std::size_t> (index)].name);
}

void ResonanzGuitarAudioProcessor::setCurrentProgram (int index)
{
    if (! resonanz::isValidPresetIndex (index))
        return;

    resonanz::visitPresetParameters (index, [this] (const char* id, float value)
    {
        if (auto* parameter = apvts.getParameter (id))
            parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
    });
    currentProgram.store (index, std::memory_order_relaxed);
    updateHostDisplay (juce::AudioProcessorListener::ChangeDetails().withProgramChanged (true));
}

void ResonanzGuitarAudioProcessor::queueUiNote (int stringIndex, int midiNote, float velocity) noexcept
{
    if (midiNote < 0 || midiNote > 127 || ! std::isfinite (velocity))
        return;

    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    uiNoteFifo.prepareToWrite (1, start1, size1, start2, size2);
    if (size1 > 0)
        uiNoteEvents[static_cast<std::size_t> (start1)] = { stringIndex, midiNote, velocity };
    else if (size2 > 0)
        uiNoteEvents[static_cast<std::size_t> (start2)] = { stringIndex, midiNote, velocity };
    uiNoteFifo.finishedWrite (size1 + size2);
}

juce::AudioProcessorValueTreeState::ParameterLayout ResonanzGuitarAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // Physical Modeling Guitar
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "pickPos", 1 }, "Pick Position",
        juce::NormalisableRange<float> (0.08f, 0.48f, 0.005f), 0.22f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "pickupPos", 1 }, "Pickup Position",
        juce::NormalisableRange<float> (0.08f, 0.28f, 0.005f), 0.14f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "brightness", 1 }, "Brightness",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.65f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "damping", 1 }, "Damping",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.32f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "sustain", 1 }, "Sustain",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.72f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "stiffness", 1 }, "String Stiffness",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.20f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "palmMute", 1 }, "Palm Mute",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "drive", 1 }, "Amp Drive",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.24f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "tone", 1 }, "Tone",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.68f));

    // Strumming & Arpeggio
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "playMode", 1 }, "Play Mode",
        juce::StringArray { "Poly", "Strum", "Arpeggio" }, 0));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "strumDir", 1 }, "Strum Direction",
        juce::StringArray { "Down", "Up", "Alternate" }, 2));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "strumSpeed", 1 }, "Strum Speed (ms)",
        juce::NormalisableRange<float> (5.0f, 90.0f, 0.5f), 26.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "strumHumanize", 1 }, "Humanize",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.25f));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "arpPattern", 1 }, "Arp Pattern",
        juce::StringArray { "Up", "Down", "Up-Down", "Random" }, 0));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "arpRate", 1 }, "Arp Rate",
        juce::StringArray { "1/4", "1/8", "1/8T", "1/16", "1/32" }, 3));

    params.push_back (std::make_unique<juce::AudioParameterInt> (
        juce::ParameterID { "arpOctaves", 1 }, "Arp Octaves", 1, 3, 1));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "arpGate", 1 }, "Arp Gate",
        juce::NormalisableRange<float> (0.15f, 0.98f, 0.01f), 0.72f));

    // Safety Output Stage
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "outputGain", 1 }, "Output Gain (dB)",
        juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "limiterCeiling", 1 }, "Safety Ceiling (dBFS)",
        juce::NormalisableRange<float> (-6.0f, -0.1f, 0.1f), -0.3f));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "limiterMode", 1 }, "Safety Limiter Mode",
        juce::StringArray { "Limiter + Soft Clip", "Soft Clip Only", "Brickwall Limiter" }, 0));

    // Amplifier effects: these parameters remain available when changing factory presets.
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "effectType", 1 }, "Amplifier Effect",
        juce::StringArray { "Clean", "Drive", "Fuzz", "Overdrive", "Reverb", "Tremolo", "Delay", "Phaser", "Flanger", "Chorus" }, 0));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "effectMix", 1 }, "Effect Mix", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.65f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "effectAmount", 1 }, "Effect Amount", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.55f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "effectRate", 1 }, "Effect Rate (Hz)", juce::NormalisableRange<float> (0.1f, 8.0f, 0.01f), 1.2f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "effectTime", 1 }, "Effect Time", juce::NormalisableRange<float> (0.02f, 1.5f, 0.01f), 0.35f));

    return { params.begin(), params.end() };
}

void ResonanzGuitarAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    outputSafety.prepare (sampleRate);
    effectSampleRate = (sampleRate > 8000.0 && std::isfinite (sampleRate)) ? sampleRate : 44100.0;
    const auto delaySize = static_cast<std::size_t> (std::ceil (effectSampleRate * 2.5)) + 8;
    effectDelayL.assign (delaySize, 0.0f);
    effectDelayR.assign (delaySize, 0.0f);
    effectWriteIndex = 0;
    effectLfoPhase = 0.0;
    delayToneL = delayToneR = 0.0f;
    delaySamplesSmoothed = effectSampleRate * 0.35;
    reverb.reset();
    effectLowL = effectLowR = 0.0f;
    phaserL.fill (0.0f); phaserR.fill (0.0f);
}

void ResonanzGuitarAudioProcessor::releaseResources()
{
    engine.reset();
    outputSafety.reset();
    uiNoteFifo.reset();
    std::fill (effectDelayL.begin(), effectDelayL.end(), 0.0f);
    std::fill (effectDelayR.begin(), effectDelayR.end(), 0.0f);
    effectWriteIndex = 0; effectLfoPhase = 0.0;
    delayToneL = delayToneR = 0.0f;
    delaySamplesSmoothed = effectSampleRate * 0.35;
    reverb.reset();
    previousEffectType = -1;
    effectLowL = effectLowR = 0.0f;
    phaserL.fill (0.0f); phaserR.fill (0.0f);
}

bool ResonanzGuitarAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

resonanz::dsp::SynthParams ResonanzGuitarAudioProcessor::readParameters() const noexcept
{
    resonanz::dsp::SynthParams p;
    p.stringParams.pickPosition   = pickPosParam->load (std::memory_order_relaxed);
    p.stringParams.pickupPosition = pickupPosParam->load (std::memory_order_relaxed);
    p.stringParams.brightness     = brightnessParam->load (std::memory_order_relaxed);
    p.stringParams.damping        = dampingParam->load (std::memory_order_relaxed);
    p.stringParams.sustain        = sustainParam->load (std::memory_order_relaxed);
    p.stringParams.stiffness      = stiffnessParam->load (std::memory_order_relaxed);
    p.stringParams.palmMute       = palmMuteParam->load (std::memory_order_relaxed);

    p.drive = driveParam->load (std::memory_order_relaxed);
    p.tone  = toneParam->load (std::memory_order_relaxed);

    p.performance.playMode       = static_cast<resonanz::dsp::PlayMode> (static_cast<int> (std::round (playModeParam->load (std::memory_order_relaxed))));
    p.performance.strumDirection = static_cast<resonanz::dsp::StrumDirection> (static_cast<int> (std::round (strumDirParam->load (std::memory_order_relaxed))));
    p.performance.strumSpeedMs   = strumSpeedParam->load (std::memory_order_relaxed);
    p.performance.strumHumanize  = strumHumanizeParam->load (std::memory_order_relaxed);
    p.performance.arpPattern     = static_cast<resonanz::dsp::ArpPattern> (static_cast<int> (std::round (arpPatternParam->load (std::memory_order_relaxed))));
    p.performance.arpRate        = static_cast<resonanz::dsp::ArpRate> (static_cast<int> (std::round (arpRateParam->load (std::memory_order_relaxed))));
    p.performance.arpOctaves     = static_cast<int> (std::round (arpOctavesParam->load (std::memory_order_relaxed)));
    p.performance.arpGate        = arpGateParam->load (std::memory_order_relaxed);

    p.outputGainDb     = outputGainParam->load (std::memory_order_relaxed);
    p.limiterCeilingDb = limiterCeilingParam->load (std::memory_order_relaxed);
    p.limiterMode      = static_cast<resonanz::dsp::LimiterMode> (static_cast<int> (std::round (limiterModeParam->load (std::memory_order_relaxed))));
    return p;
}

void ResonanzGuitarAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    // Protecao de hardware da CPU contra denormals (FTZ/DAZ) durante todo o processBlock
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    buffer.clear();

    if (numSamples <= 0 || numChannels <= 0)
        return;

    const auto params = readParameters();

    // Consome as notas das cordas e do teclado desenhados na interface.
    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    uiNoteFifo.prepareToRead (uiNoteFifo.getNumReady(), start1, size1, start2, size2);
    const auto dispatchUiNotes = [&] (int start, int size)
    {
        for (int index = 0; index < size; ++index)
        {
            const auto& event = uiNoteEvents[static_cast<std::size_t> (start + index)];
            engine.pushStringNoteOn (0, event.stringIndex, event.midiNote, event.velocity, params);
        }
    };
    dispatchUiNotes (start1, size1);
    dispatchUiNotes (start2, size2);
    uiNoteFifo.finishedRead (size1 + size2);

    // Obtem BPM do host DAW (padrao 120 BPM caso nao disponivel)
    double bpm = 120.0;
    if (auto* audioPlayHead = getPlayHead())
    {
        if (auto pos = audioPlayHead->getPosition())
        {
            if (auto hostBpm = pos->getBpm())
            {
                if (std::isfinite (*hostBpm) && *hostBpm >= 25.0 && *hostBpm <= 300.0)
                    bpm = *hostBpm;
            }
        }
    }

    // Processa eventos MIDI recebidos da DAW
    for (const auto metadata : midiMessages)
    {
        const auto msg = metadata.getMessage();
        const int sampleOffset = std::clamp (metadata.samplePosition, 0, numSamples - 1);

        if (msg.isNoteOn (false))
        {
            engine.pushNoteOn (sampleOffset, msg.getNoteNumber(), msg.getFloatVelocity(), params);
        }
        else if (msg.isNoteOff (true))
        {
            engine.pushNoteOff (sampleOffset, msg.getNoteNumber(), params);
        }
        else if (msg.isPitchWheel())
        {
            const float normWheel = (static_cast<float> (msg.getPitchWheelValue()) - 8192.0f) / 8192.0f;
            engine.setPitchBendSemitones (normWheel * 2.0f);
        }
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
        {
            engine.allNotesOff();
        }
    }

    float* left = buffer.getWritePointer (0);
    float* right = (numChannels > 1) ? buffer.getWritePointer (1) : nullptr;

    // Renderizacao do motor fisico + estagio de seguranca (SafetyOutputStage: NaN/Inf/denormals + Limiter/Clipper)
    engine.renderBlock (left, right, numSamples, bpm, params);
    processEffects (buffer);
    // Limiter/clipper FINAL independente: nunca reutiliza o envelope do limiter interno
    // do sintetizador. Protege tambem o feedback e os picos produzidos pelos efeitos.
    outputSafety.setCeilingDb (params.limiterCeilingDb);
    outputSafety.setMode (params.limiterMode);
    outputSafety.processBlock (left, right, numSamples);

    // Garantia adicional para quaisquer canais extras alem de estereo
    for (int ch = 2; ch < numChannels; ++ch)
        buffer.clear (ch, 0, numSamples);
}

void ResonanzGuitarAudioProcessor::processEffects (juce::AudioBuffer<float>& buffer) noexcept
{
    const int type = juce::jlimit (0, 9, static_cast<int> (std::round (effectTypeParam->load (std::memory_order_relaxed))));
    const int channels = buffer.getNumChannels();
    const int samples = buffer.getNumSamples();
    if (samples <= 0 || channels <= 0)
        return;

    for (int ch = 0; ch < juce::jmin (channels, 2); ++ch)
    {
        auto* data = buffer.getWritePointer (ch);
        for (int i = 0; i < samples; ++i)
            if (! std::isfinite (data[i]) || std::abs (data[i]) < 1.0e-15f)
                data[i] = 0.0f;
    }

    if (type == 0 || effectDelayL.size() < 8)
    {
        previousEffectType = type;
        return;
    }

    // Evita que o conteúdo de um efeito anterior apareça como um ataque fantasma
    // ao selecionar outro efeito. A limpeza ocorre somente na troca de tipo.
    if (type != previousEffectType)
    {
        std::fill (effectDelayL.begin(), effectDelayL.end(), 0.0f);
        std::fill (effectDelayR.begin(), effectDelayR.end(), 0.0f);
        effectWriteIndex = 0;
        delayToneL = delayToneR = 0.0f;
        delaySamplesSmoothed = effectSampleRate * static_cast<double> (juce::jlimit (0.02f, 1.5f, effectTimeParam->load (std::memory_order_relaxed)));
        if (type == 4)
            reverb.reset();
    }

    const float mix = juce::jlimit (0.0f, 1.0f, effectMixParam->load (std::memory_order_relaxed));
    const float amount = juce::jlimit (0.0f, 1.0f, effectAmountParam->load (std::memory_order_relaxed));
    const float rate = juce::jlimit (0.1f, 8.0f, effectRateParam->load (std::memory_order_relaxed));
    const float time = juce::jlimit (0.02f, 1.5f, effectTimeParam->load (std::memory_order_relaxed));
    const auto size = effectDelayL.size();
    const double phaseInc = juce::MathConstants<double>::twoPi * static_cast<double> (rate) / effectSampleRate;

    if (type == 4)
    {
        juce::dsp::Reverb::Parameters rp;
        rp.roomSize = 0.35f + amount * 0.58f;
        rp.damping = 0.28f + (1.0f - amount) * 0.48f;
        rp.wetLevel = 1.0f;
        rp.dryLevel = 0.0f;
        rp.width = 0.88f;
        rp.freezeMode = 0.0f;
        reverb.setParameters (rp);
    }

    for (int i = 0; i < samples; ++i)
    {
        const float inL = std::isfinite (buffer.getSample (0, i)) ? buffer.getSample (0, i) : 0.0f;
        const float inR = channels > 1 && std::isfinite (buffer.getSample (1, i)) ? buffer.getSample (1, i) : inL;
        float wetL = inL, wetR = inR;
        const float lfo = static_cast<float> (0.5 + 0.5 * std::sin (effectLfoPhase));

        if (type == 1 || type == 2 || type == 3) // Drive / Fuzz / Overdrive
        {
            if (type == 3)
            {
                // Overdrive assimétrico: ganho de entrada, joelho suave e compensação
                // de volume. Preserva a dinâmica da palhetada sem gerar novos ataques.
                const float preGain = 2.2f + amount * 13.0f;
                const float bias = 0.035f + amount * 0.075f;
                const float norm = std::tanh (preGain * 0.34f);
                const auto diode = [preGain, bias, norm] (float x) noexcept
                {
                    const float driven = x * preGain;
                    const float positive = std::tanh ((driven + bias) * 1.22f);
                    const float negative = std::tanh ((driven - bias) * 0.88f);
                    const float shaped = driven >= 0.0f ? positive : negative;
                    return juce::jlimit (-1.35f, 1.35f, shaped / juce::jmax (norm, 0.1f));
                };
                wetL = diode (inL);
                wetR = diode (inR);
            }
            else
            {
                const float drive = 1.0f + amount * (type == 2 ? 34.0f : 15.0f);
                const float norm = std::max (std::tanh (drive), 1.0e-6f);
                const float shapedL = std::tanh (inL * drive) / norm;
                const float shapedR = std::tanh (inR * drive) / norm;
                wetL = type == 2 ? std::copysign (std::pow (std::abs (shapedL), 0.58f), shapedL) : shapedL;
                wetR = type == 2 ? std::copysign (std::pow (std::abs (shapedR), 0.58f), shapedR) : shapedR;
            }
        }
        else if (type == 4) // Reverb difuso (JUCE Schroeder), sem taps de eco destacados
        {
            wetL = inL;
            wetR = inR;
            reverb.processStereo (&wetL, &wetR, 1);
        }
        else if (type == 5) // Tremolo
        {
            const float gain = 1.0f - amount * 0.92f * lfo;
            wetL = inL * gain; wetR = inR * gain;
        }
        else if (type == 6) // Delay: repetição única e feedback filtrado para ecos macios
        {
            const double targetDelay = juce::jlimit (1.0, static_cast<double> (size - 2), effectSampleRate * static_cast<double> (time));
            // Suaviza mudanças do knob TIME e interpola entre amostras do buffer:
            // sem saltos de leitura, estalos ou duplicação do ataque original.
            const double timeSmoothing = 1.0 - std::exp (-1.0 / (effectSampleRate * 0.025));
            delaySamplesSmoothed += timeSmoothing * (targetDelay - delaySamplesSmoothed);
            const double readPosition = static_cast<double> (effectWriteIndex + size) - delaySamplesSmoothed;
            const auto read0 = static_cast<std::size_t> (std::floor (readPosition)) % size;
            const auto read1 = (read0 + 1) % size;
            const float fraction = static_cast<float> (readPosition - std::floor (readPosition));
            const float aL = std::isfinite (effectDelayL[read0]) ? effectDelayL[read0] : 0.0f;
            const float bL = std::isfinite (effectDelayL[read1]) ? effectDelayL[read1] : 0.0f;
            const float aR = std::isfinite (effectDelayR[read0]) ? effectDelayR[read0] : 0.0f;
            const float bR = std::isfinite (effectDelayR[read1]) ? effectDelayR[read1] : 0.0f;
            const float dL = aL + fraction * (bL - aL);
            const float dR = aR + fraction * (bR - aR);
            const float toneCoeff = 0.10f + amount * 0.24f;
            delayToneL += toneCoeff * (dL - delayToneL);
            delayToneR += toneCoeff * (dR - delayToneR);
            wetL = delayToneL;
            wetR = delayToneR;
            const float fb = juce::jlimit (0.0f, 0.48f, 0.10f + amount * 0.36f);
            effectDelayL[effectWriteIndex] = juce::jlimit (-1.8f, 1.8f, inL + delayToneR * fb);
            effectDelayR[effectWriteIndex] = juce::jlimit (-1.8f, 1.8f, inR + delayToneL * fb);
        }
        else if (type == 7) // Phaser
        {
            const float a = 0.15f + 0.72f * lfo;
            float xL = inL, xR = inR;
            for (std::size_t stage = 0; stage < phaserL.size(); ++stage)
            {
                if (! std::isfinite (phaserL[stage])) phaserL[stage] = 0.0f;
                if (! std::isfinite (phaserR[stage])) phaserR[stage] = 0.0f;
                const float yL = -a * xL + phaserL[stage]; phaserL[stage] = juce::jlimit (-4.0f, 4.0f, xL + a * yL); xL = yL;
                const float yR = -a * xR + phaserR[stage]; phaserR[stage] = juce::jlimit (-4.0f, 4.0f, xR + a * yR); xR = yR;
            }
            wetL = 0.5f * (inL + xL); wetR = 0.5f * (inR + xR);
        }
        else if (type == 8 || type == 9) // Flanger / Chorus
        {
            const float baseMs = type == 8 ? 0.004f : 0.018f;
            const float depthMs = type == 8 ? 0.004f : 0.012f;
            const auto delaySamples = static_cast<std::size_t> (juce::jlimit (1.0, static_cast<double> (size - 2), effectSampleRate * (baseMs + depthMs * lfo * (0.25f + amount))));
            const auto read = (effectWriteIndex + size - delaySamples) % size;
            const float dL = std::isfinite (effectDelayL[read]) ? effectDelayL[read] : 0.0f;
            const float dR = std::isfinite (effectDelayR[read]) ? effectDelayR[read] : 0.0f;
            wetL = dL; wetR = dR;
            const float fb = type == 8 ? 0.28f : 0.0f;
            effectDelayL[effectWriteIndex] = juce::jlimit (-2.0f, 2.0f, inL + dR * fb);
            effectDelayR[effectWriteIndex] = juce::jlimit (-2.0f, 2.0f, inR + dL * fb);
        }

        const float outL = inL * (1.0f - mix) + wetL * mix;
        const float outR = inR * (1.0f - mix) + wetR * mix;
        buffer.setSample (0, i, juce::jlimit (-4.0f, 4.0f, std::isfinite (outL) ? outL : 0.0f));
        if (channels > 1)
            buffer.setSample (1, i, juce::jlimit (-4.0f, 4.0f, std::isfinite (outR) ? outR : 0.0f));

        effectWriteIndex = (effectWriteIndex + 1) % size;
        effectLfoPhase += phaseInc;
        if (effectLfoPhase >= juce::MathConstants<double>::twoPi)
            effectLfoPhase -= juce::MathConstants<double>::twoPi;
        if (! std::isfinite (effectLfoPhase)) effectLfoPhase = 0.0;
    }
    previousEffectType = type;
}

juce::AudioProcessorEditor* ResonanzGuitarAudioProcessor::createEditor()
{
    return new ResonanzGuitarAudioProcessorEditor (*this);
}

void ResonanzGuitarAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("factoryPresetIndex", getCurrentProgram(), nullptr);
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void ResonanzGuitarAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName (apvts.state.getType()))
    {
        auto state = juce::ValueTree::fromXml (*xmlState);
        const int savedIndex = static_cast<int> (state.getProperty ("factoryPresetIndex", 0));
        // Restaurar os valores salvos, inclusive ajustes manuais, sem reaplicar o preset.
        apvts.replaceState (state);
        currentProgram.store (resonanz::isValidPresetIndex (savedIndex) ? savedIndex : 0,
                              std::memory_order_relaxed);
        updateHostDisplay (juce::AudioProcessorListener::ChangeDetails().withProgramChanged (true));
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ResonanzGuitarAudioProcessor();
}
