#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>

// ITU-R BS.1770-4 loudness meter: momentary (400 ms), short-term (3 s), gated integrated,
// plus 4x-oversampled true peak. Allocation-free after prepare(), so it is safe on the audio thread.
class LoudnessMeter
{
public:
    std::atomic<float> momentary { -100.0f }, shortTerm { -100.0f }, integrated { -100.0f };
    std::atomic<float> truePeakDb { -100.0f }, samplePeakDb { -100.0f };

    void prepare (double sampleRate, int maxBlockSize)
    {
        sr = sampleRate;
        maxBlock = juce::jmax (64, maxBlockSize);
        computeKWeighting();
        subblockLength = (int) std::round (sr * 0.1);
        oversampler = std::make_unique<juce::dsp::Oversampling<float>> (
            2, 2, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, false);
        oversampler->initProcessing ((size_t) maxBlock);
        tpScratch.setSize (2, maxBlock);
        reset();
    }

    void reset()
    {
        for (auto& st : state) st = {};
        accum = 0.0; accumCount = 0;
        ring.fill (0.0); ringPos = 0; ringFilled = 0;
        histCount.fill (0); histPower.fill (0.0);
        momentary = shortTerm = integrated = -100.0f;
        truePeak = 0.0f; samplePeak = 0.0f;
        truePeakDb = samplePeakDb = -100.0f;
        if (oversampler) oversampler->reset();
    }

    // Process a stereo (or mono) block. Channels beyond 2 are ignored.
    void process (const juce::AudioBuffer<float>& buffer, int startSample, int numSamples)
    {
        const int numCh = juce::jmin (2, buffer.getNumChannels());
        if (numCh == 0 || subblockLength <= 0) return;

        for (int done = 0; done < numSamples; )
        {
            const int n = juce::jmin (maxBlock, numSamples - done);
            processTruePeak (buffer, startSample + done, n, numCh);

            for (int i = 0; i < n; ++i)
            {
                double sum = 0.0;
                for (int ch = 0; ch < numCh; ++ch)
                {
                    const float x = buffer.getSample (ch, startSample + done + i);
                    samplePeak = juce::jmax (samplePeak, std::abs (x));
                    const double y = kFilter (ch, (double) x);
                    sum += y * y;
                }
                if (numCh == 1) sum *= 2.0; // a mono file plays from both speakers

                accum += sum;
                if (++accumCount >= subblockLength)
                    finishSubblock();
            }
            done += n;
        }
        samplePeakDb = gainToDb (samplePeak);
        truePeakDb = gainToDb (juce::jmax (truePeak, samplePeak));
    }

    static float gainToDb (float g) { return g > 1.0e-6f ? 20.0f * std::log10 (g) : -120.0f; }

    struct Result { float integratedLufs, truePeakDb, samplePeakDb, maxShortTerm; };

    // Measure a whole rendered buffer offline.
    static Result measure (const juce::AudioBuffer<float>& buffer, double sampleRate)
    {
        LoudnessMeter m;
        m.prepare (sampleRate, 4096);
        float maxST = -100.0f;
        for (int pos = 0; pos < buffer.getNumSamples(); pos += 4096)
        {
            const int n = juce::jmin (4096, buffer.getNumSamples() - pos);
            m.process (buffer, pos, n);
            maxST = juce::jmax (maxST, m.shortTerm.load());
        }
        return { m.integrated.load(), m.truePeakDb.load(), m.samplePeakDb.load(), maxST };
    }

private:
    struct Biquad { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
    struct ChState { double z1a = 0, z2a = 0, z1b = 0, z2b = 0; };

    double sr = 48000.0;
    int maxBlock = 512, subblockLength = 4800;
    Biquad shelf, highpass;
    std::array<ChState, 2> state {};
    double accum = 0.0; int accumCount = 0;
    std::array<double, 30> ring {}; int ringPos = 0, ringFilled = 0;

    static constexpr int numBins = 800; // -70 .. +10 LUFS in 0.1 LU steps
    std::array<juce::int64, numBins> histCount {};
    std::array<double, numBins> histPower {};

    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    juce::AudioBuffer<float> tpScratch;
    float truePeak = 0.0f, samplePeak = 0.0f;

