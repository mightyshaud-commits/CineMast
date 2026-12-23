#include "MainComponent.h"
#include "DeliveryCheck.h"

using namespace juce;

static Font uiFont (float size, bool bold = false) { return Font (FontOptions (size, bold ? Font::bold : Font::plain)); }

static void styleFader (Slider& s, double lo, double hi, double def)
{
    s.setRange (lo, hi, 0.1);
    s.setSkewFactorFromMidPoint (-12.0);
    s.setDoubleClickReturnValue (true, def);
    s.setTextValueSuffix (" dB");
    s.setNumDecimalPlacesToDisplay (1);
    s.setTextBoxStyle (Slider::TextBoxBelow, false, 64, 18);
    s.setValue (def, dontSendNotification);
}

//==============================================================================
ChannelStrip::ChannelStrip (int idx, Engine& e, std::function<void (int, int)> onInsert, std::function<void (int)> onSelect)
    : index (idx), engine (e), onInsertCb (std::move (onInsert)), onSelectCb (std::move (onSelect))
{
    auto& t = engine.getTracks()[(size_t) index];
    name.setText (t.name, dontSendNotification);
    name.setFont (uiFont (12.5f, true));
    name.setJustificationType (Justification::centred);
    name.setTooltip (t.file.getFullPathName());
    name.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (name);

    for (int s = 0; s < Engine::numSlots; ++s)
    {
        slots[(size_t) s].onClick = [this, s] { if (onSelectCb) onSelectCb (index); onInsertCb (index, s); };
        addAndMakeVisible (slots[(size_t) s]);
    }

    pan.setRange (-1.0, 1.0, 0.01);
    pan.setDoubleClickReturnValue (true, 0.0);
    pan.setColour (Slider::rotarySliderFillColourId, CM::orange);
    pan.setTooltip ("Balance (double-click to centre)");
    pan.onValueChange = [this] { params().pan = (float) pan.getValue(); };
    addAndMakeVisible (pan);

    styleFader (fader, -60.0, 12.0, 0.0);
    fader.onValueChange = [this] { params().gainDb = (float) fader.getValue(); };
    addAndMakeVisible (fader);

    mute.setClickingTogglesState (true);
    mute.setColour (TextButton::buttonOnColourId, CM::orange);
    mute.onClick = [this] { params().mute = mute.getToggleState(); };
    solo.setClickingTogglesState (true);
    solo.setColour (TextButton::buttonOnColourId, CM::green);
    solo.onClick = [this] { params().solo = solo.getToggleState(); engine.updateSoloCount(); };
    addAndMakeVisible (mute);
    addAndMakeVisible (solo);
    addAndMakeVisible (meter);
    meter.setInterceptsMouseClicks (false, false);

    syncFromParams();
    refreshSlots();
}

void ChannelStrip::syncFromParams()
{
    auto& p = params();
    pan.setValue (p.pan.load(), dontSendNotification);
    fader.setValue (p.gainDb.load(), dontSendNotification);
    mute.setToggleState (p.mute.load(), dontSendNotification);
    solo.setToggleState (p.solo.load(), dontSendNotification);
}

void ChannelStrip::refreshSlots()
{
    for (int s = 0; s < Engine::numSlots; ++s)
    {
        auto node = engine.getInsertNode (index, s);
        slots[(size_t) s].setPluginName (node != nullptr ? node->getProcessor()->getName() : String(),
                                         node != nullptr && node->isBypassed());
    }
}

void ChannelStrip::updateMeter()
{
    auto& p = params();
    meter.setLevels (p.peakL.exchange (0.0f), p.peakR.exchange (0.0f));
}

void ChannelStrip::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    g.setGradientFill (ColourGradient (CM::panel2, 0, r.getY(), CM::panel, 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (selected ? CM::cyan : CM::purple.withAlpha (0.6f));
    g.drawRoundedRectangle (r, 6.0f, selected ? 2.0f : 1.0f);
}

void ChannelStrip::resized()
{
    auto r = getLocalBounds().reduced (7);
    name.setBounds (r.removeFromTop (22));
    for (auto& s : slots) { s.setBounds (r.removeFromTop (22)); r.removeFromTop (3); }
    r.removeFromTop (2);
    pan.setBounds (r.removeFromTop (42).withSizeKeepingCentre (42, 42));
    auto buttons = r.removeFromBottom (22);
    mute.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2).reduced (1, 0));
    solo.setBounds (buttons.reduced (1, 0));
    r.removeFromBottom (4);
    meter.setBounds (r.removeFromRight (14).withTrimmedBottom (20));
    fader.setBounds (r);
}

//==============================================================================
MasterStrip::MasterStrip (Engine& e, std::function<void (int, int)> onInsert)
    : engine (e), onInsertCb (std::move (onInsert))
{
    for (int s = 0; s < Engine::numSlots; ++s)
    {
        slots[(size_t) s].onClick = [this, s] { onInsertCb (-1, s); };
        addAndMakeVisible (slots[(size_t) s]);
    }
    styleFader (fader, -60.0, 12.0, 0.0);
    fader.onValueChange = [this] { engine.masterIn().gainDb = (float) fader.getValue(); };
    addAndMakeVisible (fader);

    drive.setRange (-12.0, 24.0, 0.1);
    drive.setTextValueSuffix (" dB");
    drive.setTextBoxStyle (Slider::TextBoxBelow, false, 60, 16);
    drive.setColour (Slider::rotarySliderFillColourId, CM::green);
    drive.setDoubleClickReturnValue (true, 0.0);
    drive.onValueChange = [this] { engine.limiter().driveDb = (float) drive.getValue(); };
    ceiling.setRange (-6.0, 0.0, 0.1);
    ceiling.setTextValueSuffix (" dB");
    ceiling.setTextBoxStyle (Slider::TextBoxBelow, false, 60, 16);
    ceiling.setColour (Slider::rotarySliderFillColourId, CM::cyan);
    ceiling.setDoubleClickReturnValue (true, -1.2);
    ceiling.onValueChange = [this] { engine.limiter().ceilingDb = (float) ceiling.getValue(); };
    limiterOn.onClick = [this] { engine.limiter().enabled = limiterOn.getToggleState(); };

    for (auto* l : { &driveLabel, &ceilingLabel, &grLabel })
    {
        l->setFont (uiFont (11.0f));
        l->setJustificationType (Justification::centred);
        l->setColour (Label::textColourId, CM::dim);
        addAndMakeVisible (l);
    }
    for (auto* c : std::initializer_list<Component*> { &drive, &ceiling, &limiterOn, &meter })
        addAndMakeVisible (c);
    syncFromEngine();
    refreshSlots();
}

void MasterStrip::syncFromEngine()
{
    fader.setValue (engine.masterIn().gainDb.load(), dontSendNotification);
    drive.setValue (engine.limiter().driveDb.load(), dontSendNotification);
    ceiling.setValue (engine.limiter().ceilingDb.load(), dontSendNotification);
    limiterOn.setToggleState (engine.limiter().enabled.load(), dontSendNotification);
}

void MasterStrip::refreshSlots()
{
    for (int s = 0; s < Engine::numSlots; ++s)
    {
        auto node = engine.getInsertNode (-1, s);
        slots[(size_t) s].setPluginName (node != nullptr ? node->getProcessor()->getName() : String(),
                                         node != nullptr && node->isBypassed());
    }
}

void MasterStrip::updateMeter()
{
    meter.setLevels (engine.meter().peakL.exchange (0.0f), engine.meter().peakR.exchange (0.0f));
    float gr = engine.limiter().enabled.load() ? engine.limiter().gainReductionDb.load() : 0.0f;
    if (gr > -0.05f) gr = 0.0f;
    grLabel.setText (String ("GR ") + String (gr, 1) + " dB", dontSendNotification);
    grLabel.setColour (Label::textColourId, gr < -6.0f ? CM::orange : CM::dim);
}

