#include "MainComponent.h"

class CineMastApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "CineMast"; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise (const juce::String&) override
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "CineMast";
        o.folderName = "Shaud Mighty" + juce::File::getSeparatorString() + "CineMast";
        o.filenameSuffix = ".settings";
        o.osxLibrarySubFolder = "Application Support";
        props.setStorageParameters (o);

        juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);
        mainWindow = std::make_unique<MainWindow> (props);
    }

    void shutdown() override
    {
        mainWindow = nullptr;
        props.closeFiles();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    void systemRequestedQuit() override { quit(); }
    void anotherInstanceStarted (const juce::String&) override {}

    class MainWindow : public juce::DocumentWindow
    {
    public:
        explicit MainWindow (juce::ApplicationProperties& props)
            : DocumentWindow ("CineMast by Shaud Mighty", CM::bg, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent (props), true);
            setResizable (true, true);
            setResizeLimits (1000, 600, 6000, 4000);

            // Fit the screen CineMast opens on: maximise on smaller laptop screens
            auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea;
            const int w = juce::jmin (1440, area.getWidth() - 40);
            const int h = juce::jmin (900, area.getHeight() - 60);
            centreWithSize (w, h);
            setVisible (true);
            if (area.getWidth() < 1500 || area.getHeight() < 960)
                setFullScreen (true);
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };

private:
    CineMastLookAndFeel lookAndFeel;
    juce::ApplicationProperties props;
    std::unique_ptr<MainWindow> mainWindow;
};

START_JUCE_APPLICATION (CineMastApplication)
