// audio on one thread, a random user on the other: tabs, buttons, presets, undo, random, menus, themes, saving, loading, closing and reopening the window
// Arguments: steps, anything (also close the window with menus open), seed.
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <dlfcn.h>
#include <thread>
extern "C" typedef int (*XEH) (void*, void*); static int quietX (void*, void*) { return 0; }
struct Holder : juce::Component { Holder (juce::Component* c) { addAndMakeVisible (c); setBounds (c->getLocalBounds()); } ~Holder() override { deleteAllChildren(); } };
static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
template <typename T> static void all (juce::Component& c, std::vector<T*>& v) { for (auto* k : c.getChildren()) { if (! k->isVisible()) continue; if (auto* b = dynamic_cast<T*> (k)) v.push_back (b); all (*k, v); } }
int main (int argc, char** argv)
{
    const int steps = argc > 1 ? atoi (argv[1]) : 300; const bool closeWithMenu = argc > 2; juce::ScopedJuceInitialiser_GUI init;
    if (auto* l = dlopen ("libX11.so.6", RTLD_NOW)) ((void (*) (XEH)) dlsym (l, "XSetErrorHandler")) (quietX);
    juce::Random r (argc > 3 ? atoi (argv[3]) : 1);
    {
        AcidSynthAudioProcessor p; p.prepareToPlay (44100.0, 256); std::atomic<bool> run { true }; std::atomic<int> blocks { 0 }; std::atomic<float> worst { 0 }; std::atomic<bool> nan { false };
        std::thread audio ([&] { juce::Random a (5); juce::AudioBuffer<float> b (2, 256); while (run) { juce::MidiBuffer m; if (a.nextFloat() < 0.1f) m.addEvent (juce::MidiMessage::noteOn (1, 30 + a.nextInt (40), (juce::uint8) (1 + a.nextInt (126))), 3); if (a.nextFloat() < 0.1f) m.addEvent (juce::MidiMessage::noteOff (1, 30 + a.nextInt (40)), 9);
            const auto t = juce::Time::getMillisecondCounterHiRes(); p.processBlock (b, m); worst = juce::jmax (worst.load(), (float) (juce::Time::getMillisecondCounterHiRes() - t)); for (int i = 0; i < 256; ++i) if (! std::isfinite (b.getSample (0, i))) nan = true; ++blocks; juce::Thread::sleep (1); } });
        juce::AudioProcessorEditor* ed = nullptr; Holder* h = nullptr; auto open = [&] { ed = p.createEditorIfNeeded(); h = new Holder (ed); h->addToDesktop (0); h->setVisible (true); }; auto close = [&] { p.editorBeingDeleted (ed); delete h; h = nullptr; };
        open(); pump (50); juce::MemoryBlock saved; p.getStateInformation (saved); int counts[8] = {};
        for (int s = 0; s < steps; ++s)
        {
            const int what = r.nextInt (100);
            if (what < 45) { std::vector<juce::Button*> v; all (*ed, v); if (! v.empty()) { auto* b = v[(size_t) r.nextInt ((int) v.size())]; const auto t = b->getButtonText(); if (! t.containsIgnoreCase ("SAVE") && ! t.containsIgnoreCase ("LOAD") && ! t.containsIgnoreCase ("DRAG")) { b->triggerClick(); ++counts[0]; } } }
            else if (what < 65) { std::vector<juce::Slider*> v; all (*ed, v); if (! v.empty()) { auto* k = v[(size_t) r.nextInt ((int) v.size())]; k->setValue (k->proportionOfLengthToValue (r.nextDouble()), juce::sendNotificationSync); ++counts[1]; } }
            else if (what < 75) { p.setCurrentProgram (r.nextInt (p.getNumPrograms())); ++counts[2]; }
            else if (what < 80) { if (r.nextBool()) p.undo(); else p.redo(); ++counts[3]; }
            else if (what < 85) { p.randomizeSound(); ++counts[4]; }
            else if (what < 90) { if (r.nextBool()) p.getStateInformation (saved); else p.setStateInformation (saved.getData(), (int) saved.getSize()); ++counts[5]; }
            else if (what < 94) { if (! closeWithMenu) { juce::PopupMenu::dismissAllActiveMenus(); pump (60); } close(); pump (5); open(); ++counts[6]; }
            else { pump (60); ++counts[7]; }
            pump (4 + r.nextInt (14));
        }
        juce::PopupMenu::dismissAllActiveMenus(); pump (80); close(); run = false; audio.join();
        std::printf ("clicks %d knobs %d presets %d undo %d random %d save/load %d reopen %d | audio blocks %d, worst %.1f ms, bad samples %d\n", counts[0], counts[1], counts[2], counts[3], counts[4], counts[5], counts[6], blocks.load(), worst.load(), (int) nan.load());
    }
    std::printf ("SURVIVED\n"); return 0;
}
