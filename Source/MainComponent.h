#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"
#include "Theme.h"

//==============================================================================
class LevelMeter : public juce::Component
{
public:
    void setLevels (float l, float r)
    {
        levelL = juce::jmax (l, levelL * 0.86f);
        levelR = juce::jmax (r, levelR * 0.86f);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (CM::bg);
        g.fillRoundedRectangle (r, 2.0f);
        auto half = r.reduced (1.0f).withWidth ((r.getWidth() - 3.0f) / 2.0f);
        drawBar (g, half, levelL);
        drawBar (g, half.translated (half.getWidth() + 1.0f, 0.0f), levelR);
    }

private:
    float levelL = 0, levelR = 0;

    static float toProportion (float gain)
    {
        const float db = juce::Decibels::gainToDecibels (gain, -60.0f);
        return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f); // -60 .. +6 dB
    }

    void drawBar (juce::Graphics& g, juce::Rectangle<float> r, float level)
    {
        const float p = toProportion (level);
        juce::ColourGradient grad (CM::green, 0, r.getBottom(), CM::hot, 0, r.getY(), false);
        grad.addColour (toProportion (juce::Decibels::decibelsToGain (-18.0f)), CM::cyan);
        grad.addColour (toProportion (juce::Decibels::decibelsToGain (-6.0f)), CM::orange);
        g.setGradientFill (grad);
        g.fillRect (r.withTop (r.getBottom() - r.getHeight() * p));
    }
};

//==============================================================================
// One insert slot. Callback: (track, slot)
class InsertSlotButton : public juce::TextButton
{
public:
    InsertSlotButton() { setColour (juce::TextButton::buttonColourId, CM::panel2); }
    void setPluginName (const juce::String& name, bool bypassed)
    {
        setButtonText (name.isEmpty() ? juce::String ("+ insert") : name);
        setColour (juce::TextButton::textColourOffId, name.isEmpty() ? CM::dim : (bypassed ? CM::dim : CM::cyan));
        setColour (juce::TextButton::buttonColourId, name.isEmpty() ? CM::panel2 : CM::blue);
    }
};

//==============================================================================
class ChannelStrip : public juce::Component
{
public:
    ChannelStrip (int idx, Engine& e, std::function<void (int, int)> onInsert, std::function<void (int)> onSelect);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override { if (onSelectCb) onSelectCb (index); }
    void refreshSlots();
    void updateMeter();
    void syncFromParams();
    void setSelected (bool s) { selected = s; repaint(); }

    int index;

private:
    Engine& engine;
    std::function<void (int, int)> onInsertCb;
    std::function<void (int)> onSelectCb;
    juce::Label name;
    std::array<InsertSlotButton, Engine::numSlots> slots;
    juce::Slider pan { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::Slider fader { juce::Slider::LinearVertical, juce::Slider::TextBoxBelow };
    juce::TextButton mute { "M" }, solo { "S" };
    LevelMeter meter;
    bool selected = false;
    TrackParams& params() { return *engine.getTracks()[(size_t) index].params; }
};

//==============================================================================
class MasterStrip : public juce::Component
{
public:
    MasterStrip (Engine& e, std::function<void (int, int)> onInsert);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refreshSlots();
    void updateMeter();
    void syncFromEngine();

    juce::ToggleButton limiterOn { "Limiter" };

private:
    Engine& engine;
    std::function<void (int, int)> onInsertCb;
    std::array<InsertSlotButton, Engine::numSlots> slots;
    juce::Slider fader { juce::Slider::LinearVertical, juce::Slider::TextBoxBelow };
    juce::Slider drive { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
    juce::Slider ceiling { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
    juce::Label driveLabel { {}, "Drive" }, ceilingLabel { {}, "Ceiling" }, grLabel;
    LevelMeter meter;
};

//==============================================================================
// EQ + compressor for the selected channel
class ChannelPanel : public juce::Component
{
public:
    ChannelPanel();
    void paint (juce::Graphics&) override;
    void resized() override;
    void bind (std::shared_ptr<TrackParams> p, const juce::String& trackName);

private:
    struct Knob { juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow }; juce::Label label; };
    std::array<Knob, 7> knobs;
    std::shared_ptr<TrackParams> params;
    juce::String title { "CHANNEL" };
    void setupKnob (int i, const juce::String& name, double lo, double hi, double def, const juce::String& suffix, double mid = 0);
};

//==============================================================================
class LoudnessPanel : public juce::Component
{
public:
    explicit LoudnessPanel (Engine& e);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update() { repaint(); }
    bool atmosMode = false;

private:
    Engine& engine;
    juce::TextButton resetBtn { "Reset" };
};

//==============================================================================
class HubPanel : public juce::Component, private juce::ListBoxModel
{
public:
    HubPanel();
    void paint (juce::Graphics&) override;
    void resized() override;
    void setHubFolder (const juce::File& f);
    void refresh();
    juce::File getHubFolder() const { return hub; }
    juce::File getSongsFolder() const;
    juce::File getSelectedSong() const;

