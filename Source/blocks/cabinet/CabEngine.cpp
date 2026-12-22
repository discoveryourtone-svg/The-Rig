#include "CabEngine.h"

using namespace juce;

CabEngine::MicShape CabEngine::micShape (float d, bool ribbon)
{
    d = jlimit (0.0f, 1.0f, d);
    MicShape s;
    // Close mics pick up extra bass (proximity effect); backing off loses it and a little air.
    s.lowGainDb  = (2.0f - 3.5f * d) + (ribbon ? 1.5f : 0.0f);
    s.highGainDb = -3.5f * d + (ribbon ? -4.5f : 0.0f);
    s.highShelfHz = ribbon ? 3500.0f : 4500.0f;
    // Further back, the bounce off the floor arrives later and louder.
    s.reflectionMs   = 0.6f + 2.4f * d;
    s.reflectionGain = 0.35f * d;
    return s;
}

void CabEngine::prepare (const dsp::ProcessSpec& spec)
{
    sampleRate  = spec.sampleRate;
    maxBlock    = (int) spec.maximumBlockSize;
    numChannels = (int) spec.numChannels;

    applyPendingLoads();   // prepare() never overlaps processing, so loading here is safe too
    centre.prepare (spec);
    edge.prepare (spec);
    user.prepare (spec);
    lowShelf.state  = dsp::IIR::Coefficients<float>::makeLowShelf  (sampleRate, 170.0f, 0.7f, 1.0f);
    highShelf.state = dsp::IIR::Coefficients<float>::makeHighShelf (sampleRate, 4500.0f, 0.7f, 1.0f);
    positionShelf.state = dsp::IIR::Coefficients<float>::makeHighShelf (sampleRate, CabLibrary::positionShelfHz, 0.7f, 1.0f);
    lowShelf.prepare (spec);
    highShelf.prepare (spec);
    positionShelf.prepare (spec);
    reflection.prepare (spec);
    reflection.setMaximumDelayInSamples ((int) (sampleRate * 0.01) + 2);

    lowCut.prepare (spec);
    lowCut.setType (dsp::StateVariableTPTFilterType::highpass);
    highCut.prepare (spec);
    highCut.setType (dsp::StateVariableTPTFilterType::lowpass);

    room.prepare (spec);
    output.prepare (spec);
    output.setRampDurationSeconds (0.05);

    edgeBuf.setSize (numChannels, maxBlock);
    userBuf.setSize (numChannels, maxBlock);

    for (auto* v : { &posMix, &ownMix, &reflGain, &reflDelay })
        v->reset (sampleRate, 0.03);
    lowCutHz.reset (sampleRate, 0.05);
    highCutHz.reset (sampleRate, 0.05);

    prepared = true;
    setSettings (settings);
    reset();
}

void CabEngine::reset()
{
    centre.reset(); edge.reset(); user.reset();
    lowShelf.reset(); highShelf.reset(); positionShelf.reset(); reflection.reset();
    lowCut.reset(); highCut.reset(); room.reset(); output.reset();

    posMix.setCurrentAndTargetValue (settings.micPos);
    ownMix.setCurrentAndTargetValue (settings.cab == CabLibrary::ownIR ? 1.0f : 0.0f);
    lowCutHz.setCurrentAndTargetValue (settings.lowCutHz);
    highCutHz.setCurrentAndTargetValue (settings.highCutHz);
    updateMicFilters (true);
    updatePositionFilter (true);
    reflGain.setCurrentAndTargetValue (currentShape.reflectionGain);
    reflDelay.setCurrentAndTargetValue (currentShape.reflectionMs);
    updateCutFilters();
}

//==============================================================================
CabEngine::~CabEngine()
{
    delete pendingUser.exchange (nullptr);
    freeSpent();
}

void CabEngine::freeSpent()
{
    for (auto& slot : spentUser)
        delete slot.exchange (nullptr);
}

void CabEngine::requestUserIR (const CabLibrary::IR& ir)
{
    if (ir.buffer.getNumSamples() == 0) return;
    auto* p = new PendingIR();
    p->buffer.makeCopyOf (ir.buffer);
    p->sampleRate = ir.sampleRate;
    p->stereo = ir.buffer.getNumChannels() > 1;

    const ScopedLock sl (requestLock);
    freeSpent();
    delete pendingUser.exchange (p);   // an older request that never got used
}

