#include "Engine.h"

using namespace juce;
using UpdateKind = AudioProcessorGraph::UpdateKind;

Engine::Engine()
{
    pluginFormats.addDefaultFormats();
    audioFormats.registerBasicFormats();

    graph = std::make_unique<AudioProcessorGraph>();
    graph->setPlayHead (&transport);
    graph->setPlayConfigDetails (0, 2, projectRate, 512);   // the output node needs to know it has 2 channels

    outputId = graph->addNode (std::make_unique<AudioProcessorGraph::AudioGraphIOProcessor> (
                                   AudioProcessorGraph::AudioGraphIOProcessor::audioOutputNode), std::nullopt, UpdateKind::none)->nodeID;

    auto mi = std::make_unique<MasterInProcessor>();  masterInProc = mi.get();
    auto li = std::make_unique<LimiterProcessor>();   limiterProc = li.get();
    auto me = std::make_unique<MeterProcessor>();     meterProc = me.get();
    masterInId = graph->addNode (std::move (mi), std::nullopt, UpdateKind::none)->nodeID;
    limiterId  = graph->addNode (std::move (li), std::nullopt, UpdateKind::none)->nodeID;
    meterId    = graph->addNode (std::move (me), std::nullopt, UpdateKind::none)->nodeID;
    rebuildConnections();
}

Engine::~Engine()
{
    deviceManager.removeAudioCallback (this);
    graph = nullptr;
}

void Engine::initialiseAudio (const XmlElement* savedState)
{
    AudioDeviceManager::AudioDeviceSetup preferred;
    preferred.sampleRate = projectRate;
    preferred.bufferSize = 512;
    deviceManager.initialise (0, 2, savedState, true, {}, &preferred);

    // Ask for 48 kHz even when a saved device state exists
    auto setup = deviceManager.getAudioDeviceSetup();
    if (setup.sampleRate != projectRate)
    {
        setup.sampleRate = projectRate;
        deviceManager.setAudioDeviceSetup (setup, true);
    }
    deviceManager.addAudioCallback (this);
}

double Engine::getDeviceSampleRate() const
{
    if (auto* d = deviceManager.getCurrentAudioDevice()) return d->getCurrentSampleRate();
    return 0.0;
}

double Engine::currentRate() const { auto r = getDeviceSampleRate(); return r > 0 ? r : projectRate; }
int Engine::currentBlock() const
{
    if (auto* d = deviceManager.getCurrentAudioDevice()) return d->getCurrentBufferSizeSamples();
    return 512;
}

//==============================================================================
Array<File> Engine::findStemFiles (const File& songFolder)
{
    Array<File> files = songFolder.findChildFiles (File::findFiles, false, "*.wav;*.aif;*.aiff;*.flac");
    files.sort();
    return files;
}

std::shared_ptr<AudioBuffer<float>> Engine::decodeStem (AudioFormatManager& fm, const File& f, String& error)
{
    std::unique_ptr<AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr) { error = "Can't read " + f.getFileName(); return nullptr; }

    const int len = (int) reader->lengthInSamples;
    AudioBuffer<float> raw ((int) jmax (1u, reader->numChannels), len);
    reader->read (&raw, 0, len, 0, true, true);

    const int srcCh = raw.getNumChannels();
    auto out = std::make_shared<AudioBuffer<float>>();

    if (std::abs (reader->sampleRate - projectRate) < 0.5)
    {
        out->setSize (2, len);
        for (int ch = 0; ch < 2; ++ch) out->copyFrom (ch, 0, raw, jmin (ch, srcCh - 1), 0, len);
    }
    else
    {
        // High-quality sample-rate conversion to 48 kHz
        const double ratio = reader->sampleRate / projectRate;
        const int outLen = (int) std::ceil (len / ratio);
        out->setSize (2, outLen);
        out->clear();
        for (int ch = 0; ch < 2; ++ch)
        {
            WindowedSincInterpolator interp;
            interp.process (ratio, raw.getReadPointer (jmin (ch, srcCh - 1)), out->getWritePointer (ch), outLen, len, 0);
        }
    }
    return out;
}

void Engine::clearTracks()
{
    stop();
    for (auto& t : tracks)
    {
        graph->removeNode (t.sourceId, UpdateKind::none);
        graph->removeNode (t.outId, UpdateKind::none);
        for (auto& s : t.slots) if (s.used) graph->removeNode (s.id, UpdateKind::none);
    }
    tracks.clear();
    transport.length = 0;
    transport.position = 0;
    updateSoloCount();
    rebuildConnections();
}

