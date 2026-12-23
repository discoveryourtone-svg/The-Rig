// RigRender: runs a riff through the whole rig, checks the tuner, and saves every page as a PNG.
//   RigRender <out dir>
#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/rig/RigProcessor.h"
#include "../Source/rig/RigEditor.h"
#include "../Source/rig/Gear.h"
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
        // about a second of the riff with the screen running, so meters, needles and screens are live
        auto play = [&]
        {
            for (int p = 0, k = 0; k < 100; ++k, p = (p + bs) % (len - bs))
            {
                AudioBuffer<float> blk (2, bs); for (int ch = 0; ch < 2; ++ch) blk.copyFrom (ch, 0, riff, ch, p, bs);
                rig->processBlock (blk, midi); MessageManager::getInstance()->runDispatchLoopUntil (10);
            }
        };
        ed->showPage (-1); save ("page_rig.png");
        const char* names[] = { "sculptor", "engine", "powerhouse", "cabinet", "hypnotist", "alchemist" };
        for (int b = 0; b < RigProcessor::numBlocks; ++b) { ed->showPage (b); play(); save (String ("page_") + names[b] + ".png"); }
        // the pedals on their own, for the home screen (Resources/rig/pedal_*.png)
        for (int b = 0; b < RigProcessor::numBlocks; ++b)
            if (auto* page = dynamic_cast<Gear::PedalPage*> (ed->getScreen (b)))
            {
                auto& ped = page->getPedal();
                auto img = ped.createComponentSnapshot (ped.getLocalBounds(), true, 2.0f);
                FileOutputStream fo (out.getChildFile (String ("pedal_") + names[b] + ".png")); fo.setPosition (0); fo.truncate(); PNGImageFormat().writeImageToStream (img, fo);
            }
        // hands on: click or drag every control where it is on screen, and check the right setting moves
        {
            auto param = [&] (int b, const char* id) -> AudioProcessorParameter*
            { for (auto* p : rig->getBlock (b).getParameters()) if (auto* w = dynamic_cast<AudioProcessorParameterWithID*> (p)) if (w->paramID == id) return p; return nullptr; };
            auto touch = [&] (Component& root, Point<float> at, Point<float> drag, int holdMs)
            {
                auto* c = root.getComponentAt (at.toInt()); if (c == nullptr) return;
                auto src = Desktop::getInstance().getMainMouseSource(); const auto now = Time::getCurrentTime();
                auto ev = [&] (Point<float> p, bool moved) { const auto q = c->getLocalPoint (&root, p); return MouseEvent (src, q, ModifierKeys::leftButtonModifier, 0.5f, 0, 0, 0, 0, c, c, now, c->getLocalPoint (&root, at), now, 1, moved); };
                c->mouseDown (ev (at, false));
                if (holdMs) MessageManager::getInstance()->runDispatchLoopUntil (holdMs);
                if (! drag.isOrigin()) for (int i = 1; i <= 8; ++i) c->mouseDrag (ev (at + drag * ((float) i / 8.0f), true));
                c->mouseUp (ev (at + drag, ! drag.isOrigin()));
                MessageManager::getInstance()->runDispatchLoopUntil (60);
            };
            struct T { int b; const char* id; float x, y, dx, dy; const char* what; };
            const T pedal[] = {
                { 0, "low", 66.5f, 345.5f, 0, -40, "Sculptor LOW" }, { 0, "mid", 184, 345.5f, 0, -40, "Sculptor MID" }, { 0, "high", 301, 345.5f, 0, -40, "Sculptor HIGH" }, { 0, "squeeze", 55.5f, 448, 0, 40, "Sculptor SQUEEZE" },
                { 0, "attack", 141, 448, 0, -40, "Sculptor ATTACK" }, { 0, "blend", 226, 448, 0, 40, "Sculptor BLEND" }, { 0, "level", 312, 448, 0, 40, "Sculptor LEVEL" }, { 0, "engage", 57, 623, 0, 0, "Sculptor ENGAGE" }, { 0, "boost", 310, 623, 0, 0, "Sculptor BOOST" },
                { 1, "level", 57, 377.6f, 0, 40, "Engine VOLUME" }, { 1, "drive", 184, 373.6f, 0, -40, "Engine DRIVE" }, { 1, "tone", 311, 377.6f, 0, 40, "Engine TONE" }, { 1, "mode", 236, 480, 0, 0, "Engine FUZZ" }, { 1, "mode", 184, 508, 0, 0, "Engine DIST" }, { 1, "mode", 134, 480, 0, 0, "Engine OD" }, { 1, "bypass", 184, 623.5f, 0, 0, "Engine footswitch" },
                { 4, "speed", 184, 205, 0, -40, "Hypnotist SPEED" }, { 4, "depth", 50.5f, 451.6f, 0, 40, "Hypnotist DEPTH" }, { 4, "level", 316, 451.6f, 0, 40, "Hypnotist LEVEL" }, { 4, "mode", 184, 451.6f, 0, 0, "Hypnotist MODE knob" }, { 4, "mode", 251, 441, 0, 0, "Hypnotist TREM" }, { 4, "mode", 184, 392, 0, 0, "Hypnotist PHASER" }, { 4, "mode", 113, 441, 0, 0, "Hypnotist CHORUS" }, { 4, "bypass", 184, 628, 0, 0, "Hypnotist footswitch" },
                { 5, "time", 58, 369, 0, 40, "Alchemist TIME" }, { 5, "feedback", 155, 369, 0, -40, "Alchemist FEEDBACK" }, { 5, "mix", 241, 369, 0, -40, "Alchemist MIX" }, { 5, "space", 38, 468, 0, -40, "Alchemist SPACE" }, { 5, "verb", 331, 468, 0, -40, "Alchemist VERB" }, { 5, "voice", 322, 380, 0, 0, "Alchemist WARM/CLEAN" }, { 5, "bypass", 57, 623.5f, 0, 0, "Alchemist ON" } };
            auto run = [&] (Component& root, const T& t, Point<float> at)
            {
                auto* p = param (t.b, t.id); const float before = p->getValue(); touch (root, at, { t.dx, t.dy }, 0);
                check (std::abs (p->getValue() - before) > 0.02f, String (t.what) + " moves " + t.id);
            };
            for (auto& t : pedal)
            {
                ed->showPage (t.b); auto* page = dynamic_cast<Gear::PedalPage*> (ed->getScreen (t.b));
                run (*page, t, page->getLocalPoint (&page->getPedal(), Point<float> (t.x + 36.0f, t.y + 40.0f)));
            }
            auto hold = [&] (int b, const char* id, float x, float y, const char* what)
            {   // held footswitches: on while held, off when let go
                ed->showPage (b); auto* page = dynamic_cast<Gear::PedalPage*> (ed->getScreen (b)); auto* byp = param (b, "bypass"); byp->setValueNotifyingHost (0.0f);
                MessageManager::getInstance()->runDispatchLoopUntil (60);
                auto* p = param (b, id); float peakV = 0; struct L : AudioProcessorParameter::Listener { float* v; void parameterValueChanged (int, float n) override { *v = jmax (*v, n); } void parameterGestureChanged (int, bool) override {} } l; l.v = &peakV; p->addListener (&l);
                touch (*page, page->getLocalPoint (&page->getPedal(), Point<float> (x + 36.0f, y + 40.0f)), {}, 700); p->removeListener (&l);
                check (peakV > 0.5f && p->getValue() < 0.5f && byp->getValue() < 0.5f, String (what) + " while held");
            };
            hold (4, "ramp", 184, 628, "Hypnotist speeds up"); hold (5, "runaway", 57, 623.5f, "Alchemist runs away");
            { ed->showPage (RigProcessor::cabinet); auto& page = *ed->getScreen (RigProcessor::cabinet);
              const T cab[] = { { 3, "cab", 190, 240, 0, 0, "4x12 card" }, { 3, "micPos", 750, 460, 45, 0, "mic on the 4x12" }, { 3, "cab", 190, 178, 0, 0, "2x12 card" }, { 3, "micPos", 766, 380, 60, 0, "mic on the 2x12" }, { 3, "micType", 264, 420, 0, 0, "ribbon mic" }, { 3, "micType", 120, 420, 0, 0, "dynamic mic" },
                                { 3, "micDist", 115, 526, 120, 0, "distance" }, { 3, "lowCut", 1013, 397, 0, -40, "LOW CUT" }, { 3, "highCut", 1161, 397, 0, 40, "HIGH CUT" }, { 3, "room", 1013, 501, 0, -40, "ROOM" }, { 3, "output", 1161, 501, 0, 40, "OUTPUT" }, { 3, "bypass", 297, 57, 0, 0, "cab off" }, { 3, "bypass", 297, 57, 0, 0, "cab on" } };
              for (auto& t : cab) run (page, t, { t.x, t.y });
              param (3, "cab")->setValueNotifyingHost (0.5f); play(); save ("page_cabinet_4x12.png"); ed->showPage (-1); save ("page_rig_4x12.png"); ed->showPage (RigProcessor::powerhouse); play(); save ("page_powerhouse_4x12.png"); ed->showPage (RigProcessor::cabinet);
              param (3, "micType")->setValueNotifyingHost (1.0f); param (3, "cab")->setValueNotifyingHost (0.25f); play(); save ("page_cabinet_ribbon.png");
              param (3, "cab")->setValueNotifyingHost (1.0f); play(); { auto& pg = *ed->getScreen (RigProcessor::cabinet); touch (pg, { 1161, 501 }, {}, 0); } save ("page_cabinet_ir.png"); param (3, "cab")->setValueNotifyingHost (0.25f); }
            // starter tones: every row loads its own program
            for (int b : { 0, 1, 4, 5 })
            {
                ed->showPage (b); auto* page = dynamic_cast<Gear::PedalPage*> (ed->getScreen (b)); auto& ped = page->getPedal(); const int n = ped.starters().size(); const float h = jmin (330.0f, 42.0f * (float) n) / (float) n; bool ok = true;
                for (int i = 0; i < n; ++i) { touch (*page, { 180.0f, 154.0f + h * ((float) i + 0.5f) }, {}, 0); ok &= ped.chosenStarter() == i; }
                check (ok, String (names[b]) + ": all " + String (n) + " starter tones load");
                if (b != 1) { play(); save (String ("page_") + names[b] + "_starter.png"); }
            }
        }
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
