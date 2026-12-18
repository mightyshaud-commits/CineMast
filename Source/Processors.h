#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Loudness.h"

// Shared transport + mix state, read by every node in the graph.
struct Transport : public juce::AudioPlayHead
{
    std::atomic<juce::int64> position { 0 };   // sample position at the start of the current block
    std::atomic<bool> playing { false };
    std::atomic<juce::int64> length { 0 };
    std::atomic<int> soloCount { 0 };
    std::atomic<double> sampleRate { 48000.0 };

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        const auto pos = position.load();
        const double sr = sampleRate.load();
        info.setTimeInSamples (pos);
        info.setTimeInSeconds ((double) pos / sr);
        info.setBpm (120.0);
        info.setTimeSignature (TimeSignature { 4, 4 });
        info.setPpqPosition ((double) pos / sr * 2.0);
        info.setPpqPositionOfLastBarStart (std::floor ((double) pos / sr * 2.0 / 4.0) * 4.0);
        info.setIsPlaying (playing.load());
        info.setIsRecording (false);
        info.setIsLooping (false);
        return info;
    }
};

struct TrackParams
{
    std::atomic<float> gainDb { 0.0f }, pan { 0.0f };
    std::atomic<float> hpfHz { 20.0f }, lowDb { 0.0f }, midDb { 0.0f }, midHz { 1000.0f }, highDb { 0.0f };
    std::atomic<float> compThreshDb { 0.0f }, compRatio { 1.0f };
    std::atomic<bool> mute { false }, solo { false };
    std::atomic<float> peakL { 0.0f }, peakR { 0.0f };   // written by the audio thread, decayed by the UI
};

// Boilerplate for CineMast's built-in processors
class BasicProcessor : public juce::AudioProcessor
{
public:
    using juce::AudioProcessor::AudioProcessor;
    const juce::String getName() const override { return "CineMast"; }
    void releaseResources() override {}
    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    static BusesProperties stereoOut()   { return BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo(), true); }
    static BusesProperties stereoInOut() { return stereoOut().withInput ("In", juce::AudioChannelSet::stereo(), true); }
};

//==============================================================================
// Plays one stem from memory, then applies the channel EQ + compressor.
class TrackSourceProcessor : public BasicProcessor
{
public:
    TrackSourceProcessor (std::shared_ptr<juce::AudioBuffer<float>> d, std::shared_ptr<TrackParams> p, Transport& t)
        : BasicProcessor (stereoOut()), data (std::move (d)), params (std::move (p)), transport (t) {}

    void prepareToPlay (double sampleRate, int maxBlockSize) override
    {
        sr = sampleRate;
        juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) maxBlockSize, 1 };
        for (auto* f : allFilters())
        {
            f->coefficients = new juce::dsp::IIR::Coefficients<float> (1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);
            f->prepare (spec);
        }
        cached = {};
        updateFilters (true);
        comp.prepare ({ sampleRate, (juce::uint32) maxBlockSize, 2 });
        comp.setAttack (10.0f);
        comp.setRelease (120.0f);
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        buffer.clear();
        const int n = buffer.getNumSamples();
        if (transport.playing.load() && data != nullptr)
        {
            const auto start = transport.position.load();
            const auto len = (juce::int64) data->getNumSamples();
            if (start < len && start >= 0)
            {
                const int count = (int) juce::jmin ((juce::int64) n, len - start);
                for (int ch = 0; ch < juce::jmin (2, buffer.getNumChannels()); ++ch)
                    buffer.copyFrom (ch, 0, *data, ch, (int) start, count);
            }
        }

        updateFilters (false);
        for (int ch = 0; ch < juce::jmin (2, buffer.getNumChannels()); ++ch)
        {
            juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers() + ch, 1, 0, (size_t) n);
            juce::dsp::ProcessContextReplacing<float> ctx (block);
            if (cached.hpf > 21.0f) hpf[(size_t) ch].process (ctx);
            if (std::abs (cached.low) > 0.05f)  low[(size_t) ch].process (ctx);
            if (std::abs (cached.mid) > 0.05f)  mid[(size_t) ch].process (ctx);
            if (std::abs (cached.high) > 0.05f) high[(size_t) ch].process (ctx);
        }

        const float ratio = params->compRatio.load();
        if (ratio > 1.01f)
        {
            comp.setThreshold (params->compThreshDb.load());
            comp.setRatio (ratio);
            juce::dsp::AudioBlock<float> block (buffer);
            comp.process (juce::dsp::ProcessContextReplacing<float> (block));
        }
    }

