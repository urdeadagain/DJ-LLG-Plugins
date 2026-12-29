// Drives the real plugin without a DAW: harness track.wav (128 BPM, B minor, Bm G D A). Writes screenshots and exports to the current folder.
#if __APPLE__   // Apple's old Point and Component names clash with JUCE's
 #define Point ApplePoint
 #define Component AppleComponent
 #include <CoreFoundation/CoreFoundation.h>
 #undef Point
 #undef Component
#endif
#include "../plugin/Editor.h"
#include <iostream>
using namespace juce;
static bool finished = false;
struct Head : AudioPlayHead { double q = 0; bool on = true; Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setIsPlaying (on); i.setBpm (128.0); i.setPpqPosition (q); return i; } };
struct T : Timer {
    BackLineProcessor p; std::unique_ptr<AudioProcessorEditor> e; Head head; File wav, here = File::getCurrentWorkingDirectory(); int step = 0, fails = 0, idle = 0;
    void ok (bool b, const String& s) { std::cout << (b ? "PASS " : "FAIL ") << s << std::endl; fails += ! b; }
    void shot (const String& n) { auto im = e->createComponentSnapshot (e->getLocalBounds()); auto f = here.getChildFile (n); f.deleteFile(); FileOutputStream o (f); PNGImageFormat().writeImageToStream (im, o); }
    String names() { String s; for (auto& c : p.idea.chords) s << String (bl::chordName (c, bl::useFlats (p.key()))) << " "; return s.trim(); }
    struct Out { float peak = 0; int on = 0, off = 0; bool bad = false; };
    Out blocks (int n, bool dawRuns) { Out o; for (int i = 0; i < n; ++i) { AudioBuffer<float> b (2, 512); b.clear(); MidiBuffer m; p.processBlock (b, m); o.peak = jmax (o.peak, b.getMagnitude (0, 512)); for (int c = 0; c < 2; ++c) for (int k = 0; k < 512; ++k) if (! std::isfinite (b.getSample (c, k))) o.bad = true; for (auto x : m) { o.on += x.getMessage().isNoteOn(); o.off += x.getMessage().isNoteOff(); } if (dawRuns) head.q += 512 / 44100.0 * 128 / 60; } return o; }
    void begin (const String& w) { wav = File (w); p.setRateAndBufferSizeDetails (44100, 512); p.prepareToPlay (44100, 512); p.set.followHost = false; e.reset (p.createEditor()); shot ("s0.png"); ok (p.loadFile (wav), "file loads"); startTimer (60); }
    void timerCallback() override {
        if (p.busy() || ++idle < 4) { if (p.busy()) idle = 0; return; } idle = 0;
        switch (step++) {
            case 0: { ok (std::abs (p.tempo() - 128) < .3, "tempo " + String (p.tempo(), 2)); ok (p.set.root == 11 && p.set.scale == 2, "key is B minor"); bool roots = p.idea.chords.size() == 4; static const int want[] = { 11, 7, 2, 9 }; for (size_t i = 0; roots && i < 4; ++i) roots = p.idea.chords[i].root == want[i]; ok (roots, "first idea " + names()); ok (p.ideas.size() == 8, "eight ideas"); for (auto& I : p.ideas) { String s; for (auto& c : I.chords) s << String (bl::chordName (c, false)) << " "; std::cout << "     " << s << " " << roundToInt (I.fit * 100) << "%\n"; } shot ("s1.png");
                p.play (true); auto o = blocks (400, false); ok (o.peak > .1f && o.peak <= 1.f && ! o.bad, "preview plays, peak " + String (o.peak, 2)); ok (p.position() > 9, "position moves"); p.play (false); blocks (60, false); ok (blocks (10, false).peak < 1e-3f, "silent when stopped");
                for (int i = 0; i < 4; ++i) { auto f = p.makeMidi (i, here.getChildFile ("part" + String (i) + ".mid")); MidiFile mf; FileInputStream is (f); ok (mf.readFrom (is), "MIDI parses"); mf.convertTimestampTicksToSeconds(); int n = 0; double last = 0; for (int t = 0; t < mf.getNumTracks(); ++t) for (auto* x : *mf.getTrack (t)) { n += x->message.isNoteOn(); last = jmax (last, x->message.getTimeStamp()); } ok (n == (int) p.parts[i].size() && last < 32 * 60 / 128.0 + .01, String (n) + " notes, inside 8 bars"); auto w = p.makeWav (i); AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (w)); ok (r && std::abs (r->lengthInSamples - 661500) < 3, "WAV is exactly 8 bars"); w.copyFileTo (here.getChildFile ("part" + String (i) + ".wav")); }
                { auto pitches = [&] { String s; for (auto& n : p.parts[3]) s << n.pitch << " "; return s; }; StringArray all; ok (p.melodies.size() == 6, "six melodies"); for (int i = 0; i < 6; ++i) { p.chooseMelody (i); all.addIfNotAlreadyThere (pitches()); } ok (all.size() == 6, "all six are different"); p.moreMelodies(); ok (! all.contains (pitches()), "New gives a new one"); p.set.melodyBatch = 0; p.melodyStyleChanged(); ok (pitches() == all[0], "first melody comes back the same");
                    p.chooseMelody (2); const auto seed = p.melodies[2]; p.editChord (1, p.alternatives (1)[0]); ok (p.melody == 2 && p.melodies[2] == seed, "a chord edit keeps the chosen melody"); auto kept = pitches(); MemoryBlock mb; p.getStateInformation (mb); BackLineProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize()); ok (q.melody == 2 && q.melodies == p.melodies, "project reload keeps the melody"); auto old = ValueTree::readFromData (mb.getData(), mb.getSize()); for (auto* k : { "ms", "moct", "mbatch", "mpick", "melodies", "lv4", "on3" }) old.removeProperty (k, nullptr); MemoryBlock ob; { MemoryOutputStream os (ob, false); old.writeToStream (os); } q.setStateInformation (ob.getData(), (int) ob.getSize()); ok (q.ready() && ! q.set.on[3] && q.melodies.size() == 6, "0.1 projects open unchanged"); p.undo(); p.chooseMelody (0); }
                auto was = names(); auto alt = p.alternatives (1); ok (alt.size() > 5, "alternatives offered"); p.editChord (1, alt[0]); ok (names() != was, "chord changed: " + names()); p.addPassing (0); ok (p.idea.chords.size() == 5, "passing chord: " + names()); p.splitChord (2); p.removeChord (0); double sum = 0; for (auto& c : p.idea.chords) { ok (std::abs (c.start - sum) < 1e-6, "no gap"); sum += c.len; } ok (std::abs (sum - 16) < 1e-6, "loop still 4 bars"); shot ("s2.png");
                MemoryBlock m; p.getStateInformation (m); { BackLineProcessor q; q.setStateInformation (m.getData(), (int) m.getSize()); ok (q.idea.chords.size() == p.idea.chords.size() && q.parts[0].size() == p.parts[0].size() && q.ideas.size() == 8, "project reload keeps the idea"); } while (p.canUndo()) p.undo(); ok (names() == was, "undo all"); 
                p.set.root = 4; p.set.autoKey = false; p.rewrite(); ok (p.ideas.size() == 8, "key change rewrites: " + names()); p.set.autoKey = true; ++p.set.seed; p.rewrite(); ok (p.ideas.size() == 8, "new ideas: " + names()); p.set.seed = 0; for (int l = 0; l < 3; ++l) for (int r = 0; r < 3; ++r) { p.set.loop = l; p.set.rate = r; auto t = Time::getMillisecondCounterHiRes(); p.rewrite(); t = Time::getMillisecondCounterHiRes() - t; ok (p.ready() && t < 1500, "loop " + String (l) + " rate " + String (r) + " in " + String (roundToInt (t)) + " ms"); } p.set.loop = 0; p.set.rate = 1; p.set.style = 1; auto& s = bl::styles[1]; p.set.groove = { s.chordPattern, s.voicing, s.bassPattern, s.drumStyle, true, 0, 0, s.melodyStyle, 0 }; p.rewrite(); shot ("s3.png");
                // a DAW: record from beat 6 (bar 2, beat 3) and play along
                p.set.followHost = true; p.setPlayHead (&head); head.q = 6; p.arm (true); AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (wav)); AudioBuffer<float> b (2, 512); MidiBuffer mm; const int from = (int) (2 * 60 / 128.0 * 44100); for (int i = 0; i < 900; ++i) { r->read (&b, 0, 512, from + i * 512, true, true); if (r->numChannels == 1) b.copyFrom (1, 0, b, 0, 0, 512); p.processBlock (b, mm); head.q += 512 / 44100.0 * 128 / 60; } head.on = false; p.processBlock (b, mm); } break;
            case 1: { ok (p.sourceName == "Recorded take" && ! p.isArmed(), "recording ends with the DAW"); ok (std::abs (p.origin + 2 * 60 / 128.0) < .01, "bar lines line up with the DAW"); ok (p.warning.isEmpty(), "no tempo warning"); ok (p.ready(), "recorded take: " + names()); head.on = true; head.q = 4; p.set.midiOut = true; p.grooveChanged(); auto o = blocks (600, true); ok (o.peak > .05f && ! o.bad, "plays along with the DAW"); ok (o.on > 50 && o.on - o.off < 20, "MIDI out " + String (o.on) + " on, " + String (o.off) + " off"); head.on = false; auto z = blocks (2, false); ok (o.on == o.off + z.off, "no stuck notes on stop"); head.on = true; head.q = 20; blocks (2, true); p.set.followHost = false; p.set.bpm = 120; p.timingChanged(); ok (p.warning.isNotEmpty(), p.warning); p.setPlayHead (nullptr); p.loadFile (File::getSpecialLocation (File::currentExecutableFile)); ok (p.status.contains ("could not"), p.status); p.set.source = 2; p.analyse(); p.cancel(); } break;
            case 2: ok (p.status == "Cancelled", "cancel works"); e->setSize (1100, 680); shot ("s4.png"); break;
            default: stopTimer(); e.reset(); std::cout << (fails ? "FAILED" : "ALL PASS") << std::endl; finished = true;
               #if ! JUCE_MAC
                MessageManager::getInstance()->stopDispatchLoop();
               #endif
        } } };
int main (int, char** v) { ScopedJuceInitialiser_GUI g; AudioProcessor::setTypeOfNextNewPlugin (AudioProcessor::wrapperType_VST3); T t; t.begin (File::getCurrentWorkingDirectory().getChildFile (v[1]).getFullPathName());
   #if JUCE_MAC   // a command-line program has no NSApp to run, so turn the main run loop by hand
    while (! finished) CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.05, false);
   #else
    MessageManager::getInstance()->runDispatchLoop();
   #endif
    return finished ? t.fails : 99; }