void MasterStrip::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    g.setGradientFill (ColourGradient (CM::deepPurple, 0, r.getY(), CM::panel, 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, 6.0f);
    g.setGradientFill (CM::brandGradient (r));
    g.drawRoundedRectangle (r, 6.0f, 2.0f);
    g.setFont (uiFont (15.0f, true));
    g.drawText ("MASTER", getLocalBounds().removeFromTop (30), Justification::centred);
}

void MasterStrip::resized()
{
    auto r = getLocalBounds().reduced (8);
    r.removeFromTop (24);
    for (auto& s : slots) { s.setBounds (r.removeFromTop (22)); r.removeFromTop (3); }
    r.removeFromTop (2);
    limiterOn.setBounds (r.removeFromTop (22));
    auto knobs = r.removeFromTop (78);
    auto left = knobs.removeFromLeft (knobs.getWidth() / 2);
    driveLabel.setBounds (left.removeFromTop (14));
    drive.setBounds (left);
    ceilingLabel.setBounds (knobs.removeFromTop (14));
    ceiling.setBounds (knobs);
    grLabel.setBounds (r.removeFromTop (16));
    r.removeFromTop (4);
    meter.setBounds (r.removeFromRight (22).withTrimmedBottom (20));
    fader.setBounds (r);
}

//==============================================================================
ChannelPanel::ChannelPanel()
{
    setupKnob (0, "Low Cut", 20, 500, 20, " Hz", 80);
    setupKnob (1, "Low", -12, 12, 0, " dB");
    setupKnob (2, "Mid", -12, 12, 0, " dB");
    setupKnob (3, "Mid Freq", 150, 8000, 1000, " Hz", 1000);
    setupKnob (4, "High", -12, 12, 0, " dB");
    setupKnob (5, "Comp Thresh", -40, 0, 0, " dB");
    setupKnob (6, "Ratio", 1, 10, 1, ":1", 3);
    bind (nullptr, {});
}

void ChannelPanel::setupKnob (int i, const String& name, double lo, double hi, double def, const String& suffix, double mid)
{
    auto& k = knobs[(size_t) i];
    k.slider.setRange (lo, hi, (hi - lo) > 100 ? 1.0 : 0.1);
    if (mid != 0) k.slider.setSkewFactorFromMidPoint (mid);
    k.slider.setDoubleClickReturnValue (true, def);
    k.slider.setTextValueSuffix (suffix);
    k.slider.setTextBoxStyle (Slider::TextBoxBelow, false, 70, 16);
    k.slider.setColour (Slider::rotarySliderFillColourId, i >= 5 ? CM::green : (i == 0 ? CM::cyan : CM::orange));
    k.slider.setValue (def, dontSendNotification);
    k.slider.onValueChange = [this, i]
    {
        if (params == nullptr) return;
        const float v = (float) knobs[(size_t) i].slider.getValue();
        switch (i)
        {
            case 0: params->hpfHz = v; break;
            case 1: params->lowDb = v; break;
            case 2: params->midDb = v; break;
            case 3: params->midHz = v; break;
            case 4: params->highDb = v; break;
            case 5: params->compThreshDb = v; break;
            case 6: params->compRatio = v; break;
            default: break;
        }
    };
    k.label.setText (name, dontSendNotification);
    k.label.setJustificationType (Justification::centred);
    k.label.setFont (uiFont (11.5f));
    k.label.setColour (Label::textColourId, CM::dim);
    addAndMakeVisible (k.slider);
    addAndMakeVisible (k.label);
}

void ChannelPanel::bind (std::shared_ptr<TrackParams> p, const String& trackName)
{
    params = std::move (p);
    title = params != nullptr ? "CHANNEL  -  " + trackName.toUpperCase() : "CHANNEL  -  click a track";
    const float values[] = { params ? params->hpfHz.load() : 20.0f, params ? params->lowDb.load() : 0.0f,
                             params ? params->midDb.load() : 0.0f, params ? params->midHz.load() : 1000.0f,
                             params ? params->highDb.load() : 0.0f, params ? params->compThreshDb.load() : 0.0f,
                             params ? params->compRatio.load() : 1.0f };
    for (size_t i = 0; i < knobs.size(); ++i)
    {
        knobs[i].slider.setValue (values[i], dontSendNotification);
        knobs[i].slider.setEnabled (params != nullptr);
    }
    repaint();
}

void ChannelPanel::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    g.setColour (CM::panel);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (CM::purple);
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
    g.setColour (CM::cyan);
    g.setFont (uiFont (13.0f, true));
    g.drawText (title, getLocalBounds().reduced (12, 6).removeFromTop (20), Justification::centredLeft);
    g.setColour (CM::dim);
    g.setFont (uiFont (11.0f));
    g.drawText ("EQ  ->  Compressor  ->  Inserts  ->  Fader", getLocalBounds().reduced (12, 6).removeFromTop (20),
                Justification::centredRight);
}

void ChannelPanel::resized()
{
    auto r = getLocalBounds().reduced (10);
    r.removeFromTop (24);
    const int w = r.getWidth() / (int) knobs.size();
    for (auto& k : knobs)
    {
        auto col = r.removeFromLeft (w);
        k.label.setBounds (col.removeFromTop (16));
        k.slider.setBounds (col.reduced (4, 0));
    }
}

//==============================================================================
LoudnessPanel::LoudnessPanel (Engine& e) : engine (e)
{
    resetBtn.onClick = [this] { engine.meter().resetRequested = true; };
    resetBtn.setTooltip ("Reset the integrated loudness and true-peak readings");
    addAndMakeVisible (resetBtn);
}

void LoudnessPanel::paint (Graphics& g)
{
    auto bounds = getLocalBounds().reduced (2);
    g.setColour (CM::panel);
    g.fillRoundedRectangle (bounds.toFloat(), 6.0f);
    g.setColour (CM::purple);
    g.drawRoundedRectangle (bounds.toFloat(), 6.0f, 1.0f);

    auto r = bounds.reduced (12, 8);
    auto header = r.removeFromTop (20);
    g.setColour (CM::cyan);
    g.setFont (uiFont (13.0f, true));
    g.drawText ("LOUDNESS  (ITU-R BS.1770-4)", header, Justification::centredLeft);

    auto& L = engine.meter().loudness;
    const float m = L.momentary.load(), s = L.shortTerm.load(), i = L.integrated.load(), tp = L.truePeakDb.load();
    auto fmt = [] (float v) { return v < -99.0f ? String ("--") : String (v, 1); };

    const bool intOk = atmosMode ? (i <= -18.0f && i > -99.0f) : (std::abs (i - (-14.0f)) <= 1.0f);
    const Colour intColour = i < -99.0f ? CM::text : (intOk ? CM::green : (atmosMode && i > -18.0f ? CM::hot : CM::orange));
    const Colour tpColour = tp > -1.0f ? CM::hot : CM::green;

    struct Readout { const char* label; String value; const char* unit; Colour colour; };
    Readout items[] = { { "MOMENTARY", fmt (m), "LUFS", CM::text }, { "SHORT-TERM", fmt (s), "LUFS", CM::text },
                        { "INTEGRATED", fmt (i), "LUFS", intColour }, { "TRUE PEAK", fmt (tp), "dBTP", tpColour } };

    auto row = r.removeFromTop (76);
    const int w = row.getWidth() / 4;
    for (auto& it : items)
    {
        auto c = row.removeFromLeft (w);
        g.setColour (CM::dim);
        g.setFont (uiFont (11.0f));
        g.drawText (it.label, c.removeFromTop (16), Justification::centred);
        g.setColour (it.colour);
        g.setFont (uiFont (30.0f, true));
        g.drawText (it.value, c.removeFromTop (40), Justification::centred);
        g.setColour (CM::dim);
        g.setFont (uiFont (11.0f));
        g.drawText (it.unit, c, Justification::centredTop);
    }

    g.setFont (uiFont (12.5f));
    g.setColour (atmosMode ? CM::cyan : CM::orange);
    g.drawText (atmosMode ? "Target: Atmos (Apple Music)  integrated <= -18 LKFS,  true peak <= -1 dBTP"
                          : "Target: Stereo streaming  about -14 LUFS integrated,  true peak <= -1 dBTP",
                r.removeFromTop (22), Justification::centredLeft);
}

