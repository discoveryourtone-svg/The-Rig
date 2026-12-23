// The Cabinet block, compiled inside its own namespace.
#include "../rig/RigCommon.h"
#include "CabinetAssets.h"
#include "../rig/Blocks.h"
#include "../rig/Gear.h"

namespace rig_cabinet
{
#include "../blocks/cabinet/PluginProcessor.cpp"
#include "../blocks/cabinet/PluginEditor.cpp"
#include "../blocks/cabinet/CabEngine.cpp"
#include "../blocks/cabinet/CabLibrary.cpp"
#include "../blocks/cabinet/ResponseModel.cpp"
#include "../blocks/cabinet/DytLookAndFeel.cpp"

#include "../pages/CabinetPage.cpp"

std::unique_ptr<juce::AudioProcessor> make() { return std::make_unique<CabinetProcessor>(); }
}
