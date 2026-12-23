// The Engine block, compiled inside its own namespace.
#include "../rig/RigCommon.h"
#include "EngineAssets.h"
#include "../rig/Blocks.h"
#include "../rig/Gear.h"

namespace rig_engine
{
#include "../blocks/engine/PluginProcessor.cpp"
#include "../blocks/engine/PluginEditor.cpp"
#include "../blocks/engine/DriveEngine.cpp"
#include "../blocks/engine/DytLookAndFeel.cpp"
#include "../blocks/engine/Licence.cpp"
#include "../blocks/engine/ActivationPanel.cpp"

#include "../pages/EnginePage.cpp"

std::unique_ptr<juce::AudioProcessor> make() { return std::make_unique<EngineRoomProcessor>(); }
}