    std::function<void (const juce::File&)> onLoadSong;
    std::function<void()> onChangeFolder;

private:
    juce::File hub;
    juce::Array<juce::File> songs;
    juce::ListBox list;
    juce::TextButton loadBtn { "Load Song" }, refreshBtn { "Refresh" }, folderBtn { "Change Hub..." }, openBtn { "Open Folder" };
    juce::Label pathLabel;

    int getNumRows() override { return songs.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
};

//==============================================================================
class PluginWindow : public juce::DocumentWindow
{
public:
    PluginWindow (juce::AudioProcessorGraph::Node::Ptr n, const juce::String& title, std::function<void()> onClose);
    ~PluginWindow() override { clearContentComponent(); }
    void closeButtonPressed() override { if (closeCb) closeCb(); }
private:
    juce::AudioProcessorGraph::Node::Ptr node;
    std::function<void()> closeCb;
};

class AtmosAssistantComponent;

//==============================================================================
class MainComponent : public juce::Component, private juce::Timer, private juce::ChangeListener
{
public:
    explicit MainComponent (juce::ApplicationProperties& props);
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void saveSettings();

private:
    juce::ApplicationProperties& appProps;
    Engine engine;

    // top bar
    juce::TextButton playBtn { "Play" }, stopBtn { "Stop" }, rewindBtn { "|<" };
    juce::Slider position { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::Label timeLabel, songLabel, status;
    juce::TextButton saveBtn { "Save Session" }, openBtn { "Open Session" }, scanBtn { "Scan Plug-ins" },
                     audioBtn { "Audio Settings" }, renderBtn { "Render Stereo Master" }, checkBtn { "Delivery Check" };
    juce::ToggleButton autoMaster { "Auto-master to -14 LUFS" }, atmosMode { "Atmos mode" };

    HubPanel hub;
    juce::Viewport mixerView;
    juce::Component stripHolder;
    std::vector<std::unique_ptr<ChannelStrip>> strips;
    MasterStrip master;
    ChannelPanel channelPanel;
    LoudnessPanel loudnessPanel;

    std::map<juce::uint32, std::unique_ptr<PluginWindow>> pluginWindows;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<juce::DocumentWindow> scanWindow, atmosWindow;
    std::unique_ptr<juce::XmlElement> pendingSession;
    int selectedTrack = -1;
    bool limiterWasOn = true;

    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    void loadSong (const juce::File& folder, std::unique_ptr<juce::XmlElement> sessionToApply = nullptr);
    void songLoaded();
    void rebuildStrips();
    void selectTrack (int index);
    void insertClicked (int track, int slot);
    void choosePlugin (int track, int slot);
    void openPluginWindow (int track, int slot);
    void closePluginWindow (juce::uint32 nodeUid);
    void closeAllPluginWindows();
    void saveSession();
    void openSession();
    void scanPlugins();
    void showAudioSettings();
    void renderStereoMaster();
    void deliveryCheck();
    juce::String deliveryReport (const juce::File&);
    void openAtmosAssistant();
    void closeAtmosAssistant();
    friend class AtmosAssistantComponent;
    void setAtmosMode (bool on);
    void updateTransportButtons();
    juce::File mastersFolderForSong() const;
    juce::String formatTime (juce::int64 samples) const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