void LoudnessPanel::resized()
{
    resetBtn.setBounds (getLocalBounds().reduced (12, 8).removeFromTop (20).removeFromRight (64));
}

//==============================================================================
HubPanel::HubPanel()
{
    list.setModel (this);
    list.setRowHeight (34);
    list.setColour (ListBox::backgroundColourId, CM::panel);
    addAndMakeVisible (list);
    pathLabel.setFont (uiFont (11.0f));
    pathLabel.setColour (Label::textColourId, CM::dim);
    pathLabel.setMinimumHorizontalScale (0.6f);
    addAndMakeVisible (pathLabel);

    loadBtn.setColour (TextButton::buttonColourId, CM::green.darker (0.55f));
    loadBtn.onClick = [this] { auto s = getSelectedSong(); if (s.isDirectory() && onLoadSong) onLoadSong (s); };
    refreshBtn.onClick = [this] { refresh(); };
    folderBtn.onClick = [this] { if (onChangeFolder) onChangeFolder(); };
    openBtn.onClick = [this] { getSongsFolder().startAsProcess(); };
    for (auto* b : { &loadBtn, &refreshBtn, &folderBtn, &openBtn }) addAndMakeVisible (b);
}

File HubPanel::getSongsFolder() const
{
    auto songsDir = hub.getChildFile ("Songs");
    return songsDir.isDirectory() ? songsDir : hub;
}

void HubPanel::setHubFolder (const File& f)
{
    hub = f;
    if (! hub.isDirectory()) hub.createDirectory();
    for (auto sub : { "Songs", "Sessions", "Masters" }) hub.getChildFile (sub).createDirectory();
    pathLabel.setText (hub.getFullPathName(), dontSendNotification);
    pathLabel.setTooltip (hub.getFullPathName());
    refresh();
}

void HubPanel::refresh()
{
    songs = getSongsFolder().findChildFiles (File::findDirectories, false);
    songs.sort();
    list.updateContent();
    list.repaint();
    if (songs.size() > 0 && list.getSelectedRow() < 0) list.selectRow (0);
}

File HubPanel::getSelectedSong() const
{
    const int r = list.getSelectedRow();
    return isPositiveAndBelow (r, songs.size()) ? songs[r] : File();
}

void HubPanel::paintListBoxItem (int row, Graphics& g, int w, int h, bool selected)
{
    if (! isPositiveAndBelow (row, songs.size())) return;
    auto r = Rectangle<int> (w, h).reduced (4, 2);
    if (selected)
    {
        g.setColour (CM::purple);
        g.fillRoundedRectangle (r.toFloat(), 4.0f);
        g.setColour (CM::cyan);
        g.fillRect (r.removeFromLeft (3));
    }
    const int stems = Engine::findStemFiles (songs[row]).size();
    g.setColour (CM::text);
    g.setFont (uiFont (13.0f, true));
    g.drawText (songs[row].getFileName(), r.reduced (8, 0).withTrimmedBottom (h / 3), Justification::bottomLeft);
    g.setColour (stems > 0 ? CM::green : CM::dim);
    g.setFont (uiFont (10.5f));
    g.drawText (String (stems) + (stems == 1 ? " stem" : " stems"), r.reduced (8, 0).withTrimmedTop (h / 2), Justification::centredLeft);
}

void HubPanel::listBoxItemDoubleClicked (int row, const MouseEvent&)
{
    if (isPositiveAndBelow (row, songs.size()) && onLoadSong) onLoadSong (songs[row]);
}

void HubPanel::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f);
    g.setColour (CM::panel);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (CM::purple);
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
    g.setColour (CM::green);
    g.setFont (uiFont (14.0f, true));
    g.drawText ("STEM HUB", getLocalBounds().reduced (12, 8).removeFromTop (20), Justification::centredLeft);
}

void HubPanel::resized()
{
    auto r = getLocalBounds().reduced (10);
    r.removeFromTop (22);
    pathLabel.setBounds (r.removeFromTop (18));
    auto bottom = r.removeFromBottom (58);
    auto row1 = bottom.removeFromTop (28);
    loadBtn.setBounds (row1.removeFromLeft (row1.getWidth() / 2).reduced (2));
    refreshBtn.setBounds (row1.reduced (2));
    bottom.removeFromTop (2);
    folderBtn.setBounds (bottom.removeFromLeft (bottom.getWidth() / 2).reduced (2));
    openBtn.setBounds (bottom.reduced (2));
    r.removeFromBottom (4);
    list.setBounds (r);
}

//==============================================================================
PluginWindow::PluginWindow (AudioProcessorGraph::Node::Ptr n, const String& title, std::function<void()> onClose)
    : DocumentWindow (title, CM::panel2, DocumentWindow::closeButton), node (n), closeCb (std::move (onClose))
{
    setUsingNativeTitleBar (true);
    AudioProcessorEditor* editor = node->getProcessor()->createEditorIfNeeded();
    if (editor == nullptr) editor = new GenericAudioProcessorEditor (*node->getProcessor());
    setContentOwned (editor, true);
    setResizable (editor->isResizable(), false);
    centreWithSize (getWidth(), getHeight());
    setVisible (true);
}

//==============================================================================
namespace
{
    class LoadSongJob : public ThreadWithProgressWindow
    {
    public:
        using Done = std::function<void (bool, std::vector<Engine::LoadedStem>, StringArray)>;
        LoadSongJob (const File& f, Done d)
            : ThreadWithProgressWindow ("Importing stems: " + f.getFileName(), true, true), folder (f), done (std::move (d)) {}

        void run() override
        {
            AudioFormatManager fm;
            fm.registerBasicFormats();
            auto files = Engine::findStemFiles (folder);
            for (int i = 0; i < files.size(); ++i)
            {
                if (threadShouldExit()) return;
                setStatusMessage ("Importing " + files[i].getFileName());
                setProgress ((double) i / jmax (1, files.size()));
                String err;
                if (auto data = Engine::decodeStem (fm, files[i], err))
                    stems.push_back ({ files[i].getFileNameWithoutExtension(), files[i], data });
                else
                    problems.add (err);
            }
        }

        void threadComplete (bool cancelled) override
        {
            done (! cancelled, std::move (stems), problems);
            delete this;
        }

    private:
        File folder;
        Done done;
        std::vector<Engine::LoadedStem> stems;
        StringArray problems;
    };

    class RenderJob : public ThreadWithProgressWindow
    {
    public:
        using Done = std::function<void (bool, String)>;
        RenderJob (Engine& e, const File& out, bool autoMaster, Done d)
            : ThreadWithProgressWindow ("Rendering Stereo Master", true, true),
              engine (e), outFile (out), autoMode (autoMaster), done (std::move (d)) {}

