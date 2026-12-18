#pragma once
#include <juce_audio_formats/juce_audio_formats.h>

// Reads a WAV / BWF / RF64 / BW64 header and reports what's inside,
// including whether ADM metadata (axml + chna chunks) is present.
struct WavInfo
{
    bool ok = false;
    juce::String container, error;
    int channels = 0, bits = 0, formatTag = 0;
    double sampleRate = 0;
    juce::int64 frames = 0;
    bool hasAxml = false, hasChna = false, hasBext = false;

    bool isAdm() const { return hasAxml && hasChna; }
    double seconds() const { return sampleRate > 0 ? (double) frames / sampleRate : 0.0; }

    static WavInfo read (const juce::File& f)
    {
        WavInfo info;
        juce::FileInputStream in (f);
        if (! in.openedOk()) { info.error = "Couldn't open the file."; return info; }

        char id[5] = {};
        in.read (id, 4);
        info.container = juce::String (id, 4);
        if (info.container != "RIFF" && info.container != "RF64" && info.container != "BW64")
        {
            info.error = "Not a WAV file.";
            return info;
        }
        in.readInt();          // riff size (0xFFFFFFFF for RF64)
        in.read (id, 4);       // WAVE
        if (juce::String (id, 4) != "WAVE") { info.error = "Not a WAVE file."; return info; }

        juce::int64 ds64DataSize = -1, dataSize = -1;
        while (! in.isExhausted())
        {
            if (in.read (id, 4) != 4) break;
            const juce::String chunk (id, 4);
            juce::int64 size = (juce::uint32) in.readInt();
            const auto start = in.getPosition();

            if (chunk == "ds64")
            {
                in.readInt64();                    // riff size
                ds64DataSize = in.readInt64();     // data size
            }
            else if (chunk == "fmt ")
            {
                info.formatTag = (juce::uint16) in.readShort();
                info.channels = (juce::uint16) in.readShort();
                info.sampleRate = (double) (juce::uint32) in.readInt();
                in.readInt();   // byte rate
                in.readShort(); // block align
                info.bits = (juce::uint16) in.readShort();
            }
            else if (chunk == "data")
            {
                dataSize = (size == 0xFFFFFFFFLL && ds64DataSize >= 0) ? ds64DataSize : size;
                size = dataSize;
            }
            else if (chunk == "axml") info.hasAxml = true;
            else if (chunk == "chna") info.hasChna = true;
            else if (chunk == "bext") info.hasBext = true;

            if (! in.setPosition (start + size + (size & 1))) break;
        }

        if (info.channels <= 0 || info.bits <= 0 || dataSize < 0)
        {
            info.error = "The file is missing its format or audio data.";
            return info;
        }
        info.frames = dataSize / (info.channels * (info.bits / 8));
        info.ok = true;
        return info;
    }
};
