#pragma once

#include "CabEngine.h"
#include <vector>

// The "What you're hearing" curve: the real frequency response of the current
// setting, worked out from the same IRs and the same mic model the audio uses.
namespace ResponseModel
{
    constexpr float minHz = 60.0f, maxHz = 12000.0f;

    // dB values at `numPoints` log-spaced frequencies from minHz to maxHz,
    // with the loudest point at +6 dB. Empty if there's nothing to show.
    std::vector<float> compute (const CabEngine::Settings&, const CabLibrary::IR* userIR, int numPoints);

    float hzAt (int index, int numPoints);
}