void Engine::setSong (const File& folder, std::vector<LoadedStem> stems)
{
    clearTracks();
    songFolder = folder;
    int64 longest = 0;

    for (auto& s : stems)
    {
        Track t;
        t.name = s.name;
        t.file = s.file;
        t.data = s.data;
        t.params = std::make_shared<TrackParams>();
        t.sourceId = graph->addNode (std::make_unique<TrackSourceProcessor> (t.data, t.params, transport), std::nullopt, UpdateKind::none)->nodeID;
        t.outId    = graph->addNode (std::make_unique<TrackOutProcessor> (t.params, transport), std::nullopt, UpdateKind::none)->nodeID;
        longest = jmax (longest, (int64) t.data->getNumSamples());
        tracks.push_back (std::move (t));
    }
    transport.length = longest > 0 ? longest + (int64) (tailSeconds * projectRate) : 0;
    rebuildConnections();
    meter().resetRequested = true;
}

//==============================================================================
Engine::Slot& Engine::slotRef (int track, int slot)
{
    if (track < 0) return masterSlots[(size_t) slot];
    return tracks[(size_t) track].slots[(size_t) slot];
}

void Engine::configureStereo (AudioProcessor& p)
{
    auto layout = p.getBusesLayout();
    if (layout.inputBuses.size() > 0)  layout.inputBuses.getReference (0)  = AudioChannelSet::stereo();
    if (layout.outputBuses.size() > 0) layout.outputBuses.getReference (0) = AudioChannelSet::stereo();
    if (p.checkBusesLayoutSupported (layout))
        p.setBusesLayout (layout);
}

bool Engine::setInsert (int track, int slot, const PluginDescription& desc, String& error)
{
    auto instance = pluginFormats.createPluginInstance (desc, currentRate(), currentBlock(), error);
    if (instance == nullptr) { if (error.isEmpty()) error = "The plug-in failed to load."; return false; }
    configureStereo (*instance);

    auto& s = slotRef (track, slot);
    if (s.used) graph->removeNode (s.id, UpdateKind::none);
    auto node = graph->addNode (std::move (instance), std::nullopt, UpdateKind::none);
    if (node == nullptr) { s.used = false; error = "Couldn't add the plug-in."; rebuildConnections(); return false; }
    s.id = node->nodeID;
    s.used = true;
    rebuildConnections();
    return true;
}

void Engine::removeInsert (int track, int slot)
{
    auto& s = slotRef (track, slot);
    if (! s.used) return;
    graph->removeNode (s.id, UpdateKind::none);
    s = {};
    rebuildConnections();
}

AudioProcessorGraph::Node::Ptr Engine::getInsertNode (int track, int slot)
{
    auto& s = slotRef (track, slot);
    return s.used ? graph->getNodeForId (s.id) : nullptr;
}

void Engine::setInsertBypassed (int track, int slot, bool bypassed)
{
    if (auto n = getInsertNode (track, slot)) n->setBypassed (bypassed);
}

void Engine::connect (NodeID from, NodeID to)
{
    auto src = graph->getNodeForId (from), dst = graph->getNodeForId (to);
    if (src == nullptr || dst == nullptr) return;
    const int outs = src->getProcessor()->getMainBusNumOutputChannels();
    const int ins  = (to == outputId) ? 2 : dst->getProcessor()->getMainBusNumInputChannels();
    if (outs <= 0) return;
    for (int ch = 0; ch < jmin (2, ins); ++ch)
        graph->addConnection ({ { from, jmin (ch, outs - 1) }, { to, ch } }, UpdateKind::none);
}

void Engine::rebuildConnections()
{
    for (auto& c : graph->getConnections())
        graph->removeConnection (c, UpdateKind::none);

    for (auto& t : tracks)
    {
        NodeID prev = t.sourceId;
        for (auto& s : t.slots) if (s.used) { connect (prev, s.id); prev = s.id; }
        connect (prev, t.outId);
        connect (t.outId, masterInId);
    }
    NodeID prev = masterInId;
    for (auto& s : masterSlots) if (s.used) { connect (prev, s.id); prev = s.id; }
    connect (prev, limiterId);
    connect (limiterId, meterId);
    connect (meterId, outputId);
    graph->rebuild();
}

//==============================================================================
void Engine::play()
{
    if (transport.length.load() <= 0) return;
    if (transport.position.load() >= transport.length.load()) transport.position = 0;
    if (transport.position.load() == 0) meter().resetRequested = true;
    transport.playing = true;
}

void Engine::stop() { transport.playing = false; }

void Engine::seek (int64 pos) { transport.position = jlimit ((int64) 0, jmax ((int64) 0, transport.length.load()), pos); }

