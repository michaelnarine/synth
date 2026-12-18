#include "MainComponent.h"

namespace synth
{
class Application : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override          { return false; }

    void initialise (const juce::String&) override
    {
        Session::Options options;
        options.dataFolder = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                                 .getChildFile ("Application Support/synth");
        session = std::make_unique<Session> (options);
        window = std::make_unique<Window> (getApplicationName(), *session);
    }

    void shutdown() override
    {
        window.reset();

        if (session != nullptr)
            session->save();

        session.reset();
    }

private:
    struct Window : public juce::DocumentWindow
    {
        Window (const juce::String& name, Session& sessionToShow)
            : DocumentWindow (name,
                              juce::LookAndFeel::getDefaultLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId),
                              DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent (sessionToShow), true);
            setResizable (true, false);
            setResizeLimits (900, 560, 4000, 3000);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        void closeButtonPressed() override { JUCEApplication::getInstance()->systemRequestedQuit(); }
    };

    std::unique_ptr<Session> session;
    std::unique_ptr<Window> window;
};
} // namespace synth

START_JUCE_APPLICATION (synth::Application)
