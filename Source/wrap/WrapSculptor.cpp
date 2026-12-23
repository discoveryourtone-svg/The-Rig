// The Sculptor block, compiled inside its own namespace.
#include "../rig/RigCommon.h"
#include "SculptorAssets.h"
#include "../rig/Blocks.h"
#include "../rig/Gear.h"

namespace rig_sculptor
{
#include "../blocks/sculptor/PluginProcessor.cpp"
#include "../blocks/sculptor/PluginEditor.cpp"
#include "../blocks/sculptor/DytLookAndFeel.cpp"
#include "../blocks/sculptor/Licence.cpp"
#include "../blocks/sculptor/ActivationPanel.cpp"

#include "../pages/SculptorPage.cpp"

std::unique_ptr<juce::AudioProcessor> make() { return std::make_unique<SculptorProcessor>(); }
}
