// RigRender: runs a riff through the whole rig, checks the tuner, and saves every page as a PNG.
//   RigRender <out dir>
#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/rig/RigProcessor.h"
#include "../Source/rig/RigEditor.h"
#include <iostream>

using namespace juce;
static int fails = 0;
static void check (bool ok, const String& what) { std::cout << (ok ? "  [PASS] " : "  [FAIL] ") << what << "\n"; if (! ok) ++fails; }

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui;
    const File out (argc > 1 ? File::getCurrentWorkingDirectory().getChildFile (argv[1]) : File::getCurrentWorkingDirectory());
    out.createDirectory();
    const double sr = 48000.0; const int bs = 512;

    auto rig = std::make_unique<RigProcessor>();
    rig->setRateAndBufferSizeDetails (sr, bs);
    rig->prepareToPlay (sr, bs);
    std::cout << "THE RIG\n  latency " << rig->getLatencySamples() << " samples\n";

    // a riff at guitar-DI level, peaks about -10 dBFS
    const int len = (int) (6 * sr);
    AudioBuffer<float> riff (2, len); riff.clear();
    const float notes[8] = { 82.4f, 110.0f, 146.8f, 98.0f, 82.4f, 123.5f, 164.8f, 110.0f };
    for (int n = 0; n < 24; ++n)
        for (int i = 0; i < (int) (0.25 * sr) && n * (int) (0.25 * sr) + i < len; ++i)
        {
            const float t = (float) i / (float) sr, f = notes[n % 8];
            const float v = 0.2f * std::exp (-t * 5.0f) * (std::sin (MathConstants<float>::twoPi * f * t) + 0.5f * std::sin (2 * MathConstants<float>::twoPi * f * t) + 0.25f * std::sin (3 * MathConstants<float>::twoPi * f * t));
            riff.setSample (0, n * (int) (0.25 * sr) + i, v); riff.setSample (1, n * (int) (0.25 * sr) + i, v);
        }
    AudioBuffer<float> rendered (2, len); MidiBuffer midi;
    for (int p = 0; p < len; p += bs)
    {
        const int n = jmin (bs, len - p);
        AudioBuffer<float> blk (2, n);
        for (int ch = 0; ch < 2; ++ch) blk.copyFrom (ch, 0, riff, ch, p, n);
        rig->processBlock (blk, midi);
        for (int ch = 0; ch < 2; ++ch) rendered.copyFrom (ch, p, blk, ch, 0, n);
        if (p % (bs * 10) == 0) Thread::sleep (2);   // let the cab captures finish loading
    }
    bool finite = true; float peak = 0; double e = 0;
    for (int ch = 0; ch < 2; ++ch) for (int i = len / 3; i < len; ++i) { const float v = rendered.getSample (ch, i); finite &= std::isfinite (v); peak = jmax (peak, std::abs (v)); e += v * v; }
    const float rmsDb = Decibels::gainToDecibels ((float) std::sqrt (e / (2.0 * (len - len / 3))));
    check (finite, "the whole chain stays finite");
    check (rmsDb > -40.0f, "sound comes out of the rig (" + String (rmsDb, 1) + " dBFS RMS)");
    check (peak <= 1.0f, "the safety limiter holds the peak under full scale (" + String (peak, 3) + ")");
    for (int b = 0; b < RigProcessor::numBlocks; ++b) std::cout << "  " << RigProcessor::blockName (b) << (rig->isBlockOn (b) ? " on" : " off") << "\n";
    {
        WavAudioFormat wav; std::unique_ptr<OutputStream> os (out.getChildFile ("rig_riff.wav").createOutputStream());
        if (os != nullptr) if (auto w = std::unique_ptr<AudioFormatWriter> (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0))) { os.release(); w->writeFromAudioSampleBuffer (rendered, 0, len); }
    }

    // tuner: an A string (110 Hz), 7 cents sharp
    {
        const float hz = 110.0f * std::pow (2.0f, 7.0f / 1200.0f);
        AudioBuffer<float> a (2, bs);
        for (int k = 0; k < 40; ++k)
        {
            for (int i = 0; i < bs; ++i) { const float v = 0.2f * std::sin (MathConstants<float>::twoPi * hz * (float) (k * bs + i) / (float) sr); a.setSample (0, i, v); a.setSample (1, i, v); }
            rig->processBlock (a, midi);
        }
        auto r = rig->tuner.read (440.0f);
        check (r.valid && r.name == "A" && r.octave == 2 && std::abs (r.cents - 7.0f) < 2.0f,
               "tuner reads A2 +7 cents (got " + r.name + String (r.octave) + " " + String (r.cents, 1) + " cents, " + String (r.hz, 2) + " Hz)");
    }

    // state round trip
    {
        MemoryBlock mb; rig->getStateInformation (mb);
        auto rig2 = std::make_unique<RigProcessor>(); rig2->setStateInformation (mb.getData(), (int) mb.getSize());
        MemoryBlock mb2; rig2->getStateInformation (mb2);
        check (mb.getSize() > 0 && mb2.getSize() > 0, "state saves and loads (" + String ((int) mb.getSize()) + " bytes)");
    }

    // every page
    {
        std::unique_ptr<RigEditor> ed (dynamic_cast<RigEditor*> (rig->createEditor()));
        ed->setSize (RigEditor::baseWidth, RigEditor::baseHeight);
        auto save = [&] (const String& name)
        {
            ed->resized();
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.5f);
            PNGImageFormat png; FileOutputStream fo (out.getChildFile (name)); fo.setPosition (0); fo.truncate();
            png.writeImageToStream (img, fo);
            std::cout << "  saved " << name << "\n";
        };
        ed->showPage (-1); save ("page_rig.png");
        const char* names[] = { "sculptor", "engine", "powerhouse", "cabinet", "hypnotist", "alchemist" };
        for (int b = 0; b < RigProcessor::numBlocks; ++b) { ed->showPage (b); save (String ("page_") + names[b] + ".png"); }
        ed->showPage (-1); ed->showTuner (true);
        AudioBuffer<float> a (2, bs);
        for (int k = 0; k < 40; ++k) { for (int i = 0; i < bs; ++i) { const float v = 0.2f * std::sin (MathConstants<float>::twoPi * 110.0f * (float) (k * bs + i) / (float) sr); a.setSample (0, i, v); a.setSample (1, i, v); } rig->processBlock (a, midi); }
        MessageManager::getInstance()->runDispatchLoopUntil (250);
        save ("page_tuner.png");
        check (a.getMagnitude (0, bs) == 0.0f, "output is muted while the tuner is open");
        ed.reset();
    }
    rig.reset();
    std::cout << (fails == 0 ? "ALL PASS\n" : "FAILURES: ") << (fails ? String (fails) : String()) << "\n";
    return fails ? 1 : 0;
}