        void run() override
        {
            constexpr float target = -14.0f, tpMax = -1.0f;
            auto& lim = engine.limiter();
            const int maxPasses = autoMode ? 4 : 1;
            if (autoMode) { lim.enabled = true; lim.ceilingDb = juce::jmin (lim.ceilingDb.load(), -1.3f); }

            AudioBuffer<float> buf;
            LoudnessMeter::Result res {};
            int passes = 0;
            for (int pass = 0; pass < maxPasses; ++pass)
            {
                setStatusMessage (autoMode ? "Mastering pass " + String (pass + 1) + " of up to " + String (maxPasses) : "Rendering mix");
                const bool ok = engine.renderOffline (buf, [this, pass, maxPasses] (double p)
                {
                    setProgress ((pass + p) / maxPasses);
                    return ! threadShouldExit();
                });
                if (! ok) { report = "Render cancelled."; return; }
                res = LoudnessMeter::measure (buf, Engine::projectRate);
                passes = pass + 1;
                if (! autoMode) break;

                const float diff = target - res.integratedLufs;
                const float over = res.truePeakDb - tpMax;
                if (std::abs (diff) < 0.3f && over <= 0.0f) break;
                if (pass == maxPasses - 1) break;
                // keep the inter-sample overshoot this mix produces below -1 dBTP
                if (over > 0.0f)
                    lim.ceilingDb = jmin (lim.ceilingDb.load() - over, tpMax - (res.truePeakDb - res.samplePeakDb)) - 0.1f;
                lim.driveDb = jlimit (-12.0f, 24.0f, lim.driveDb.load() + diff);
            }

            setStatusMessage ("Writing " + outFile.getFileName());
            outFile.getParentDirectory().createDirectory();
            outFile.deleteFile();
            WavAudioFormat wav;
            auto stream = std::make_unique<FileOutputStream> (outFile);
            std::unique_ptr<AudioFormatWriter> writer;
            if (stream->openedOk())
                writer.reset (wav.createWriterFor (stream.get(), Engine::projectRate, 2, 24, {}, 0));
            if (writer == nullptr) { report = "Couldn't write " + outFile.getFullPathName(); return; }
            stream.release(); // the writer owns it now
            writer->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
            writer.reset();

            const auto frames = (int64) buf.getNumSamples();
            const bool tpOk = res.truePeakDb <= tpMax;
            const bool lufsOk = std::abs (res.integratedLufs - target) <= 1.0f;
            report << "Saved:\n" << outFile.getFullPathName() << "\n\n"
                   << "Format: WAV, 48 kHz, 24-bit stereo\n"
                   << "Length: " << String ((double) frames / Engine::projectRate, 3) << " s  (" << String (frames) << " samples)\n"
                   << "Integrated loudness: " << String (res.integratedLufs, 1) << " LUFS  " << (lufsOk ? "[OK]" : "[check: target about -14]") << "\n"
                   << "True peak: " << String (res.truePeakDb, 2) << " dBTP  " << (tpOk ? "[OK]" : "[OVER -1.0 dBTP]") << "\n"
                   << "Loudest 3 s: " << String (res.maxShortTerm, 1) << " LUFS short-term\n";
            if (autoMode)
                report << "\nAuto-master used " << passes << " pass(es): limiter drive " << String (lim.driveDb.load(), 1)
                       << " dB, ceiling " << String (lim.ceilingDb.load(), 1) << " dB.\n";
            report << "\nUse this exact length when you export the Atmos ADM file so both versions match.";
            success = true;
        }

        void threadComplete (bool cancelled) override
        {
            done (success && ! cancelled, report.isEmpty() ? String ("Render cancelled.") : report);
            delete this;
        }

    private:
        Engine& engine;
        File outFile;
        bool autoMode;
        Done done;
        String report;
        bool success = false;
    };

    class ScanComponent : public Component, private Timer
    {
    public:
        ScanComponent (KnownPluginList& list, AudioPluginFormat& format, const File& pedal, std::function<void (int, StringArray)> onDone)
            : known (list), done (std::move (onDone))
        {
            const int before = known.getNumTypes();
            startCount = before;
            scanner = std::make_unique<PluginDirectoryScanner> (known, format, format.getDefaultLocationsToSearch(), true, pedal, false);
            addAndMakeVisible (bar);
            label.setText ("Looking in: " + format.getDefaultLocationsToSearch().toString(), dontSendNotification);
            label.setFont (uiFont (12.0f));
            addAndMakeVisible (label);
            setSize (520, 110);
            startTimer (20);
        }

        void paint (Graphics& g) override { g.fillAll (CM::panel2); }
        void resized() override
        {
            auto r = getLocalBounds().reduced (14);
            label.setBounds (r.removeFromTop (40));
            bar.setBounds (r.removeFromTop (26));
        }

    private:
        KnownPluginList& known;
        std::function<void (int, StringArray)> done;
        std::unique_ptr<PluginDirectoryScanner> scanner;
        double progress = 0.0;
        ProgressBar bar { progress };
        Label label;
        int startCount = 0;

        void timerCallback() override
        {
            String name;
            const bool more = scanner->scanNextFile (true, name);
            progress = scanner->getProgress();
            if (name.isNotEmpty()) label.setText ("Scanning: " + name, dontSendNotification);
            if (! more)
            {
                stopTimer();
                done (known.getNumTypes() - startCount, scanner->getFailedFiles());
            }
        }
    };
}

//==============================================================================
MainComponent::MainComponent (ApplicationProperties& props)
    : appProps (props), master (engine, [this] (int t, int s) { insertClicked (t, s); }), loudnessPanel (engine)
{
    auto* settings = appProps.getUserSettings();

    if (auto pluginXml = settings->getXmlValue ("pluginList"))
        engine.knownPlugins.recreateFromXml (*pluginXml);
    engine.knownPlugins.addChangeListener (this);

    auto audioXml = settings->getXmlValue ("audioState");
    engine.initialiseAudio (audioXml.get());

    // Top bar
    for (auto* b : { &playBtn, &stopBtn, &rewindBtn }) addAndMakeVisible (b);
    playBtn.setColour (TextButton::buttonColourId, CM::green.darker (0.6f));
    playBtn.onClick = [this] { engine.play(); };
    stopBtn.onClick = [this] { if (engine.transport.playing.load()) engine.stop(); else engine.seek (0); };
    rewindBtn.onClick = [this] { engine.seek (0); };
    playBtn.setTooltip ("Play (Space)");
    stopBtn.setTooltip ("Stop. Press again to return to the start.");

    position.setRange (0.0, 1.0);
    position.setColour (Slider::trackColourId, CM::cyan);
    position.setColour (Slider::backgroundColourId, CM::blue);
    position.onDragEnd = [this] { engine.seek ((int64) (position.getValue() * (double) engine.getSongLength())); };
    position.onValueChange = [this] { if (position.isMouseButtonDown()) engine.seek ((int64) (position.getValue() * (double) engine.getSongLength())); };
    addAndMakeVisible (position);

    timeLabel.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 18.0f, Font::bold)));
    timeLabel.setColour (Label::textColourId, CM::cyan);
    timeLabel.setJustificationType (Justification::centred);
    addAndMakeVisible (timeLabel);
    songLabel.setFont (uiFont (14.0f, true));
    songLabel.setColour (Label::textColourId, CM::orange);
    songLabel.setText ("No song loaded", dontSendNotification);
    addAndMakeVisible (songLabel);

    for (auto* b : { &saveBtn, &openBtn, &scanBtn, &audioBtn, &renderBtn, &checkBtn }) addAndMakeVisible (b);
    renderBtn.setColour (TextButton::buttonColourId, CM::purple);
    saveBtn.onClick = [this] { saveSession(); };
    openBtn.onClick = [this] { openSession(); };
    scanBtn.onClick = [this] { scanPlugins(); };
    audioBtn.onClick = [this] { showAudioSettings(); };
    renderBtn.onClick = [this] { if (atmosMode.getToggleState()) openAtmosAssistant(); else renderStereoMaster(); };
    checkBtn.onClick = [this] { deliveryCheck(); };
    renderBtn.setTooltip ("Render a 48 kHz / 24-bit stereo master into Masters\\<Song>");
    checkBtn.setTooltip ("Check a finished WAV or Atmos ADM file against the Apple Music delivery specs");

    autoMaster.setToggleState (settings->getBoolValue ("autoMaster", true), dontSendNotification);
    autoMaster.setTooltip ("Adjusts the master limiter over a few passes to land near -14 LUFS with true peak under -1 dBTP");
    atmosMode.setTooltip ("Bypasses CineMast's limiter and switches the loudness target to Apple's Atmos spec (-18 LKFS)");
    atmosMode.onClick = [this] { setAtmosMode (atmosMode.getToggleState()); };
    addAndMakeVisible (autoMaster);
    addAndMakeVisible (atmosMode);

    status.setFont (uiFont (12.0f));
    status.setColour (Label::textColourId, CM::dim);
    addAndMakeVisible (status);

    // Hub
    hub.onLoadSong = [this] (const File& f) { loadSong (f); };
    hub.onChangeFolder = [this]
    {
        chooser = std::make_unique<FileChooser> ("Choose your CineMast Stem Hub folder", hub.getHubFolder());
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this] (const FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f.isDirectory()) { hub.setHubFolder (f); appProps.getUserSettings()->setValue ("hubFolder", f.getFullPathName()); }
        });
    };
    const auto defaultHub = File::getSpecialLocation (File::userDesktopDirectory).getChildFile ("CineMast Stem Hub");
    hub.setHubFolder (File (settings->getValue ("hubFolder", defaultHub.getFullPathName())));
    addAndMakeVisible (hub);

    mixerView.setViewedComponent (&stripHolder, false);
    mixerView.setScrollBarsShown (false, true);
    addAndMakeVisible (mixerView);
    addAndMakeVisible (master);
    addAndMakeVisible (channelPanel);
    addAndMakeVisible (loudnessPanel);

    const double sr = engine.getDeviceSampleRate();
    if (sr > 0 && std::abs (sr - Engine::projectRate) > 0.5)
        status.setText ("Your audio device is running at " + String (sr, 0) + " Hz. Set it to 48000 Hz in Audio Settings for correct playback.", dontSendNotification);
    else
        status.setText ("Ready. Pick a song in the Stem Hub and click Load Song.", dontSendNotification);

    setWantsKeyboardFocus (true);
    setSize (1440, 900);
    startTimerHz (30);
}

