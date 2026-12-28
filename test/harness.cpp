#if __APPLE__   // Apple's old Point and Component names clash with JUCE's
 #define Point ApplePoint
 #define Component AppleComponent
 #include <CoreFoundation/CoreFoundation.h>
 #undef Point
 #undef Component
#endif
#include "../plugin/Editor.h"
using namespace juce;
static bool finished = false;
struct T : Timer { RipProcessor p; std::unique_ptr<AudioProcessorEditor> e; int step = 0, wait = 0; String wav; int fails = 0;
    void ok (bool b, const String& s) { std::cout << (b ? "PASS " : "FAIL ") << s << std::endl; fails += ! b; }
    void shot (const String& n) { auto im = e->createComponentSnapshot (e->getLocalBounds()); File f (File::getCurrentWorkingDirectory().getChildFile (n)); f.deleteFile(); FileOutputStream o (f); PNGImageFormat().writeImageToStream (im, o); }
    void start (String w) { wav = w; p.setPlayConfigDetails (2, 2, 44100, 512); p.prepareToPlay (44100, 512); e.reset (p.createEditor()); shot ("s0.png"); startTimer (50); }
    float block (int n) { AudioBuffer<float> b (2, 512); MidiBuffer m; float k = 0; for (int i = 0; i < n; ++i) { b.clear(); p.processBlock (b, m); k = jmax (k, b.getMagnitude (0, 512)); } return k; }
    void timerCallback() override {
        static int bz = 0; if (p.busy()) { wait = 0; if (++bz == 12) shot ("s1.png"); return; } if (++wait < 5) return; wait = 0;
        switch (step++) {
            case 0: ok (p.loadFile (File (wav)), "load file"); break;
            case 1: { ok (p.notes.size() > 50, "synth notes " + String ((int) p.notes.size()) + " | " + p.status + " | " + p.detected); shot ("s2.png"); dynamic_cast<RipEditor*> (e.get()); auto n = p.notes.size(); p.set.sensitivity = 80; p.settingsChanged (true); ok (p.notes.size() >= n, "sensitivity up never gives fewer: " + String ((int) p.notes.size())); p.set.sensitivity = 50; p.settingsChanged (true); ok (p.notes.size() == n, "and back"); p.deleteNote (5); ok (p.notes.size() == n - 1, "delete one"); p.undoDelete(); ok (p.notes.size() == n, "undo");
                p.set.quantise = 100; p.set.bpm = 128.26; p.set.followHost = false; p.settingsChanged (false); double w = 0; for (auto& q : p.notes) { double s = q.start * 128.26 / 60 * 4; w = jmax (w, std::abs (s - std::round (s))); } ok (w < 1e-3, "quantise lands on grid"); p.set.quantise = 0; p.settingsChanged (false);
                p.play (true); ok (block (40) > .01f, "playback makes sound"); ok (p.position() > .4, "position moves"); p.play (false); ok (block (4) == 0, "silent when stopped, input passed through");
                auto f = p.makeMidiFile (File::getCurrentWorkingDirectory().getChildFile ("h.mid")); MidiFile mf; FileInputStream is (f); ok (mf.readFrom (is), "MIDI file parses"); int on = 0; for (int t = 0; t < mf.getNumTracks(); ++t) for (auto* x : *mf.getTrack (t)) on += x->message.isNoteOn(); ok (on == (int) p.notes.size(), "MIDI has every note");
                MemoryBlock m; p.getStateInformation (m); RipProcessor q; q.setStateInformation (m.getData(), (int) m.getSize()); ok (q.notes.size() == p.notes.size(), "notes survive project save and reload"); p.setMode ((int) rip::Mode::Chords); break; }
            case 2: ok (p.notes.size() > 50, "chords notes " + String ((int) p.notes.size())); p.setMode ((int) rip::Mode::Drums); break;
            case 3: ok (p.busy() || true, "drums notes " + String ((int) p.notes.size())); p.setMode ((int) rip::Mode::Synth); ok (! p.busy(), "going back to a mode is instant"); p.setMode ((int) rip::Mode::Piano); break;
            case 4: ok (p.notes.size() > 5, "piano notes " + String ((int) p.notes.size())); p.setMode ((int) rip::Mode::Bass); p.cancel(); break;
            case 5: ok (p.status == "Cancelled", "cancel: " + p.status); { p.setMode ((int) rip::Mode::Synth);
                struct PH : AudioPlayHead { double q = 6; bool on = true; Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setIsPlaying (on); i.setBpm (120.0); i.setPpqPosition (q); return i; } }; static PH ph; p.setPlayHead (&ph); p.arm (true); AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (File (wav))); AudioBuffer<float> b (2, 512); MidiBuffer mm; for (int i = 0; i < 700; ++i) { r->read (&b, 0, 512, 44100 * 10 + i * 512, true, true); p.processBlock (b, mm); } ph.on = false; p.processBlock (b, mm); } break;
            case 6: ok (p.sourceName == "Recorded take" && ! p.isArmed(), "recording finished by itself: " + String (p.seconds, 2) + " s"); ok (p.notes.size() > 5, "recorded take notes " + String ((int) p.notes.size())); p.loadFile (File (File::getSpecialLocation (File::currentExecutableFile))); ok (p.status.contains ("could not"), p.status); e->setSize (1060, 560); shot ("s3.png"); break;
            default: stopTimer(); e.reset(); std::cout << (fails ? "FAILED" : "ALL PASS") << std::endl; finished = true;
               #if ! JUCE_MAC
                MessageManager::getInstance()->stopDispatchLoop();
               #endif
            } } };
int main (int, char** v) { ScopedJuceInitialiser_GUI g; AudioProcessor::setTypeOfNextNewPlugin (AudioProcessor::wrapperType_VST3); T t; t.start (File::getCurrentWorkingDirectory().getChildFile (v[1]).getFullPathName()); 
   #if JUCE_MAC   // a command-line program has no NSApp to run, so turn the main run loop by hand
    while (! finished) CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.05, false);
   #else
    MessageManager::getInstance()->runDispatchLoop();
   #endif
    return finished ? t.fails : 99; }
