#include "View.h"

class LauncherWindow final : public juce::DocumentWindow
{
public:
    explicit LauncherWindow (const juce::String& name)
        : DocumentWindow (name, juce::Colour (0xff0b0d14), DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new nfl::View(), false);
        setResizable (true, false);
        setResizeLimits (1040, 700, 3840, 2160);
        centreWithSize (1280, 820);
        setVisible (true);
        if (auto* content = getContentComponent()) content->grabKeyboardFocus();
    }

    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
};

class LauncherApp final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override          { return false; }

    void initialise (const juce::String& commandLine) override
    {
        const auto args = juce::StringArray::fromTokens (commandLine, true);
        const int snapshot = args.indexOf ("--snapshot");
        if (snapshot >= 0 && snapshot + 1 < args.size())
        {
            nfl::View view;
            view.writeSnapshots (juce::File (args[snapshot + 1].unquoted()));
            quit();
            return;
        }
        window = std::make_unique<LauncherWindow> (getApplicationName());
    }

    void shutdown() override { window.reset(); }
    void systemRequestedQuit() override { quit(); }

private:
    std::unique_ptr<LauncherWindow> window;
};

START_JUCE_APPLICATION (LauncherApp)