void Engine::updateSoloCount()
{
    int n = 0;
    for (auto& t : tracks) if (t.params->solo.load()) ++n;
    transport.soloCount = n;
}

void Engine::audioDeviceAboutToStart (AudioIODevice* device)
{
    const double sr = device->getCurrentSampleRate();
    const int bs = device->getCurrentBufferSizeSamples();
    transport.sampleRate = sr;
    scratch.setSize (2, jmax (bs, 4096));
    midi.ensureSize (1024);
    graph->setPlayConfigDetails (0, 2, sr, bs);
    graph->prepareToPlay (sr, bs);
}

void Engine::audioDeviceStopped() { graph->releaseResources(); }

void Engine::audioDeviceIOCallbackWithContext (const float* const*, int, float* const* outputs, int numOutputs,
                                               int numSamples, const AudioIODeviceCallbackContext&)
{
    if (numSamples > scratch.getNumSamples())
    {
        for (int ch = 0; ch < numOutputs; ++ch) if (outputs[ch] != nullptr) FloatVectorOperations::clear (outputs[ch], numSamples);
        return;
    }

    AudioBuffer<float> block (scratch.getArrayOfWritePointers(), 2, numSamples);
    block.clear();
    midi.clear();
    graph->processBlock (block, midi);

    for (int ch = 0; ch < numOutputs; ++ch)
        if (outputs[ch] != nullptr)
        {
            if (ch < 2) FloatVectorOperations::copy (outputs[ch], block.getReadPointer (ch), numSamples);
            else        FloatVectorOperations::clear (outputs[ch], numSamples);
        }

    if (transport.playing.load())
    {
        const auto next = transport.position.load() + numSamples;
        transport.position = next;
        if (next >= transport.length.load()) transport.playing = false;
    }
}

//==============================================================================
void Engine::suspendAudio()
{
    if (audioSuspended) return;
    stop();
    deviceManager.removeAudioCallback (this);
    audioSuspended = true;
}

void Engine::resumeAudio()
{
    if (! audioSuspended) return;
    audioSuspended = false;
    transport.playing = false;
    transport.position = 0;
    meter().resetRequested = true;
    deviceManager.addAudioCallback (this);
}

bool Engine::renderOffline (AudioBuffer<float>& out, const std::function<bool (double)>& progress)
{
    const int bs = 512;
    const int64 length = transport.length.load();
    if (length <= 0) return false;

    graph->releaseResources();
    graph->setNonRealtime (true);
    transport.sampleRate = projectRate;
    graph->setPlayConfigDetails (0, 2, projectRate, bs);
    graph->prepareToPlay (projectRate, bs);

    AudioBuffer<float> block (2, bs);
    MidiBuffer m;

    // In non-realtime mode this waits until the graph has been rebuilt for 48 kHz,
    // so the latency figure below is current.
    transport.playing = false;
    transport.position = 0;
    block.clear();
    graph->processBlock (block, m);
    graph->reset();

    const int64 latency = graph->getLatencySamples();
    const int64 total = length + latency;
    out.setSize (2, (int) length);
    out.clear();
    transport.playing = true;
    bool ok = true;

    for (int64 pos = 0; pos < total; pos += bs)
    {
        const int n = (int) jmin ((int64) bs, total - pos);
        block.setSize (2, n, false, false, true);
        block.clear();
        m.clear();
        transport.position = pos;
        graph->processBlock (block, m);

        // drop the first `latency` samples so the render lines up with the stems
        for (int i = 0; i < n; ++i)
        {
            const int64 o = pos + i - latency;
            if (o >= 0 && o < length)
                for (int ch = 0; ch < 2; ++ch) out.setSample (ch, (int) o, block.getSample (ch, i));
        }
        if (((pos / bs) & 63) == 0 && ! progress ((double) pos / (double) total)) { ok = false; break; }
    }

    transport.playing = false;
    transport.position = 0;
    graph->setNonRealtime (false);
    graph->releaseResources();
    return ok;
}

