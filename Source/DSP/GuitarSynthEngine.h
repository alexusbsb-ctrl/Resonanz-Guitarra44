#pragma once

#include "ElectricGuitarAmp.h"
#include "PhysicalString.h"
#include "SafetyOutputStage.h"
#include "StrumArpEngine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace resonanz::dsp
{

struct SynthParams
{
    StringParams stringParams;
    PerformanceParams performance;

    float drive = 0.25f;
    float tone = 0.68f;
    float outputGainDb = 0.0f;
    float limiterCeilingDb = -0.3f;
    LimiterMode limiterMode = LimiterMode::LimiterAndSoftClip;
};

class GuitarSynthEngine
{
public:
    static constexpr int kNumVoices = 12;

    void prepare (double newSampleRate, int maxBlockSize)
    {
        sampleRate = (newSampleRate > 8000.0 && std::isfinite (newSampleRate)) ? newSampleRate : 44100.0;
        for (auto& v : voices)
            v.prepare (sampleRate);

        ampL.prepare (sampleRate);
        ampR.prepare (sampleRate);
        strumArp.prepare (sampleRate);
        safety.prepare (sampleRate);

        const std::size_t roomBufSize = static_cast<std::size_t> (std::ceil (sampleRate * 0.04)) + 16;
        roomDelayL.assign (roomBufSize, 0.0f);
        roomDelayR.assign (roomBufSize, 0.0f);
        roomTapL = static_cast<std::size_t> (std::round (sampleRate * 0.0115)); // 11.5 ms
        roomTapR = static_cast<std::size_t> (std::round (sampleRate * 0.0173)); // 17.3 ms

        blockEvents.reserve (static_cast<std::size_t> (std::max (64, maxBlockSize)));
        reset();
    }

    void reset() noexcept
    {
        for (auto& v : voices)
            v.reset();
        ampL.reset();
        ampR.reset();
        strumArp.reset();
        safety.reset();
        std::fill (roomDelayL.begin(), roomDelayL.end(), 0.0f);
        std::fill (roomDelayR.begin(), roomDelayR.end(), 0.0f);
        roomWriteIdx = 0;
        roomLpL = 0.0f;
        roomLpR = 0.0f;
        blockEvents.clear();
        stringVoiceIndices.fill (-1);
        triggerCounter = 0;
        pitchBendRatio = 1.0f;
    }

    void setPitchBendSemitones (float semitones) noexcept
    {
        const float clamped = std::clamp (semitones, -12.0f, 12.0f);
        pitchBendRatio = std::pow (2.0f, clamped / 12.0f);
        for (auto& v : voices)
            v.setPitchBendRatio (pitchBendRatio);
    }

    void pushNoteOn (int sampleOffset, int midiNote, float velocity, const SynthParams& params)
    {
        strumArp.handleNoteOn (sampleOffset, midiNote, velocity, params.performance, blockEvents);
    }

    void pushNoteOff (int sampleOffset, int midiNote, const SynthParams& params)
    {
        strumArp.handleNoteOff (sampleOffset, midiNote, params.performance, blockEvents);
    }

    void pushStringNoteOn (int sampleOffset, int stringIndex, int midiNote, float velocity, const SynthParams&)
    {
        if (midiNote < 0 || midiNote > 127 || ! std::isfinite (velocity))
            return;
        const int safeString = stringIndex >= 0 && stringIndex < 6 ? stringIndex : -1;
        blockEvents.push_back ({ std::max (0, sampleOffset), midiNote,
                                 std::clamp (velocity, 0.05f, 1.0f), true, safeString });
    }

    void allNotesOff() noexcept
    {
        strumArp.reset();
        stringVoiceIndices.fill (-1);
        for (auto& v : voices)
            v.release();
    }

    void renderBlock (float* left, float* right, int numSamples, double bpm, const SynthParams& params)
    {
        if (left == nullptr || numSamples <= 0)
            return;

        strumArp.processBlockEvents (numSamples, bpm, params.performance, blockEvents);

        std::sort (blockEvents.begin(), blockEvents.end(), [] (const TriggerEvent& a, const TriggerEvent& b)
        {
            return a.sampleOffset < b.sampleOffset;
        });

        const bool acousticMode = (params.drive <= 0.005f);

        // Micro-assimetria entre canais L/R simula captacao estereo (braco vs cavalete)
        ampL.updateFilters (params.tone, params.stringParams.pickupPosition, params.stringParams.brightness);
        ampR.updateFilters (std::clamp (params.tone - 0.035f, 0.0f, 1.0f),
                            std::clamp (params.stringParams.pickupPosition + 0.012f, 0.08f, 0.30f),
                            params.stringParams.brightness);

        safety.setCeilingDb (params.limiterCeilingDb);
        safety.setMode (params.limiterMode);

        const float masterGain = std::pow (10.0f, std::clamp (params.outputGainDb, -24.0f, 12.0f) / 20.0f);
        const float stereoWidth = acousticMode ? 0.016f : 0.011f;
        const float roomMix = acousticMode ? 0.14f : 0.04f;
        std::size_t evIndex = 0;

        for (int i = 0; i < numSamples; ++i)
        {
            while (evIndex < blockEvents.size() && blockEvents[evIndex].sampleOffset <= i)
            {
                const auto& ev = blockEvents[evIndex];
                if (ev.isNoteOn)
                    allocateAndTriggerVoice (ev.midiNote, ev.velocity, params.stringParams, ev.stringIndex);
                else
                    releaseVoiceForNote (ev.midiNote);
                ++evIndex;
            }

            float sumL = 0.0f;
            float sumR = 0.0f;
            for (int v = 0; v < kNumVoices; ++v)
            {
                if (! voices[static_cast<std::size_t> (v)].isActive())
                    continue;

                const float s = voices[static_cast<std::size_t> (v)].processSample (params.stringParams, acousticMode);
                const float pan = std::clamp ((static_cast<float> (voices[static_cast<std::size_t> (v)].getMidiNote()) - 60.0f) * stereoWidth, -0.28f, 0.28f);
                sumL += s * (0.5f - pan * 0.5f) * 1.45f;
                sumR += s * (0.5f + pan * 0.5f) * 1.45f;
            }

            float outL = ampL.processSample (sumL, params.drive);
            float outR = ampR.processSample (sumR, params.drive);

            // Reflexoes iniciais de ambiente de estudio (early reflections estereo cruzadas)
            if (! roomDelayL.empty())
            {
                const std::size_t rSize = roomDelayL.size();
                const std::size_t readIdxL = (roomWriteIdx + rSize - roomTapL) % rSize;
                const std::size_t readIdxR = (roomWriteIdx + rSize - roomTapR) % rSize;

                roomLpL = roomLpL + 0.35f * (roomDelayR[readIdxR] - roomLpL);
                roomLpR = roomLpR + 0.35f * (roomDelayL[readIdxL] - roomLpR);

                roomDelayL[roomWriteIdx] = outL;
                roomDelayR[roomWriteIdx] = outR;
                roomWriteIdx = (roomWriteIdx + 1) % rSize;

                outL += roomLpL * roomMix;
                outR += roomLpR * roomMix;
            }

            left[i] = outL * masterGain;
            if (right != nullptr)
                right[i] = outR * masterGain;
        }

        blockEvents.clear();
        safety.processBlock (left, right, numSamples);
    }

    const SafetyOutputStage& getSafetyStage() const noexcept { return safety; }
    SafetyOutputStage& getSafetyStage() noexcept { return safety; }

    int getActiveVoiceCount() const noexcept
    {
        int count = 0;
        for (const auto& v : voices)
            if (v.isActive())
                ++count;
        return count;
    }

private:
    void allocateAndTriggerVoice (int midiNote, float velocity, const StringParams& stringParams, int stringIndex = -1) noexcept
    {
        int selected = -1;

        if (stringIndex >= 0 && stringIndex < 6)
        {
            const int previous = stringVoiceIndices[static_cast<std::size_t> (stringIndex)];
            if (previous >= 0 && voices[static_cast<std::size_t> (previous)].isActive())
                selected = previous;
        }

        if (selected < 0 && stringIndex < 0)
        {
            for (int index = 0; index < kNumVoices; ++index)
            {
                const auto& voice = voices[static_cast<std::size_t> (index)];
                if (voice.isActive() && voice.getMidiNote() == midiNote)
                {
                    selected = index;
                    break;
                }
            }
        }

        if (selected < 0)
        {
            for (int index = 0; index < kNumVoices; ++index)
                if (! voices[static_cast<std::size_t> (index)].isActive())
                {
                    selected = index;
                    break;
                }
        }

        if (selected < 0)
        {
            selected = 0;
            for (int index = 1; index < kNumVoices; ++index)
            {
                const auto& voice = voices[static_cast<std::size_t> (index)];
                const auto& candidate = voices[static_cast<std::size_t> (selected)];
                const bool released = ! voice.isHeld();
                const bool candidateReleased = ! candidate.isHeld();
                if ((released && ! candidateReleased)
                    || (released == candidateReleased && voice.getAgeSamples() > candidate.getAgeSamples()))
                    selected = index;
            }
        }

        for (auto& mappedVoice : stringVoiceIndices)
            if (mappedVoice == selected)
                mappedVoice = -1;
        if (stringIndex >= 0 && stringIndex < 6)
            stringVoiceIndices[static_cast<std::size_t> (stringIndex)] = selected;

        auto& voice = voices[static_cast<std::size_t> (selected)];
        voice.setPitchBendRatio (pitchBendRatio);
        voice.trigger (midiNote, velocity, stringParams, ++triggerCounter);
    }

    void releaseVoiceForNote (int midiNote) noexcept
    {
        for (auto& v : voices)
        {
            if (v.isActive() && v.getMidiNote() == midiNote)
                v.release();
        }
    }

    double sampleRate = 44100.0;
    std::array<PhysicalString, kNumVoices> voices;
    std::array<int, 6> stringVoiceIndices { -1, -1, -1, -1, -1, -1 };
    ElectricGuitarAmp ampL;
    ElectricGuitarAmp ampR;
    StrumArpEngine strumArp;
    SafetyOutputStage safety;

    std::vector<float> roomDelayL, roomDelayR;
    std::size_t roomTapL = 0, roomTapR = 0, roomWriteIdx = 0;
    float roomLpL = 0.0f, roomLpR = 0.0f;
    std::vector<TriggerEvent> blockEvents;
    uint32_t triggerCounter = 0;
    float pitchBendRatio = 1.0f;
};

} // namespace resonanz::dsp