void CabEngine::requestClearUserIR()
{
    auto* p = new PendingIR();
    p->buffer.setSize (1, 1);
    p->buffer.setSample (0, 0, 1.0f);
    p->isClear = true;

    const ScopedLock sl (requestLock);
    freeSpent();
    delete pendingUser.exchange (p);
}

void CabEngine::applyPendingLoads() noexcept
{
    const int cab = requestedCab.load();
    if (isPositiveAndBelow (cab, CabLibrary::numBuiltIn) && cab != loadedCab)
    {
        auto c = CabLibrary::getWav (cab, false);
        auto e = CabLibrary::getWav (cab, true);
        if (c.data != nullptr && e.data != nullptr)
        {
            // Pointer-only requests: nothing is copied or allocated here.
            centre.loadImpulseResponse (c.data, (size_t) c.size, Conv::Stereo::no, Conv::Trim::no, 0, Conv::Normalise::yes);
            edge.loadImpulseResponse   (e.data, (size_t) e.size, Conv::Stereo::no, Conv::Trim::no, 0, Conv::Normalise::yes);
        }
        loadedCab = cab;
    }

    if (auto* p = pendingUser.exchange (nullptr))
    {
        // The samples move into the convolution's own queue; the shell goes back to be freed.
        user.loadImpulseResponse (std::move (p->buffer), p->sampleRate,
                                  p->stereo ? Conv::Stereo::yes : Conv::Stereo::no,
                                  p->isClear ? Conv::Trim::no : Conv::Trim::yes,
                                  p->isClear ? Conv::Normalise::no : Conv::Normalise::yes);
        for (auto& slot : spentUser)
        {
            PendingIR* expected = nullptr;
            if (slot.compare_exchange_strong (expected, p)) { p = nullptr; break; }
        }
        jassert (p == nullptr);   // all slots full can't happen with requests made one at a time
    }
}

//==============================================================================
void CabEngine::setSettings (const Settings& s) noexcept
{
    settings = s;
    if (isPositiveAndBelow (s.cab, CabLibrary::numBuiltIn))
        requestedCab.store (s.cab);
    if (! prepared) return;
    posMix.setTargetValue (jlimit (0.0f, 1.0f, s.micPos));
    ownMix.setTargetValue (s.cab == CabLibrary::ownIR ? 1.0f : 0.0f);
    lowCutHz.setTargetValue (jlimit (20.0f, 500.0f, s.lowCutHz));
    highCutHz.setTargetValue (jlimit (1500.0f, (float) jmin (20000.0, sampleRate * 0.45), s.highCutHz));
    output.setGainDecibels (s.outputDb + makeupDb);

    dsp::Reverb::Parameters rp;
    rp.roomSize   = 0.30f;
    rp.damping    = 0.55f;
    rp.width      = 1.0f;
    rp.wetLevel   = 0.55f * jlimit (0.0f, 1.0f, s.room);
    rp.dryLevel   = 1.0f;
    rp.freezeMode = 0.0f;
    room.setParameters (rp);
    room.setEnabled (s.room > 0.001f);
}

void CabEngine::updateMicFilters (bool force)
{
    if (! force && settings.micDist == shapeDist && settings.ribbon == shapeRibbon) return;
    shapeDist = settings.micDist;
    shapeRibbon = settings.ribbon;
    currentShape = micShape (shapeDist, shapeRibbon);

    using AC = dsp::IIR::ArrayCoefficients<float>;
    *lowShelf.state  = AC::makeLowShelf  (sampleRate, currentShape.lowShelfHz, 0.7f, Decibels::decibelsToGain (currentShape.lowGainDb));
    *highShelf.state = AC::makeHighShelf (sampleRate, currentShape.highShelfHz, 0.7f, Decibels::decibelsToGain (currentShape.highGainDb));
    reflGain.setTargetValue (currentShape.reflectionGain);
    reflDelay.setTargetValue (currentShape.reflectionMs);
}

void CabEngine::updatePositionFilter (bool force)
{
    // Cabs whose two captures sound alike get extra darkening towards the edge.
    const float p = posMix.getCurrentValue();
    const int cab = loadedCab;
    if (! force && std::abs (p - shownPos) < 0.002f && cab == shownTiltCab) return;
    shownPos = p;
    shownTiltCab = cab;
    const float gainDb = -p * CabLibrary::positionTiltDb (cab);
    *positionShelf.state = dsp::IIR::ArrayCoefficients<float>::makeHighShelf (sampleRate, CabLibrary::positionShelfHz, 0.7f,
                                                                               Decibels::decibelsToGain (gainDb));
}

