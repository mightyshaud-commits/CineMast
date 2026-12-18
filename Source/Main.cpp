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
            setResizeLimits (1200, 780, 4000, 3000);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };

private:
    CineMastLookAndFeel lookAndFeel;
    juce::ApplicationProperties props;
    std::unique_ptr<MainWindow> mainWindow;
};

START_JUCE_APPLICATION (CineMastApplication)