MainComponent::~MainComponent()
{
    stopTimer();
    saveSettings();
    engine.knownPlugins.removeChangeListener (this);
    atmosWindow = nullptr;
    closeAllPluginWindows();
    scanWindow = nullptr;
}

void MainComponent::saveSettings()
{
    auto* s = appProps.getUserSettings();
    if (auto xml = engine.deviceManager.createStateXml()) s->setValue ("audioState", xml.get());
    if (auto xml = engine.knownPlugins.createXml()) s->setValue ("pluginList", xml.get());
    s->setValue ("hubFolder", hub.getHubFolder().getFullPathName());
    s->setValue ("autoMaster", autoMaster.getToggleState());
    s->saveIfNeeded();
}

void MainComponent::changeListenerCallback (ChangeBroadcaster*)
{
    if (auto xml = engine.knownPlugins.createXml())
        appProps.getUserSettings()->setValue ("pluginList", xml.get());
}

//==============================================================================
void MainComponent::paint (Graphics& g)
{
    g.fillAll (CM::bg);
    auto top = getLocalBounds().removeFromTop (96).toFloat();
    g.setGradientFill (ColourGradient (CM::deepPurple, 0, 0, CM::blue.darker (0.4f), top.getRight(), 0, false));
    g.fillRect (top);
    g.setGradientFill (CM::brandGradient (top));
    g.fillRect (top.removeFromBottom (2.0f));

    auto titleArea = Rectangle<float> (16, 8, 240, 48);
    g.setGradientFill (CM::brandGradient (titleArea));
    g.setFont (uiFont (34.0f, true));
    g.drawText ("CINEMAST", titleArea, Justification::centredLeft);
    g.setColour (CM::text.withAlpha (0.75f));
    g.setFont (uiFont (12.0f));
    g.drawText ("by Shaud Mighty", Rectangle<float> (18, 52, 240, 16), Justification::centredLeft);
}

void MainComponent::resized()
{
    auto r = getLocalBounds();
    const bool compact = getWidth() < 1400 || getHeight() < 860;   // smaller laptop screens
    const int sideW = compact ? 210 : 250;

    auto top = r.removeFromTop (96).reduced (12, 8);
    top.removeFromLeft (compact ? 205 : 250);

    auto row1 = top.removeFromTop (38);
    rewindBtn.setBounds (row1.removeFromLeft (44).reduced (2));
    playBtn.setBounds (row1.removeFromLeft (compact ? 66 : 80).reduced (2));
    stopBtn.setBounds (row1.removeFromLeft (compact ? 66 : 80).reduced (2));
    timeLabel.setBounds (row1.removeFromLeft (compact ? 170 : 190));
    songLabel.setBounds (row1.removeFromRight (compact ? 180 : 280));
    position.setBounds (row1.reduced (8, 6));

    // second row: shrink every control evenly when the window is narrow
    top.removeFromTop (6);
    auto row2 = top.removeFromTop (30);
    const int widths[] = { 118, 118, 118, 118, 14, 170, 128, 10, 200, 120 };
    int total = 0;
    for (auto w : widths) total += w;
    const float k = jmin (1.0f, (float) row2.getWidth() / (float) total);
    Component* items[] = { &saveBtn, &openBtn, &scanBtn, &audioBtn, nullptr, &renderBtn, &checkBtn, nullptr, &autoMaster, &atmosMode };
    for (int i = 0; i < 10; ++i)
    {
        auto cell = row2.removeFromLeft (roundToInt (widths[i] * k));
        if (items[i] != nullptr)
            items[i]->setBounds (dynamic_cast<Button*> (items[i]) != nullptr && i < 7 ? cell.reduced (2, 0) : cell);
    }

    status.setBounds (r.removeFromBottom (24).reduced (12, 2));
    r.reduce (8, 6);

    hub.setBounds (r.removeFromLeft (sideW));
    r.removeFromLeft (8);

    auto bottom = r.removeFromBottom (jlimit (150, 190, getHeight() / 5));
    loudnessPanel.setBounds (bottom.removeFromRight (jmin (560, bottom.getWidth() / 2)));
    bottom.removeFromRight (8);
    channelPanel.setBounds (bottom);
    r.removeFromBottom (8);

    master.setBounds (r.removeFromRight (compact ? 170 : 190));
    r.removeFromRight (8);
    mixerView.setBounds (r);

    const int stripW = compact ? 96 : 104;
    const bool needsScroll = stripW * (int) strips.size() > r.getWidth();
    stripHolder.setSize (jmax (r.getWidth(), stripW * (int) strips.size()), r.getHeight() - (needsScroll ? 10 : 0));
    for (auto& s : strips)
        s->setBounds (s->index * stripW, 0, stripW, stripHolder.getHeight());
}

bool MainComponent::keyPressed (const KeyPress& key)
{
    if (key == KeyPress::spaceKey)
    {
        if (engine.transport.playing.load()) engine.stop(); else engine.play();
        return true;
    }
    if (key == KeyPress::homeKey) { engine.seek (0); return true; }
    return false;
}

void MainComponent::timerCallback()
{
    for (auto& s : strips) s->updateMeter();
    master.updateMeter();
    loudnessPanel.update();

    const auto len = engine.getSongLength();
    const auto pos = engine.transport.position.load();
    timeLabel.setText (formatTime (pos) + " / " + formatTime (len), dontSendNotification);
    if (! position.isMouseButtonDown())
        position.setValue (len > 0 ? (double) pos / (double) len : 0.0, dontSendNotification);
    playBtn.setToggleState (engine.transport.playing.load(), dontSendNotification);
}

String MainComponent::formatTime (int64 samples) const
{
    const double secs = (double) samples / Engine::projectRate;
    const int m = (int) (secs / 60.0);
    const double s = secs - m * 60.0;
    return String (m) + ":" + String (s, 1).paddedLeft ('0', 4);
}