private:
    std::shared_ptr<juce::AudioBuffer<float>> data;
    std::shared_ptr<TrackParams> params;
    Transport& transport;
    double sr = 48000.0;
    std::array<juce::dsp::IIR::Filter<float>, 2> hpf, low, mid, high;
    juce::dsp::Compressor<float> comp;
    struct Cache { float hpf = -1, low = -100, mid = -100, midHz = -1, high = -100; } cached;

    std::vector<juce::dsp::IIR::Filter<float>*> allFilters()
    {
        return { &hpf[0], &hpf[1], &low[0], &low[1], &mid[0], &mid[1], &high[0], &high[1] };
    }

    void updateFilters (bool force)
    {
        using AC = juce::dsp::IIR::ArrayCoefficients<float>;
        const float h = params->hpfHz.load(), l = params->lowDb.load(), m = params->midDb.load(),
                    mh = params->midHz.load(), hi = params->highDb.load();
        if (force || h != cached.hpf)
        {
            auto c = AC::makeHighPass (sr, juce::jlimit (20.0f, 2000.0f, h), 0.707f);
            *hpf[0].coefficients = c; *hpf[1].coefficients = c; cached.hpf = h;
        }
        if (force || l != cached.low)
        {
            auto c = AC::makeLowShelf (sr, 110.0f, 0.707f, juce::Decibels::decibelsToGain (l));
            *low[0].coefficients = c; *low[1].coefficients = c; cached.low = l;
        }
        if (force || m != cached.mid || mh != cached.midHz)
        {
            auto c = AC::makePeakFilter (sr, juce::jlimit (100.0f, 10000.0f, mh), 0.8f, juce::Decibels::decibelsToGain (m));
            *mid[0].coefficients = c; *mid[1].coefficients = c; cached.mid = m; cached.midHz = mh;
        }
        if (force || hi != cached.high)
        {
            auto c = AC::makeHighShelf (sr, 9000.0f, 0.707f, juce::Decibels::decibelsToGain (hi));
            *high[0].coefficients = c; *high[1].coefficients = c; cached.high = hi;
        }
    }
};

//==============================================================================
// End of a channel strip: fader, balance, mute/solo and metering (after the inserts).
class TrackOutProcessor : public BasicProcessor
{
public:
    TrackOutProcessor (std::shared_ptr<TrackParams> p, Transport& t)
        : BasicProcessor (stereoInOut()), params (std::move (p)), transport (t) {}

    void prepareToPlay (double sampleRate, int) override
    {
        gainL.reset (sampleRate, 0.03); gainR.reset (sampleRate, 0.03);
        gainL.setCurrentAndTargetValue (targetL()); gainR.setCurrentAndTargetValue (targetR());
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        gainL.setTargetValue (targetL());
        gainR.setTargetValue (targetR());
        const int n = buffer.getNumSamples();
        if (buffer.getNumChannels() < 2) return;
        auto* l = buffer.getWritePointer (0);
        auto* r = buffer.getWritePointer (1);
        float pl = 0, pr = 0;
        for (int i = 0; i < n; ++i)
        {
            l[i] *= gainL.getNextValue();
            r[i] *= gainR.getNextValue();
            pl = juce::jmax (pl, std::abs (l[i]));
            pr = juce::jmax (pr, std::abs (r[i]));
        }
        if (pl > params->peakL.load()) params->peakL = pl;
        if (pr > params->peakR.load()) params->peakR = pr;
    }

private:
    std::shared_ptr<TrackParams> params;
    Transport& transport;
    juce::SmoothedValue<float> gainL, gainR;

    bool audible() const
    {
        if (params->mute.load()) return false;
        return transport.soloCount.load() == 0 || params->solo.load();
    }
    float base() const { return audible() ? juce::Decibels::decibelsToGain (params->gainDb.load(), -60.0f) : 0.0f; }
    float targetL() const { const float p = params->pan.load(); return base() * (p > 0 ? 1.0f - p : 1.0f); }
    float targetR() const { const float p = params->pan.load(); return base() * (p < 0 ? 1.0f + p : 1.0f); }
};

//==============================================================================
class MasterInProcessor : public BasicProcessor
{
public:
    MasterInProcessor() : BasicProcessor (stereoInOut()) {}
    std::atomic<float> gainDb { 0.0f };

