#include <juce_events/juce_events.h>

#include <catch2/catch_session.hpp>

int main (int argc, char* argv[])
{
    const juce::ScopedJuceInitialiser_GUI juceRuntime;
    return Catch::Session().run (argc, argv);
}