//==============================================================================
void MainComponent::loadSong (const File& folder, std::unique_ptr<XmlElement> sessionToApply)
{
    if (Engine::findStemFiles (folder).isEmpty())
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "No stems found",
            "\"" + folder.getFileName() + "\" has no WAV, AIFF or FLAC files.\n\nExport your MPC stems into:\n" + folder.getFullPathName());
        return;
    }
    engine.stop();
    closeAllPluginWindows();
    pendingSession = std::move (sessionToApply);

    Component::SafePointer<MainComponent> safe (this);
    auto* job = new LoadSongJob (folder, [safe, folder] (bool ok, std::vector<Engine::LoadedStem> stems, StringArray problems)
    {
        if (safe == nullptr || ! ok) return;
        safe->engine.setSong (folder, std::move (stems));
        safe->songLoaded();
        if (problems.size() > 0)
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Some stems were skipped", problems.joinIntoString ("\n"));
    });
    job->launchThread();
}

void MainComponent::songLoaded()
{
    StringArray problems;
    if (pendingSession != nullptr)
    {
        engine.applySessionXml (*pendingSession, problems);
        pendingSession = nullptr;
    }
    rebuildStrips();
    master.syncFromEngine();
    master.refreshSlots();
    songLabel.setText (engine.getSongName(), dontSendNotification);
    status.setText ("Loaded " + String ((int) engine.getTracks().size()) + " stems from " + engine.getSongFolder().getFullPathName()
                    + "  (all at 48 kHz, lined up from the start)", dontSendNotification);
    if (problems.size() > 0)
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Some plug-ins didn't load", problems.joinIntoString ("\n"));
}

void MainComponent::rebuildStrips()
{
    strips.clear();
    for (int i = 0; i < (int) engine.getTracks().size(); ++i)
    {
        auto s = std::make_unique<ChannelStrip> (i, engine, [this] (int t, int sl) { insertClicked (t, sl); },
                                                 [this] (int t) { selectTrack (t); });
        stripHolder.addAndMakeVisible (*s);
        strips.push_back (std::move (s));
    }
    resized();
    selectTrack (strips.empty() ? -1 : 0);
}

void MainComponent::selectTrack (int index)
{
    selectedTrack = index;
    for (auto& s : strips) s->setSelected (s->index == index);
    if (isPositiveAndBelow (index, (int) engine.getTracks().size()))
    {
        auto& t = engine.getTracks()[(size_t) index];
        channelPanel.bind (t.params, t.name);
    }
    else
        channelPanel.bind (nullptr, {});
}

//==============================================================================
void MainComponent::insertClicked (int track, int slot)
{
    auto node = engine.getInsertNode (track, slot);
    if (node == nullptr) { choosePlugin (track, slot); return; }

    PopupMenu m;
    m.addSectionHeader (node->getProcessor()->getName());
    m.addItem (1, "Open plug-in window");
    m.addItem (2, "Bypass", true, node->isBypassed());
    m.addItem (3, "Replace...");
    m.addSeparator();
    m.addItem (4, "Remove");

    Component::SafePointer<MainComponent> safe (this);
    m.showMenuAsync (PopupMenu::Options().withMousePosition(), [safe, track, slot] (int result)
    {
        if (safe == nullptr) return;
        auto& self = *safe;
        auto n = self.engine.getInsertNode (track, slot);
        if (n == nullptr) return;
        switch (result)
        {
            case 1: self.openPluginWindow (track, slot); break;
            case 2: self.engine.setInsertBypassed (track, slot, ! n->isBypassed()); break;
            case 3: self.choosePlugin (track, slot); break;
            case 4: self.closePluginWindow (n->nodeID.uid); self.engine.removeInsert (track, slot); break;
            default: return;
        }
        for (auto& s : self.strips) s->refreshSlots();
        self.master.refreshSlots();
    });
}

void MainComponent::choosePlugin (int track, int slot)
{
    Array<PluginDescription> effects;
    for (auto& d : engine.knownPlugins.getTypes())
        if (! d.isInstrument) effects.add (d);

    if (effects.isEmpty())
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "No plug-ins yet",
            "CineMast hasn't found any VST3 plug-ins.\n\nInstall your plug-ins (for example Dolby Atmos Composer Essential and Youlean Loudness Meter) "
            "into C:\\Program Files\\Common Files\\VST3, then click \"Scan Plug-ins\".");
        return;
    }

    PopupMenu m;
    KnownPluginList::addToMenu (m, effects, KnownPluginList::sortByManufacturer);
    Component::SafePointer<MainComponent> safe (this);
    m.showMenuAsync (PopupMenu::Options().withMousePosition(), [safe, effects, track, slot] (int result)
    {
        if (safe == nullptr) return;
        const int idx = KnownPluginList::getIndexChosenByMenu (effects, result);
        if (idx < 0) return;
        auto& self = *safe;
        if (auto old = self.engine.getInsertNode (track, slot)) self.closePluginWindow (old->nodeID.uid);

        String err;
        if (! self.engine.setInsert (track, slot, effects[idx], err))
        {
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Plug-in didn't load", effects[idx].name + ":\n" + err);
            return;
        }
        for (auto& s : self.strips) s->refreshSlots();
        self.master.refreshSlots();
        self.openPluginWindow (track, slot);
    });
}

void MainComponent::openPluginWindow (int track, int slot)
{
    auto node = engine.getInsertNode (track, slot);
    if (node == nullptr) return;
    const auto uid = node->nodeID.uid;
    if (auto it = pluginWindows.find (uid); it != pluginWindows.end()) { it->second->toFront (true); return; }

    const String where = track < 0 ? String ("Master") : engine.getTracks()[(size_t) track].name;
    Component::SafePointer<MainComponent> safe (this);
    pluginWindows[uid] = std::make_unique<PluginWindow> (node, node->getProcessor()->getName() + "  -  " + where, [safe, uid]
    {
        MessageManager::callAsync ([safe, uid] { if (safe != nullptr) safe->closePluginWindow (uid); });
    });
}

void MainComponent::closePluginWindow (uint32 uid) { pluginWindows.erase (uid); }
void MainComponent::closeAllPluginWindows() { pluginWindows.clear(); }

//==============================================================================
void MainComponent::saveSession()
{
    if (engine.getTracks().empty())
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Nothing to save", "Load a song from the Stem Hub first.");
        return;
    }
    auto file = hub.getHubFolder().getChildFile ("Sessions").getChildFile (File::createLegalFileName (engine.getSongName()) + ".cinemast");
    file.getParentDirectory().createDirectory();
    if (auto xml = engine.createSessionXml(); xml != nullptr && xml->writeTo (file))
        status.setText ("Session saved: " + file.getFullPathName(), dontSendNotification);
    else
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Couldn't save", file.getFullPathName());
}

void MainComponent::openSession()
{
    chooser = std::make_unique<FileChooser> ("Open a CineMast session", hub.getHubFolder().getChildFile ("Sessions"), "*.cinemast");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
    {
        auto f = fc.getResult();
        if (! f.existsAsFile()) return;
        auto xml = parseXML (f);
        if (xml == nullptr || ! xml->hasTagName ("CineMastSession"))
        {
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Not a CineMast session", f.getFullPathName());
            return;
        }
        File folder (xml->getStringAttribute ("songFolder"));
        if (! folder.isDirectory())
        {
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Song folder missing",
                                              "This session's stems were in:\n" + folder.getFullPathName() + "\n\nThat folder no longer exists.");
            return;
        }
        loadSong (folder, std::move (xml));
    });
}

