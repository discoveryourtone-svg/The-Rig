// The Alchemist block, compiled inside its own namespace.
#include "../rig/RigCommon.h"
#include "AlchemistAssets.h"
#include "../rig/Blocks.h"
#include "../rig/Gear.h"

namespace rig_alchemist
{
#include "../blocks/alchemist/PluginProcessor.cpp"
#include "../blocks/alchemist/PluginEditor.cpp"
#include "../blocks/alchemist/DytLookAndFeel.cpp"
#include "../blocks/alchemist/Licence.cpp"
#include "../blocks/alchemist/ActivationPanel.cpp"

#include "../pages/AlchemistPage.cpp"

std::unique_ptr<juce::AudioProcessor> make() { return std::make_unique<AlchemistProcessor>(); }
}