void CabEngine::updateCutFilters()
{
    lowCut.setCutoffFrequency (lowCutHz.getCurrentValue());
    highCut.setCutoffFrequency (highCutHz.getCurrentValue());
}

//==============================================================================
void CabEngine::process (AudioBuffer<float>& buffer) noexcept
{
    if (! prepared) return;
    applyPendingLoads();
    const int n  = buffer.getNumSamples();
    const int ch = jmin (buffer.getNumChannels(), numChannels);
    if (n == 0 || ch == 0) return;

    if (n > maxBlock)   // hosts shouldn't, but split rather than allocate
    {
        for (int pos = 0; pos < n; pos += maxBlock)
        {
            const int len = jmin (maxBlock, n - pos);
            AudioBuffer<float> view (buffer.getArrayOfWritePointers(), ch, pos, len);
            process (view);
        }
        return;
    }

    const bool needUser    = ownMix.getCurrentValue() > 0.0f || ownMix.getTargetValue() > 0.0f;
    const bool needBuiltIn = ownMix.getCurrentValue() < 1.0f || ownMix.getTargetValue() < 1.0f;

    auto block = dsp::AudioBlock<float> (buffer).getSubsetChannelBlock (0, (size_t) ch);

    if (needUser)
    {
        for (int c = 0; c < ch; ++c) userBuf.copyFrom (c, 0, buffer, c, 0, n);
        auto ub = dsp::AudioBlock<float> (userBuf).getSubsetChannelBlock (0, (size_t) ch).getSubBlock (0, (size_t) n);
        user.process (dsp::ProcessContextReplacing<float> (ub));
    }

    if (needBuiltIn)
    {
        // Two mic positions on the same speaker, blended.
        for (int c = 0; c < ch; ++c) edgeBuf.copyFrom (c, 0, buffer, c, 0, n);
        auto eb = dsp::AudioBlock<float> (edgeBuf).getSubsetChannelBlock (0, (size_t) ch).getSubBlock (0, (size_t) n);
        centre.process (dsp::ProcessContextReplacing<float> (block));
        edge.process (dsp::ProcessContextReplacing<float> (eb));

        for (int i = 0; i < n; ++i)
        {
            const float p = posMix.getNextValue();
            for (int c = 0; c < ch; ++c)
            {
                auto* d = buffer.getWritePointer (c);
                d[i] = (1.0f - p) * d[i] + p * edgeBuf.getSample (c, i);
            }
        }

        // The mic model: type and distance.
        updateMicFilters (false);
        updatePositionFilter (false);
        lowShelf.process (dsp::ProcessContextReplacing<float> (block));
        highShelf.process (dsp::ProcessContextReplacing<float> (block));
        positionShelf.process (dsp::ProcessContextReplacing<float> (block));

        const float msToSamples = (float) sampleRate * 0.001f;
        for (int i = 0; i < n; ++i)
        {
            const float g = reflGain.getNextValue();
            const float delay = reflDelay.getNextValue() * msToSamples;
            for (int c = 0; c < ch; ++c)
            {
                auto* d = buffer.getWritePointer (c);
                reflection.pushSample (c, d[i]);
                d[i] += g * reflection.popSample (c, delay);
            }
        }
    }

    if (needUser)
    {
        if (! needBuiltIn)
        {
            for (int c = 0; c < ch; ++c) buffer.copyFrom (c, 0, userBuf, c, 0, n);
            ownMix.skip (n);
        }
        else
        {
            for (int i = 0; i < n; ++i)
            {
                const float o = ownMix.getNextValue();
                for (int c = 0; c < ch; ++c)
                {
                    auto* d = buffer.getWritePointer (c);
                    d[i] = (1.0f - o) * d[i] + o * userBuf.getSample (c, i);
                }
            }
        }
    }
    else
    {
        ownMix.skip (n);
    }

    // Clean-up filters: smoothed cutoffs, updated in short steps.
    const int step = 32;
    for (int pos = 0; pos < n; pos += step)
    {
        const int len = jmin (step, n - pos);
        lowCutHz.skip (len);
        highCutHz.skip (len);
        updateCutFilters();
        auto sub = block.getSubBlock ((size_t) pos, (size_t) len);
        lowCut.process (dsp::ProcessContextReplacing<float> (sub));
        highCut.process (dsp::ProcessContextReplacing<float> (sub));
    }

    if (room.isEnabled())
        room.process (dsp::ProcessContextReplacing<float> (block));

    output.process (dsp::ProcessContextReplacing<float> (block));
}