void MainComponent::scanPlugins()
{
    AudioPluginFormat* vst3 = nullptr;
    for (int i = 0; i < engine.pluginFormats.getNumFormats(); ++i)
        if (engine.pluginFormats.getFormat (i)->getName() == "VST3") vst3 = engine.pluginFormats.getFormat (i);
    if (vst3 == nullptr) return;

    auto pedal = appProps.getUserSettings()->getFile().getSiblingFile ("PluginScanInProgress.txt");
    Component::SafePointer<MainComponent> safe (this);
    auto* content = new ScanComponent (engine.knownPlugins, *vst3, pedal, [safe] (int added, StringArray failed)
    {
        MessageManager::callAsync ([safe, added, failed]
        {
            if (safe == nullptr) return;
            safe->scanWindow = nullptr;
            safe->changeListenerCallback (nullptr);
            String msg;
            msg << "Found " << added << " new plug-in(s). CineMast now knows " << safe->engine.knownPlugins.getNumTypes() << " in total.";
            if (failed.size() > 0) msg << "\n\nThese couldn't be loaded:\n" << failed.joinIntoString ("\n");
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Plug-in scan finished", msg);
        });
    });

    auto* w = new DocumentWindow ("Scanning VST3 plug-ins", CM::panel2, 0);
    w->setUsingNativeTitleBar (true);
    w->setContentOwned (content, true);
    w->centreWithSize (content->getWidth(), content->getHeight());
    w->setAlwaysOnTop (true);
    w->setVisible (true);
    scanWindow.reset (w);
}

void MainComponent::showAudioSettings()
{
    DialogWindow::LaunchOptions o;
    auto* selector = new AudioDeviceSelectorComponent (engine.deviceManager, 0, 0, 2, 2, false, false, true, false);
    selector->setSize (540, 420);
    o.content.setOwned (selector);
    o.dialogTitle = "Audio Settings  (use 48000 Hz)";
    o.dialogBackgroundColour = CM::panel2;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.launchAsync();
}

File MainComponent::mastersFolderForSong() const
{
    return hub.getHubFolder().getChildFile ("Masters").getChildFile (File::createLegalFileName (engine.getSongName()));
}

void MainComponent::renderStereoMaster()
{
    if (engine.getTracks().empty())
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Nothing to render", "Load a song from the Stem Hub first.");
        return;
    }
    const auto song = File::createLegalFileName (engine.getSongName());
    auto out = mastersFolderForSong().getChildFile (song + " - Stereo Master.wav");

    closeAllPluginWindows();
    engine.suspendAudio();
    Component::SafePointer<MainComponent> safe (this);
    auto* job = new RenderJob (engine, out, autoMaster.getToggleState(), [safe, out] (bool ok, String report)
    {
        if (safe == nullptr) return;
        safe->engine.resumeAudio();
        safe->master.syncFromEngine();
        safe->status.setText (ok ? "Stereo master saved: " + out.getFullPathName() : "Render stopped.", dontSendNotification);
        AlertWindow::showMessageBoxAsync (ok ? MessageBoxIconType::InfoIcon : MessageBoxIconType::WarningIcon,
                                          ok ? "Stereo master rendered" : "Render", report);
    });
    job->launchThread();
}

String MainComponent::deliveryReport (const File& f)
{
    auto info = WavInfo::read (f);
    if (! info.ok)
        return f.getFileName() + "\n\n" + info.error;

    auto mark = [] (bool ok) { return ok ? String ("[OK]  ") : String ("[FIX] "); };
    String r;
    r << f.getFileName() << "\n\n";
    r << mark (info.sampleRate == 48000.0) << "Sample rate: " << String (info.sampleRate, 0) << " Hz (needs 48000)\n";
    r << mark (info.bits == 24) << "Bit depth: " << info.bits << "-bit (needs 24)\n";
    r << "Channels: " << info.channels << ",  container: " << info.container << "\n";
    r << mark (info.frames > 0) << "Length: " << String (info.seconds(), 3) << " s  (" << String (info.frames) << " samples)\n";
    r << "File size: " << File::descriptionOfSizeInBytes (f.getSize()) << "\n";

    if (info.channels > 2)
    {
        r << "\nAtmos checks:\n";
        r << mark (info.isAdm()) << "ADM metadata (axml + chna chunks): " << (info.isAdm() ? "present" : "MISSING - this isn't an ADM BWF") << "\n";
        r << "Loudness: read it in Dolby Atmos Composer Essential (or measure its binaural render). Apple needs <= -18 LKFS and <= -1 dBTP.\n";
    }
    else
    {
        AudioFormatManager fm;
        fm.registerBasicFormats();
        if (std::unique_ptr<AudioFormatReader> reader (fm.createReaderFor (f)); reader != nullptr)
        {
            AudioBuffer<float> buf ((int) reader->numChannels, (int) reader->lengthInSamples);
            reader->read (&buf, 0, buf.getNumSamples(), 0, true, true);
            auto res = LoudnessMeter::measure (buf, reader->sampleRate);
            r << "\nStereo checks:\n";
            r << mark (res.truePeakDb <= -1.0f) << "True peak: " << String (res.truePeakDb, 2) << " dBTP (max -1.0)\n";
            r << mark (std::abs (res.integratedLufs + 14.0f) <= 1.0f) << "Integrated: " << String (res.integratedLufs, 1) << " LUFS (streaming target about -14)\n";
        }
    }

    // Compare length with the stereo master in the same folder
    auto stereo = f.getParentDirectory().findChildFiles (File::findFiles, false, "* - Stereo Master.wav");
    if (stereo.size() > 0 && stereo[0] != f)
    {
        auto s = WavInfo::read (stereo[0]);
        if (s.ok && s.sampleRate > 0)
        {
            const double diffMs = std::abs (info.seconds() - s.seconds()) * 1000.0;
            r << "\n" << mark (diffMs <= 50.0) << "Length vs. " << stereo[0].getFileName() << ": "
              << String (diffMs, 1) << " ms apart (keep them the same length; distributors allow 50 ms at most)\n";
        }
    }
    return r;
}

void MainComponent::deliveryCheck()
{
    auto startDir = engine.getTracks().empty() ? hub.getHubFolder().getChildFile ("Masters") : mastersFolderForSong();
    chooser = std::make_unique<FileChooser> ("Choose a master to check (stereo WAV or Atmos ADM BWF)", startDir, "*.wav");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f.existsAsFile())
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Delivery Check", deliveryReport (f));
    });
}

//==============================================================================
// Atmos Export assistant: CineMast moves the playhead to the exact start and end,
// tells you which Composer button to press at each step, plays the song through
// with post-roll, then checks the file Composer saved.
class AtmosAssistantComponent : public Component, private Timer
{
public:
    AtmosAssistantComponent (MainComponent& o) : owner (o)
    {
        title.setFont (uiFont (16.0f, true));
        title.setColour (Label::textColourId, CM::cyan);
        body.setFont (uiFont (14.0f));
        body.setJustificationType (Justification::topLeft);
        body.setMinimumHorizontalScale (1.0f);
        nextBtn.setColour (TextButton::buttonColourId, CM::green.darker (0.55f));
        nextBtn.onClick = [this] { advance(); };
        backBtn.onClick = [this] { if (step > 0 && step < 3) { --step; enterStep(); } };
        closeBtn.onClick = [this] { owner.closeAtmosAssistant(); };
        for (auto* c : std::initializer_list<Component*> { &title, &body, &nextBtn, &backBtn, &closeBtn }) addAndMakeVisible (c);
        setSize (520, 300);
        enterStep();
    }

    ~AtmosAssistantComponent() override { stopTimer(); }

