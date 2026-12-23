// Does what Logic does: puts the editor in an outer holder that owns its children, opens a menu, then closes the window.
// Argument: "submenu" (default), "menu" or "none". A menu parented to the holder is deleted twice and this crashes.
#include "PluginProcessor.h"
#include "PluginEditor.h"
struct Holder : juce::Component { Holder (juce::Component* c) { addAndMakeVisible (c); setBounds (c->getLocalBounds()); } ~Holder() override { deleteAllChildren(); } };
static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
static juce::TextButton* find (juce::Component& c, const juce::String& t) { for (auto* k : c.getChildren()) { if (auto* b = dynamic_cast<juce::TextButton*> (k)) if (b->getButtonText() == t) return b; if (auto* r = find (*k, t)) return r; } return nullptr; }
#include <dlfcn.h>
extern "C" typedef int (*XEH) (void*, void*);
static int quietX (void*, void*) { return 0; }
static void ignoreXErrors() { for (auto* n : { "libX11.so.6", "libX11.so" }) if (auto* l = dlopen (n, RTLD_NOW)) { if (auto* f = (void (*) (XEH)) dlsym (l, "XSetErrorHandler")) f (quietX); return; } }
int main (int argc, char** argv)
{
    const juce::String mode (argc > 1 ? argv[1] : "submenu"); juce::ScopedJuceInitialiser_GUI init; ignoreXErrors();
    {
        AcidSynthAudioProcessor p; p.prepareToPlay (44100.0, 512); p.setCurrentProgram (3);
        for (int round = 0; round < (mode == "none" ? 20 : 3); ++round)
        {
            auto* ed = p.createEditorIfNeeded(); auto* h = new Holder (ed); h->addToDesktop (0); h->setVisible (true); pump (400);
            if (mode != "none")
            {
                auto* b = find (*ed, p.getProgramName (p.getCurrentProgram())); std::printf ("button %d\n", b != nullptr); if (b == nullptr) return 3;
                if (b->onClick) b->onClick(); pump (15); std::printf ("round %d: children of the outer window with the menu open: %d\n", round, h->getNumChildComponents()); std::fflush (stdout);
                if (mode == "submenu") { if (auto* m = h->getChildComponent (h->getNumChildComponents() - 1)) { for (int k = 0; k < 3; ++k) m->keyPressed (juce::KeyPress (juce::KeyPress::downKey)); m->keyPressed (juce::KeyPress (juce::KeyPress::rightKey)); pump (15); std::printf ("   after opening a category: %d\n", h->getNumChildComponents()); std::fflush (stdout); } }
            }
            std::printf ("closing the window...\n"); std::fflush (stdout);
            p.editorBeingDeleted (ed); delete h; pump (200); std::printf ("closed\n"); std::fflush (stdout);
        }
    }
    std::printf ("SURVIVED\n"); return 0;
}
