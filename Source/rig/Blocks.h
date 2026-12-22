#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
// One factory per pedal. Each lives in its own namespace (see wrap/Wrap*.cpp).
namespace rig_sculptor   { std::unique_ptr<juce::AudioProcessor> make(); }
namespace rig_engine     { std::unique_ptr<juce::AudioProcessor> make(); }
namespace rig_powerhouse { std::unique_ptr<juce::AudioProcessor> make(); }
namespace rig_cabinet    { std::unique_ptr<juce::AudioProcessor> make(); }
namespace rig_hypnotist  { std::unique_ptr<juce::AudioProcessor> make(); }
namespace rig_alchemist  { std::unique_ptr<juce::AudioProcessor> make(); }