    void paint (Graphics& g) override
    {
        g.fillAll (CM::panel2);
        auto bar = getLocalBounds().removeFromTop (4).toFloat();
        g.setGradientFill (CM::brandGradient (bar));
        g.fillRect (bar.withWidth (bar.getWidth() * (float) jmin (4, step + 1) / 4.0f));
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (18, 14);
        r.removeFromTop (4);
        title.setBounds (r.removeFromTop (26));
        auto buttons = r.removeFromBottom (32);
        closeBtn.setBounds (buttons.removeFromLeft (90));
        nextBtn.setBounds (buttons.removeFromRight (170));
        buttons.removeFromRight (8);
        backBtn.setBounds (buttons.removeFromRight (90));
        r.removeFromBottom (8);
        body.setBounds (r);
    }

private:
    MainComponent& owner;
    Label title, body;
    TextButton nextBtn, backBtn { "Back" }, closeBtn { "Close" };
    int step = 0;
    Time exportStarted;
    bool sawPlaying = false;

    Engine& engine() { return owner.engine; }
    String endTime() const { return String ((double) owner.engine.getSongLength() / Engine::projectRate, 3) + " s"; }
    File atmosFile() const
    {
        const auto song = File::createLegalFileName (owner.engine.getSongName());
        return owner.mastersFolderForSong().getChildFile (song + " - Atmos ADM.wav");
    }

    void enterStep()
    {
        stopTimer();
        backBtn.setVisible (step == 1 || step == 2);
        nextBtn.setEnabled (true);
        switch (step)
        {
            case 0:
                engine().stop();
                engine().seek (0);
                title.setText ("Step 1 of 4  -  Set the start", dontSendNotification);
                body.setText ("CineMast is now at 0:00.000.\n\nIn Composer Essential, click the button that sets the export START "
                              "to the current position.\n\nThen click Next.", dontSendNotification);
                nextBtn.setButtonText ("Next");
                break;
            case 1:
                engine().stop();
                engine().seek (engine().getSongLength());
                title.setText ("Step 2 of 4  -  Set the end", dontSendNotification);
                body.setText ("CineMast is now at the exact end of the song (" + endTime() + ", the same length as your stereo master).\n\n"
                              "In Composer Essential, click the button that sets the export END to the current position.\n\nThen click Next.",
                              dontSendNotification);
                nextBtn.setButtonText ("Next");
                break;
            case 2:
            {
                engine().stop();
                engine().seek (0);
                owner.mastersFolderForSong().createDirectory();
                SystemClipboard::copyTextToClipboard (atmosFile().getFullPathName());
                title.setText ("Step 3 of 4  -  Choose the file", dontSendNotification);
                body.setText ("Click Export in Composer Essential.\n\nWhen it asks where to save, paste (Ctrl+V) into the file name box. "
                              "CineMast has copied this for you:\n" + atmosFile().getFullPathName() + "\n\n"
                              "When Composer shows that it's ready, click Start Export.", dontSendNotification);
                nextBtn.setButtonText ("Start Export");
                break;
            }
            case 3:
                exportStarted = Time::getCurrentTime();
                sawPlaying = false;
                engine().seek (0);
                engine().play();
                title.setText ("Step 4 of 4  -  Exporting", dontSendNotification);
                body.setText ("Playing the song through for Composer Essential. Leave everything alone until it finishes.\n\n"
                              "CineMast keeps playing 2 seconds past the end so Composer can finish writing the file.", dontSendNotification);
                nextBtn.setButtonText ("Exporting...");
                nextBtn.setEnabled (false);
                startTimer (200);
                break;
            default:
                break;
        }
    }

    void advance()
    {
        if (step < 3) { ++step; enterStep(); }
        else if (step == 4) owner.closeAtmosAssistant();
    }

    void timerCallback() override
    {
        const bool playing = engine().transport.playing.load();
        if (playing) { sawPlaying = true; return; }
        if (! sawPlaying) return;
        stopTimer();
        finish();
    }

    void finish()
    {
        step = 4;
        backBtn.setVisible (false);
        nextBtn.setEnabled (true);
        nextBtn.setButtonText ("Done");
        title.setText ("Export finished", dontSendNotification);

        // Give Composer a moment to finish writing, then check the newest WAV it saved
        Component::SafePointer<AtmosAssistantComponent> safe (this);
        Timer::callAfterDelay (1500, [safe]
        {
            if (safe == nullptr) return;
            File newest;
            for (auto& f : safe->owner.mastersFolderForSong().findChildFiles (File::findFiles, false, "*.wav"))
                if (f.getLastModificationTime() >= safe->exportStarted - RelativeTime::seconds (5)
                    && ! f.getFileName().contains ("Stereo Master")
                    && (newest == File() || f.getLastModificationTime() > newest.getLastModificationTime()))
                    newest = f;

            if (newest == File())
            {
                safe->body.setText ("CineMast couldn't find a new file in " + safe->owner.mastersFolderForSong().getFullPathName()
                                    + ".\n\nIf Composer saved it somewhere else, use Delivery Check on it.", dontSendNotification);
                return;
            }
            safe->body.setText ("Saved: " + newest.getFileName() + " (" + File::descriptionOfSizeInBytes (newest.getSize())
                                + ").\n\nThe full Delivery Check report is open.", dontSendNotification);
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Atmos Delivery Check", safe->owner.deliveryReport (newest));
        });
    }
};

void MainComponent::openAtmosAssistant()
{
    if (engine.getTracks().empty())
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Atmos Export", "Load a song from the Stem Hub first.");
        return;
    }

    int composerSlot = -1;
    for (int s = 0; s < Engine::numSlots; ++s)
        if (auto n = engine.getInsertNode (-1, s))
            if (n->getProcessor()->getName().containsIgnoreCase ("Composer")) composerSlot = s;

    if (composerSlot < 0)
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Atmos Export",
            "Put Dolby Atmos Composer Essential on a Master insert first, and Dolby Atmos Beam Essential on the tracks you want in the Atmos mix.");
        return;
    }

    openPluginWindow (-1, composerSlot);   // the Composer window you'll click in

    if (atmosWindow != nullptr) { atmosWindow->toFront (true); return; }
    struct AssistantWindow : public DocumentWindow
    {
        AssistantWindow (const String& t, MainComponent& o) : DocumentWindow (t, CM::panel2, DocumentWindow::closeButton), owner (o) {}
        void closeButtonPressed() override { owner.closeAtmosAssistant(); }
        MainComponent& owner;
    };
    auto* w = new AssistantWindow ("Atmos Export  -  " + engine.getSongName(), *this);
    w->setUsingNativeTitleBar (true);
    w->setContentOwned (new AtmosAssistantComponent (*this), true);
    w->setAlwaysOnTop (true);
    auto area = Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea;
    w->setTopLeftPosition (area.getRight() - w->getWidth() - 30, area.getY() + 80);
    w->setVisible (true);
    atmosWindow.reset (w);
}

void MainComponent::closeAtmosAssistant()
{
    Component::SafePointer<MainComponent> safe (this);
    MessageManager::callAsync ([safe] { if (safe != nullptr) safe->atmosWindow = nullptr; });
}

void MainComponent::setAtmosMode (bool on)
{
    loudnessPanel.atmosMode = on;
    if (on)
    {
        limiterWasOn = engine.limiter().enabled.load();
        engine.limiter().enabled = false;
        renderBtn.setButtonText ("Atmos Export...");
        renderBtn.setTooltip ("Walks you through exporting the Atmos ADM file from Composer Essential, then checks it");
        autoMaster.setEnabled (false);
        status.setText ("Atmos mode: put Dolby Atmos Beam Essential on each track's insert and Composer Essential on a Master insert, "
                        "then click Atmos Export.", dontSendNotification);
    }
    else
    {
        engine.limiter().enabled = limiterWasOn;
        renderBtn.setButtonText ("Render Stereo Master");
        renderBtn.setTooltip ("Render a 48 kHz / 24-bit stereo master into Masters\\<Song>");
        autoMaster.setEnabled (true);
        closeAtmosAssistant();
        status.setText ("Stereo mode.", dontSendNotification);
    }
    master.syncFromEngine();
    engine.meter().resetRequested = true;
}
