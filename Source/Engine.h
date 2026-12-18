#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Processors.h"

// The audio engine: stems -> channel strips -> inserts -> master bus -> limiter -> meter -> output.
class Engine : private juce::AudioIODeviceCallback
{
public:
    using NodeID = juce::AudioProcessorGraph::NodeID;
    static constexpr double projectRate = 48000.0;   // Apple Music / Atmos delivery rate
    static constexpr int numSlots = 3;

    struct Slot { NodeID id {}; bool used = false; };

    struct Track
    {
        juce::String name;
        juce::File file;
        std::shared_ptr<juce::AudioBuffer<float>> data;
        std::shared_ptr<TrackParams> params;
        NodeID sourceId, outId;
        std::array<Slot, numSlots> slots {};
    };

    struct LoadedStem { juce::String name; juce::File file; std::shared_ptr<juce::AudioBuffer<float>> data; };

    Engine();
    ~Engine() override;

    juce::AudioDeviceManager deviceManager;
    juce::AudioPluginFormatManager pluginFormats;
    juce::KnownPluginList knownPlugins;
    juce::AudioFormatManager audioFormats;
    Transport transport;

    void initialiseAudio (const juce::XmlElement* savedState);

    // Song / tracks
    static juce::Array<juce::File> findStemFiles (const juce::File& songFolder);
    static std::shared_ptr<juce::AudioBuffer<float>> decodeStem (juce::AudioFormatManager&, const juce::File&, juce::String& error);
    void setSong (const juce::File& folder, std::vector<LoadedStem> stems);
    void clearTracks();
    std::vector<Track>& getTracks() { return tracks; }
    juce::File getSongFolder() const { return songFolder; }
    juce::String getSongName() const { return songFolder.getFileName(); }
    juce::int64 getSongLength() const { return transport.length.load(); }
    double tailSeconds = 2.0;

    // Inserts (track index, or -1 for the master bus)
    bool setInsert (int track, int slot, const juce::PluginDescription& desc, juce::String& error);
    void removeInsert (int track, int slot);
    juce::AudioProcessorGraph::Node::Ptr getInsertNode (int track, int slot);
    void setInsertBypassed (int track, int slot, bool bypassed);

    // Master
    MasterInProcessor& masterIn() { return *masterInProc; }
    LimiterProcessor& limiter() { return *limiterProc; }
    MeterProcessor& meter() { return *meterProc; }

    // Transport
    void play();
    void stop();
    void seek (juce::int64 samplePos);
    void updateSoloCount();
    double getDeviceSampleRate() const;

    // Offline rendering at 48 kHz (call from a background thread after suspendAudio())
    void suspendAudio();
    void resumeAudio();
    bool renderOffline (juce::AudioBuffer<float>& out, const std::function<bool (double)>& progress);

    // Sessions
    std::unique_ptr<juce::XmlElement> createSessionXml();
    void applySessionXml (const juce::XmlElement& xml, juce::StringArray& problems);

private:
    std::unique_ptr<juce::AudioProcessorGraph> graph;
    std::vector<Track> tracks;
    std::array<Slot, numSlots> masterSlots {};
    NodeID masterInId, limiterId, meterId, outputId;
    MasterInProcessor* masterInProc = nullptr;
    LimiterProcessor* limiterProc = nullptr;
    MeterProcessor* meterProc = nullptr;
    juce::File songFolder;

    juce::AudioBuffer<float> scratch;
    juce::MidiBuffer midi;
    bool audioSuspended = false;

    Slot& slotRef (int track, int slot);
    void connect (NodeID from, NodeID to);
    void rebuildConnections();
    double currentRate() const;
    int currentBlock() const;
    static void configureStereo (juce::AudioProcessor& p);

    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int,
                                           const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Engine)
};
