#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
// make() builds the sound, makePage() builds its screen in The Rig (the Powerhouse keeps its own).
// One factory per pedal. Each lives in its own namespace (see wrap/Wrap*.cpp).
namespace rig_sculptor   { std::unique_ptr<juce::AudioProcessor> make(); std::unique_ptr<juce::Component> makePage (juce::AudioProcessor&); }
namespace rig_engine     { std::unique_ptr<juce::AudioProcessor> make(); std::unique_ptr<juce::Component> makePage (juce::AudioProcessor&); }
namespace rig_powerhouse { std::unique_ptr<juce::AudioProcessor> make(); }
namespace rig_cabinet    { std::unique_ptr<juce::AudioProcessor> make(); std::unique_ptr<juce::Component> makePage (juce::AudioProcessor&); }
namespace rig_hypnotist  { std::unique_ptr<juce::AudioProcessor> make(); std::unique_ptr<juce::Component> makePage (juce::AudioProcessor&); }
namespace rig_alchemist  { std::unique_ptr<juce::AudioProcessor> make(); std::unique_ptr<juce::Component> makePage (juce::AudioProcessor&); }
