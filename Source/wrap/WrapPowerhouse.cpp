// The Powerhouse block, compiled inside its own namespace.
#include "../rig/RigCommon.h"
#include "PowerhouseAssets.h"
#include "../rig/Blocks.h"

namespace rig_powerhouse
{
#include "../blocks/powerhouse/PluginProcessor.cpp"
#include "../blocks/powerhouse/PluginEditor.cpp"
#include "../blocks/powerhouse/AmpEngine.cpp"

std::unique_ptr<juce::AudioProcessor> make() { return std::make_unique<PowerhouseProcessor>(); }
}
