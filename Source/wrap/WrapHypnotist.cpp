// The Hypnotist block, compiled inside its own namespace.
#include "../rig/RigCommon.h"
#include "HypnotistAssets.h"
#include "../rig/Blocks.h"
#include "../rig/Gear.h"

namespace rig_hypnotist
{
#include "../blocks/hypnotist/PluginProcessor.cpp"
#include "../blocks/hypnotist/PluginEditor.cpp"
#include "../blocks/hypnotist/DytLookAndFeel.cpp"
#include "../blocks/hypnotist/Licence.cpp"
#include "../blocks/hypnotist/ActivationPanel.cpp"

#include "../pages/HypnotistPage.cpp"

std::unique_ptr<juce::AudioProcessor> make() { return std::make_unique<HypnotistProcessor>(); }
}