    void prepareToPlay (double sampleRate, int) override
    {
        gain.reset (sampleRate, 0.03);
        gain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (gainDb.load(), -60.0f));
    }
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        gain.setTargetValue (juce::Decibels::decibelsToGain (gainDb.load(), -60.0f));
        if (! gain.isSmoothing() && std::abs (gain.getTargetValue() - 1.0f) < 1.0e-6f) return;
        gain.applyGain (buffer, buffer.getNumSamples());
    }
private:
    juce::SmoothedValue<float> gain;
};

//==============================================================================
// Look-ahead brickwall limiter: drive pushes level in, ceiling caps the peaks.
class LimiterProcessor : public BasicProcessor
{
public:
    LimiterProcessor() : BasicProcessor (stereoInOut()) {}
    std::atomic<bool> enabled { true };
    std::atomic<float> driveDb { 0.0f }, ceilingDb { -1.2f };
    std::atomic<float> gainReductionDb { 0.0f };

    void prepareToPlay (double sampleRate, int) override
    {
        look = juce::jmax (8, (int) std::round (sampleRate * 0.002));   // 2 ms look-ahead
        delay.setSize (2, look + 1); delay.clear();
        reqRing.assign ((size_t) look + 1, 1.0f);
        boxRing.assign ((size_t) look, 1.0f);
        boxSum = (double) look; relEnv = 1.0f; idx = 0; boxIdx = 0;
        releaseCoef = (float) std::exp (-1.0 / (0.08 * sampleRate));
        setLatencySamples (look);
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        if (buffer.getNumChannels() < 2) return;
        const bool on = enabled.load();
        const float drive = on ? juce::Decibels::decibelsToGain (driveDb.load()) : 1.0f;
        const float ceil = juce::Decibels::decibelsToGain (ceilingDb.load());
        auto* L = buffer.getWritePointer (0);
        auto* R = buffer.getWritePointer (1);
        auto* dL = delay.getWritePointer (0);
        auto* dR = delay.getWritePointer (1);
        const int ring = look + 1;
        float maxGr = 1.0f;

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float inL = L[i] * drive, inR = R[i] * drive;
            const float peak = juce::jmax (std::abs (inL), std::abs (inR));
            reqRing[(size_t) idx] = (on && peak > ceil) ? ceil / peak : 1.0f;

            float minHold = 1.0f;
            for (float v : reqRing) minHold = juce::jmin (minHold, v);
            relEnv = minHold < relEnv ? minHold : minHold + (relEnv - minHold) * releaseCoef;

            boxSum += relEnv - boxRing[(size_t) boxIdx];
            boxRing[(size_t) boxIdx] = relEnv;
            boxIdx = (boxIdx + 1) % look;
            const float g = (float) (boxSum / look);

            // write input, read the sample from `look` samples ago
            dL[idx] = inL; dR[idx] = inR;
            const int readIdx = (idx + 1) % ring;
            L[i] = dL[readIdx] * g;
            R[i] = dR[readIdx] * g;
            if (on) { L[i] = juce::jlimit (-ceil, ceil, L[i]); R[i] = juce::jlimit (-ceil, ceil, R[i]); }
            idx = readIdx;
            maxGr = juce::jmin (maxGr, g);
        }
        gainReductionDb = juce::Decibels::gainToDecibels (maxGr);
    }

private:
    int look = 96, idx = 0, boxIdx = 0;
    juce::AudioBuffer<float> delay;
    std::vector<float> reqRing, boxRing;
    double boxSum = 0.0;
    float relEnv = 1.0f, releaseCoef = 0.999f;
};

//==============================================================================
class MeterProcessor : public BasicProcessor
{
public:
    MeterProcessor() : BasicProcessor (stereoInOut()) {}
    LoudnessMeter loudness;
    std::atomic<float> peakL { 0.0f }, peakR { 0.0f };
    std::atomic<bool> resetRequested { false };

    void prepareToPlay (double sampleRate, int maxBlockSize) override { loudness.prepare (sampleRate, juce::jmax (maxBlockSize, 4096)); }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        if (resetRequested.exchange (false)) loudness.reset();
        if (buffer.getNumChannels() < 2) return;
        const int n = buffer.getNumSamples();
        loudness.process (buffer, 0, n);
        const float l = buffer.getMagnitude (0, 0, n), r = buffer.getMagnitude (1, 0, n);
        if (l > peakL.load()) peakL = l;
        if (r > peakR.load()) peakR = r;
    }
};