//==============================================================================
std::unique_ptr<XmlElement> Engine::createSessionXml()
{
    auto xml = std::make_unique<XmlElement> ("CineMastSession");
    xml->setAttribute ("version", 1);
    xml->setAttribute ("songFolder", songFolder.getFullPathName());

    auto addSlots = [this] (XmlElement& parent, int track)
    {
        for (int s = 0; s < numSlots; ++s)
        {
            auto node = getInsertNode (track, s);
            if (node == nullptr) continue;
            auto* inst = dynamic_cast<AudioPluginInstance*> (node->getProcessor());
            if (inst == nullptr) continue;
            auto* p = parent.createNewChildElement ("Insert");
            p->setAttribute ("slot", s);
            p->setAttribute ("bypassed", node->isBypassed());
            p->addChildElement (inst->getPluginDescription().createXml().release());
            MemoryBlock state;
            inst->getStateInformation (state);
            p->createNewChildElement ("State")->addTextElement (state.toBase64Encoding());
        }
    };

    for (int i = 0; i < (int) tracks.size(); ++i)
    {
        auto& t = tracks[(size_t) i];
        auto* e = xml->createNewChildElement ("Track");
        e->setAttribute ("file", t.file.getFileName());
        e->setAttribute ("gainDb", t.params->gainDb.load());
        e->setAttribute ("pan", t.params->pan.load());
        e->setAttribute ("mute", t.params->mute.load());
        e->setAttribute ("solo", t.params->solo.load());
        e->setAttribute ("hpfHz", t.params->hpfHz.load());
        e->setAttribute ("lowDb", t.params->lowDb.load());
        e->setAttribute ("midDb", t.params->midDb.load());
        e->setAttribute ("midHz", t.params->midHz.load());
        e->setAttribute ("highDb", t.params->highDb.load());
        e->setAttribute ("compThreshDb", t.params->compThreshDb.load());
        e->setAttribute ("compRatio", t.params->compRatio.load());
        addSlots (*e, i);
    }

    auto* m = xml->createNewChildElement ("Master");
    m->setAttribute ("gainDb", masterIn().gainDb.load());
    m->setAttribute ("limiter", limiter().enabled.load());
    m->setAttribute ("driveDb", limiter().driveDb.load());
    m->setAttribute ("ceilingDb", limiter().ceilingDb.load());
    addSlots (*m, -1);
    return xml;
}

void Engine::applySessionXml (const XmlElement& xml, StringArray& problems)
{
    auto loadSlots = [this, &problems] (const XmlElement& parent, int track)
    {
        for (auto* ins : parent.getChildWithTagNameIterator ("Insert"))
        {
            const int s = ins->getIntAttribute ("slot");
            if (s < 0 || s >= numSlots) continue;
            PluginDescription desc;
            if (auto* d = ins->getChildByName ("PLUGIN")) desc.loadFromXml (*d);
            String err;
            if (! setInsert (track, s, desc, err)) { problems.add (desc.name + ": " + err); continue; }
            if (auto node = getInsertNode (track, s))
            {
                MemoryBlock state;
                if (auto* st = ins->getChildByName ("State"))
                    if (state.fromBase64Encoding (st->getAllSubText()))
                        node->getProcessor()->setStateInformation (state.getData(), (int) state.getSize());
                node->setBypassed (ins->getBoolAttribute ("bypassed"));
            }
        }
    };

    for (auto* e : xml.getChildWithTagNameIterator ("Track"))
    {
        const auto fileName = e->getStringAttribute ("file");
        for (int i = 0; i < (int) tracks.size(); ++i)
        {
            auto& t = tracks[(size_t) i];
            if (t.file.getFileName() != fileName) continue;
            auto& p = *t.params;
            p.gainDb = (float) e->getDoubleAttribute ("gainDb");
            p.pan = (float) e->getDoubleAttribute ("pan");
            p.mute = e->getBoolAttribute ("mute");
            p.solo = e->getBoolAttribute ("solo");
            p.hpfHz = (float) e->getDoubleAttribute ("hpfHz", 20.0);
            p.lowDb = (float) e->getDoubleAttribute ("lowDb");
            p.midDb = (float) e->getDoubleAttribute ("midDb");
            p.midHz = (float) e->getDoubleAttribute ("midHz", 1000.0);
            p.highDb = (float) e->getDoubleAttribute ("highDb");
            p.compThreshDb = (float) e->getDoubleAttribute ("compThreshDb");
            p.compRatio = (float) e->getDoubleAttribute ("compRatio", 1.0);
            loadSlots (*e, i);
        }
    }
    if (auto* m = xml.getChildByName ("Master"))
    {
        masterIn().gainDb = (float) m->getDoubleAttribute ("gainDb");
        limiter().enabled = m->getBoolAttribute ("limiter", true);
        limiter().driveDb = (float) m->getDoubleAttribute ("driveDb");
        limiter().ceilingDb = (float) m->getDoubleAttribute ("ceilingDb", -1.2);
        for (int s = 0; s < numSlots; ++s) removeInsert (-1, s);
        loadSlots (*m, -1);
    }
    updateSoloCount();
}