    void computeKWeighting()
    {
        // Pre-filter (high shelf) and RLB high-pass, derived for any sample rate
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (juce::MathConstants<double>::pi * f0 / sr);
            const double Vh = std::pow (10.0, G / 20.0);
            const double Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            shelf.b0 = (Vh + Vb * K / Q + K * K) / a0;
            shelf.b1 = 2.0 * (K * K - Vh) / a0;
            shelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
            shelf.a1 = 2.0 * (K * K - 1.0) / a0;
            shelf.a2 = (1.0 - K / Q + K * K) / a0;
        }
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (juce::MathConstants<double>::pi * f0 / sr);
            const double a0 = 1.0 + K / Q + K * K;
            highpass.b0 = 1.0; highpass.b1 = -2.0; highpass.b2 = 1.0;
            highpass.a1 = 2.0 * (K * K - 1.0) / a0;
            highpass.a2 = (1.0 - K / Q + K * K) / a0;
        }
    }

    double kFilter (int ch, double x)
    {
        auto& s = state[(size_t) ch];
        // transposed direct form II
        double y1 = shelf.b0 * x + s.z1a;
        s.z1a = shelf.b1 * x - shelf.a1 * y1 + s.z2a;
        s.z2a = shelf.b2 * x - shelf.a2 * y1;
        double y2 = highpass.b0 * y1 + s.z1b;
        s.z1b = highpass.b1 * y1 - highpass.a1 * y2 + s.z2b;
        s.z2b = highpass.b2 * y1 - highpass.a2 * y2;
        return y2;
    }

    static float powerToLufs (double p) { return p > 1.0e-12 ? (float) (-0.691 + 10.0 * std::log10 (p)) : -100.0f; }

    double meanOfLast (int count) const
    {
        double s = 0.0;
        for (int i = 1; i <= count; ++i)
            s += ring[(size_t) ((ringPos - i + 30) % 30)];
        return s / count;
    }

    void finishSubblock()
    {
        ring[(size_t) ringPos] = accum / (double) subblockLength;
        ringPos = (ringPos + 1) % 30;
        ringFilled = juce::jmin (30, ringFilled + 1);
        accum = 0.0; accumCount = 0;

        if (ringFilled >= 4)
        {
            const double blockPower = meanOfLast (4); // 400 ms gating block, 75% overlap
            momentary = powerToLufs (blockPower);
            const float l = momentary.load();
            if (l >= -70.0f)
            {
                const int bin = juce::jlimit (0, numBins - 1, (int) ((l + 70.0f) * 10.0f));
                histCount[(size_t) bin]++;
                histPower[(size_t) bin] += blockPower;
            }
            updateIntegrated();
        }
        if (ringFilled >= 30)
            shortTerm = powerToLufs (meanOfLast (30));
    }

    void updateIntegrated()
    {
        juce::int64 n = 0; double p = 0.0;
        for (int b = 0; b < numBins; ++b) { n += histCount[(size_t) b]; p += histPower[(size_t) b]; }
        if (n == 0) { integrated = -100.0f; return; }
        const float relGate = powerToLufs (p / (double) n) - 10.0f;
        const int firstBin = juce::jlimit (0, numBins, (int) std::ceil ((relGate + 70.0f) * 10.0f));
        juce::int64 n2 = 0; double p2 = 0.0;
        for (int b = firstBin; b < numBins; ++b) { n2 += histCount[(size_t) b]; p2 += histPower[(size_t) b]; }
        integrated = n2 > 0 ? powerToLufs (p2 / (double) n2) : -100.0f;
    }

    void processTruePeak (const juce::AudioBuffer<float>& buffer, int start, int n, int numCh)
    {
        if (tpScratch.getNumSamples() < maxBlock)
            tpScratch.setSize (2, maxBlock, false, false, true); // only happens before the first block
        for (int ch = 0; ch < 2; ++ch)
            tpScratch.copyFrom (ch, 0, buffer, juce::jmin (ch, numCh - 1), start, n);

        juce::dsp::AudioBlock<float> block (tpScratch.getArrayOfWritePointers(), 2, 0, (size_t) n);
        auto up = oversampler->processSamplesUp (block);
        for (size_t ch = 0; ch < up.getNumChannels(); ++ch)
        {
            auto* d = up.getChannelPointer (ch);
            for (size_t i = 0; i < up.getNumSamples(); ++i)
                truePeak = juce::jmax (truePeak, std::abs (d[i]));
        }
    }
};
