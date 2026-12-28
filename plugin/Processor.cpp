#include "Processor.h"
#include "Editor.h"
using namespace juce;
static File appFolder() { return File::getSpecialLocation (File::userApplicationDataDirectory).
   #if JUCE_MAC
    .getChildFile ("Application Support")
   #endif
    .getChildFile ("LLG MidiRip"); }

RipProcessor::RipProcessor() : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true).withOutput ("Output", AudioChannelSet::stereo(), true)), Thread ("MidiRip analysis") { if (modelFolder() == File()) status = "The model files are missing. Run the LLG MidiRip installer again"; startTimerHz (20); }
RipProcessor::~RipProcessor() { stopTimer(); cancelled = true; stopThread (60000); }
void RipProcessor::prepareToPlay (double r, int) { rate = r; }

File RipProcessor::modelFolder() const
{
    auto exe = File::getSpecialLocation (File::currentExecutableFile);          // the plugin binary itself, not the host
    for (auto d : { exe.getParentDirectory().getParentDirectory().getChildFile ("Resources"), exe.getParentDirectory().getChildFile ("Resources"), exe.getParentDirectory().getChildFile ("LLG MidiRip.vst3/Contents/Resources"), File::getSpecialLocation (File::globalApplicationsDirectory).getChildFile ("Common Files/VST3/LLG MidiRip.vst3/Contents/Resources"), File (File::getSeparatorChar() == '/' ? String ("/Library/Application Support/LLG MidiRip/Models") : String()) })
        if (d.getChildFile ("poly.onnx").existsAsFile()) return d;
    return {};
}

void RipProcessor::processBlock (AudioBuffer<float>& b, MidiBuffer&)
{
    ScopedNoDenormals nd; const int n = b.getNumSamples(), ch = b.getNumChannels(); bool hostPlaying = false;
    if (auto* h = getPlayHead()) if (auto p = h->getPosition()) { hostPlaying = p->getIsPlaying(); if (auto t = p->getBpm()) hostBpm = *t;
        if (armed && ! recording && hostPlaying) { recBeat = p->getPpqPosition().orFallback (0.0); recording = true; } }
    const bool standalone = wrapperType == wrapperType_Standalone; if (standalone && armed && ! recording) { recBeat = 0; recording = true; }
    if (recording && armed && (hostPlaying || standalone)) { int s1, z1, s2, z2; fifo.prepareToWrite (n, s1, z1, s2, z2); if (z1 + z2 < n) overflow = true; for (int c = 0; c < 2; ++c) { const int sc = jmin (c, ch - 1); if (z1) ring.copyFrom (c, s1, b, sc, 0, z1); if (z2) ring.copyFrom (c, s2, b, sc, z1, z2); } fifo.finishedWrite (z1 + z2); }
    else if (recording && armed && ! hostPlaying && ! standalone) stopSeen = true;
    if (standalone) b.clear();
    if (playing) { SpinLock::ScopedTryLockType l (pbLock); if (l.isLocked() && pb) { double p = seekTo.exchange (-1); if (p < 0) p = playPos; const double st = pb->rate / rate; double q = p * pb->rate; const auto N = (double) pb->l.size() - 2; const float a = gA, m = gM;
            for (int i = 0; i < n; ++i, q += st) { if (q >= N) { playing = false; q = 0; break; } auto k = (size_t) q; float f = (float) (q - (double) k); auto g = [&] (const std::vector<float>& v) { return k + 1 < v.size() ? v[k] + f * (v[k + 1] - v[k]) : 0.f; }; float d = g (pb->midi) * m; float L = g (pb->l) * a + d, R = g (pb->r) * a + d; b.addSample (0, i, ch > 1 ? L : .5f * (L + R)); if (ch > 1) b.addSample (1, i, R); }
            playPos = q / pb->rate; } }
}

// ------------------------------------------------------------------ audio in
bool RipProcessor::loadFile (const File& f)
{
    if (busy()) return false; AudioFormatManager m; m.registerBasicFormats(); std::unique_ptr<AudioFormatReader> r (m.createReaderFor (f)); if (! r || r->lengthInSamples < 2048) { status = "That file could not be read as audio"; sendChangeMessage(); return false; }
    if (r->lengthInSamples / r->sampleRate > 1200) { status = "That file is over 20 minutes. Trim it first"; sendChangeMessage(); return false; }
    const int n = (int) r->lengthInSamples, c = (int) jmin (2u, r->numChannels); AudioBuffer<float> b (c, n); r->read (&b, 0, n, 0, true, c > 1); rip::Audio a; a.rate = r->sampleRate; for (int i = 0; i < c; ++i) a.ch.emplace_back (b.getReadPointer (i), b.getReadPointer (i) + n);
    sourceFile = f; setSource (std::move (a), f.getFileName(), 0); analyse(); return true;
}
void RipProcessor::setSource (rip::Audio&& a, const String& name, double beat)
{
    play (false); playPos = 0; startBeat = beat; audio = std::make_shared<rip::Audio> (std::move (a)); sourceName = name; seconds = audio->seconds(); cache.clear(); raw.clear(); notes.clear(); deleted.clear(); detected.clear();
    const int step = jmax (1, (int) (audio->rate / peakRate)); peaks.clear(); const auto& x = audio->ch[0]; for (size_t i = 0; i < x.size(); i += (size_t) step) { float p = 0; for (size_t k = i; k < jmin (x.size(), i + (size_t) step); ++k) p = jmax (p, std::abs (x[k])); peaks.push_back (p); }
    rebuildPreview();
}
void RipProcessor::arm (bool on)
{
    if (on == armed) return;
    if (on) { if (busy()) return; play (false); fifo.reset(); take.assign (2, {}); overflow = false; stopSeen = false; recording = false; armed = true; status = wrapperType == wrapperType_Standalone ? "Recording input. Press Stop when done" : "Armed. Press play in your DAW, then stop when you have enough"; }
    else { bool had = recording; armed = false; if (had) finishRecording(); else status = audio ? status : "Drop a stem here to start"; }
    sendChangeMessage();
}
double RipProcessor::recordedSeconds() const { return take.empty() ? 0 : (double) take[0].size() / rate; }
void RipProcessor::finishRecording()
{
    armed = false; recording = false; int s1, z1, s2, z2; fifo.prepareToRead (fifo.getNumReady(), s1, z1, s2, z2); for (int c = 0; c < 2; ++c) { auto* p = ring.getReadPointer (c); take[(size_t) c].insert (take[(size_t) c].end(), p + s1, p + s1 + z1); take[(size_t) c].insert (take[(size_t) c].end(), p + s2, p + s2 + z2); } fifo.finishedRead (z1 + z2);
    float pk = 0; for (auto& c : take) for (float f : c) pk = jmax (pk, std::abs (f)); if (take[0].size() < (size_t) (rate * .3) || pk < 1e-4f) { status = "Nothing was recorded. Check audio is reaching this track"; take.clear(); sendChangeMessage(); return; }
    rip::Audio a; a.rate = rate; a.ch = std::move (take); take.clear();
    auto dir = appFolder().getChildFile ("Recordings"); dir.createDirectory(); auto f = dir.getChildFile ("Take " + Time::getCurrentTime().formatted ("%Y-%m-%d %H%M%S") + ".wav");
    if (auto os = f.createOutputStream()) { WavAudioFormat w; if (std::unique_ptr<AudioFormatWriter> wr { w.createWriterFor (os.get(), a.rate, 2, 24, {}, 0) }) { os.release(); const float* p[] = { a.ch[0].data(), a.ch[1].data() }; wr->writeFromFloatArrays (p, 2, (int) a.ch[0].size()); } } sourceFile = f;
    const bool gap = overflow; setSource (std::move (a), "Recorded take", std::fmod (jmax (0.0, recBeat.load()), 4.0)); analyse(); if (gap) status = "Some audio was dropped while recording. Consider recording again";
}

// ------------------------------------------------------------------ analysis
void RipProcessor::setMode (int m) { if (busy()) return; set.mode = m; play (false); if (! audio) { sendChangeMessage(); return; } if (cache.count (m)) { deleted.clear(); decode(); } else analyse(); }
void RipProcessor::analyse()
{
    if (busy()) return; if (! audio && sourceFile.existsAsFile()) { loadFile (sourceFile); return; } if (! audio) return; jobMode = set.mode; cancelled = false; prog = 0; jobError.clear(); fresh.reset(); stage = "Starting"; deleted.clear(); startThread (Priority::normal); sendChangeMessage();
}
void RipProcessor::run()
{
    std::shared_ptr<rip::Analysis> A; String err;
    try { if (! engine) { auto d = modelFolder(); if (d == File()) throw std::runtime_error ("The model files are missing. Run the LLG MidiRip installer again"); auto lib = d.getChildFile (
           #if JUCE_WINDOWS
            "llg_ort.dll"
           #elif JUCE_MAC
            "llg_ort.dylib"
           #else
            "llg_ort.so"
           #endif
            ); engine = std::make_unique<rip::Engine> (d.getFullPathName().toStdString(), lib.getFullPathName().toStdString()); }
        A = engine->analyse (*audio, (rip::Mode) jobMode, [this] (float p, const char* s) { prog = p; { const ScopedLock l (jobLock); stage = s; } return ! (cancelled || threadShouldExit()); }); }
    catch (const std::exception& e) { err = String::fromUTF8 (e.what()); } catch (...) { err = "Something went wrong during analysis"; }
    const ScopedLock l (jobLock); fresh = A; jobError = err;
}
void RipProcessor::timerCallback()
{
    if (recording) { int s1, z1, s2, z2; fifo.prepareToRead (fifo.getNumReady(), s1, z1, s2, z2); for (int c = 0; c < 2 && ! take.empty(); ++c) { auto* p = ring.getReadPointer (c); take[(size_t) c].insert (take[(size_t) c].end(), p + s1, p + s1 + z1); take[(size_t) c].insert (take[(size_t) c].end(), p + s2, p + s2 + z2); } fifo.finishedRead (z1 + z2); if (stopSeen || recordedSeconds() > 1200) finishRecording(); }
    if (! isThreadRunning()) { std::shared_ptr<rip::Analysis> a; String e; { const ScopedLock l (jobLock); a = std::move (fresh); fresh.reset(); e = jobError; jobError.clear(); } if (a) { cache[jobMode] = a; decode(); } else if (e.isNotEmpty()) { status = e == "cancelled" ? String ("Cancelled") : e; sendChangeMessage(); } }
    else { const ScopedLock l (jobLock); status = stage + "  " + String (roundToInt (prog * 100)) + "%"; sendChangeMessage(); }
    if (std::abs (tempo() - lastTempo) > .005 && ! raw.empty()) { settingsChanged (false); }
}
void RipProcessor::decode()
{
    auto it = cache.find (set.mode); if (it == cache.end()) return; rip::Params p; p.sensitivity = set.sensitivity / 100.f; p.minNoteMs = set.minNote; p.lengthScale = set.length / 100.f; p.lowNote = set.low; p.highNote = set.high; p.everyHit = set.everyHit; raw = rip::Engine::decode (*it->second, p);
    if (set.mode != (int) rip::Mode::Drums && ! raw.empty()) { int r, s; rip::detectKey (raw, r, s); detected = String (MidiMessage::getMidiNoteName (r, true, false, 0)) + " " + String (rip::scaleNames[s]).toLowerCase(); } else detected.clear(); settingsChanged (false);
}
void RipProcessor::settingsChanged (bool needs)
{
    if (needs) { if (cache.count (set.mode)) { decode(); return; } if (! busy() && ! raw.empty() && sourceFile.existsAsFile()) { analyse(); return; } }
    lastTempo = tempo(); gA = jlimit (0.f, 1.f, 2.f - set.blend / 50.f) * .8f; gM = jlimit (0.f, 1.f, set.blend / 50.f) * .8f; rip::Clean c; c.bpm = tempo(); static const int div[] = { 1, 2, 3, 4, 6, 8 }; c.gridDiv = div[jlimit (0, 5, set.grid)]; c.quantise = set.quantise / 100.f; c.swing = set.swing / 100.f; const bool dr = set.mode == (int) rip::Mode::Drums; c.root = set.root; c.scaleMask = dr ? 0xfff : rip::scaleMask (set.scale);
    std::vector<rip::Note> k; for (auto& n : raw) { bool d = false; for (auto& x : deleted) if (x.second == n.pitch && std::abs (x.first - n.start) < .03) d = true; if (! d) k.push_back (n); } const double sh = startBeat * 60.0 / c.bpm; for (auto& n : k) { n.start += sh; n.end += sh; } notes = rip::applyMusical (std::move (k), c); for (auto& n : notes) { n.start -= sh; n.end -= sh; }
    if (! raw.empty()) status = String ((int) notes.size()) + " notes"; else if (audio && ! busy()) status = "No notes found. Try another instrument or raise Sensitivity"; rebuildPreview(); sendChangeMessage();
}
void RipProcessor::deleteNote (int i) { if (! isPositiveAndBelow (i, (int) notes.size())) return; auto n = notes[(size_t) i]; const rip::Note* best = nullptr; double bd = .3; for (auto& r : raw) { double d = std::abs (r.start - n.start) + (r.pitch == n.pitch ? 0 : .05 * std::abs (r.pitch - n.pitch)); if (std::abs (r.pitch - n.pitch) <= 2 && d < bd) { bool gone = false; for (auto& x : deleted) if (x.second == r.pitch && std::abs (x.first - r.start) < .03) gone = true; if (! gone) { bd = d; best = &r; } } } if (best) { deleted.push_back ({ best->start, best->pitch }); settingsChanged (false); } }
void RipProcessor::undoDelete() { if (! deleted.empty()) { deleted.pop_back(); settingsChanged (false); } }

// ------------------------------------------------------------------ preview + export
void RipProcessor::play (bool p) { if (p && (! pb || ! audio)) return; if (p && playPos >= seconds - .05) playPos = 0; playing = p; sendChangeMessage(); }
void RipProcessor::rebuildPreview()
{
    auto q = std::make_shared<Play>(); if (audio) { q->rate = audio->rate; q->l = audio->ch[0]; q->r = audio->ch.back(); q->midi.assign (q->l.size(), 0.f); const double sr = q->rate; const bool dr = set.mode == (int) rip::Mode::Drums; Random rnd (1);
        for (auto& n : notes) { auto a = (size_t) jmax (0.0, n.start * sr); auto len = (size_t) ((dr ? .18 : n.end - n.start + .06) * sr); double f = 440 * std::pow (2.0, (n.pitch - 69) / 12.0), ph = 0; const double hold = n.end - n.start; float hp = 0;
            for (size_t i = 0; i < len && a + i < q->midi.size(); ++i) { double t = (double) i / sr; float s;
                if (dr) { float w = rnd.nextFloat() * 2 - 1; hp = w - hp * .5f; s = n.pitch == 36 ? (float) (std::sin (MathConstants<double>::twoPi * (50 * t + 7 * (1 - std::exp (-t * 35)))) * std::exp (-t * 16)) : hp * (float) std::exp (-t * (n.pitch == 42 ? 70 : n.pitch == 46 ? 18 : 28)) * .6f; }
                else { ph += f / sr; ph -= std::floor (ph); double x = std::sin (MathConstants<double>::twoPi * ph) + .35 * std::sin (2 * MathConstants<double>::twoPi * ph) + .15 * std::sin (3 * MathConstants<double>::twoPi * ph); double e = jmin (1.0, t / .004) * (.35 + .65 * std::exp (-t * 5)); if (t > hold) e *= jmax (0.0, 1 - (t - hold) / .06); s = (float) (x * e); }
                q->midi[a + i] += .16f * n.vel * s; } } for (float& v : q->midi) v = std::tanh (v); }
    std::shared_ptr<Play> old = q; { SpinLock::ScopedLockType l (pbLock); std::swap (pb, old); }
}
File RipProcessor::makeMidiFile (File t)
{
    if (notes.empty()) return {}; String nm = sourceName.upToLastOccurrenceOf (".", false, false); if (nm.isEmpty()) nm = "MidiRip"; nm = File::createLegalFileName (nm + " " + rip::modeName ((rip::Mode) set.mode)); if (t == File()) { auto d = appFolder().getChildFile ("MIDI"); d.createDirectory(); t = d.getChildFile (nm + ".mid"); }
    auto n = notes; const double sh = startBeat * 60.0 / tempo(); for (auto& k : n) { k.start += sh; k.end += sh; } auto b = rip::midiBytes (n, tempo(), set.mode == (int) rip::Mode::Drums, nm.toStdString()); return t.replaceWithData (b.data(), b.size()) ? t : File();
}

// ------------------------------------------------------------------ project state (settings, source path and the notes themselves)
void RipProcessor::getStateInformation (MemoryBlock& m)
{
    ValueTree v ("MidiRip"); auto& s = set; v.setProperty ("mode", s.mode, nullptr).setProperty ("sens", s.sensitivity, nullptr).setProperty ("min", s.minNote, nullptr).setProperty ("len", s.length, nullptr).setProperty ("q", s.quantise, nullptr).setProperty ("sw", s.swing, nullptr).setProperty ("grid", s.grid, nullptr).setProperty ("root", s.root, nullptr).setProperty ("scale", s.scale, nullptr).setProperty ("bpm", s.bpm, nullptr).setProperty ("host", s.followHost, nullptr).setProperty ("every", s.everyHit, nullptr).setProperty ("blend", s.blend, nullptr).setProperty ("src", sourceFile.getFullPathName(), nullptr).setProperty ("name", sourceName, nullptr).setProperty ("secs", seconds, nullptr).setProperty ("beat", startBeat, nullptr).setProperty ("key", detected, nullptr);
    MemoryOutputStream o; o.writeInt ((int) raw.size()); for (auto& n : raw) { o.writeFloat ((float) n.start); o.writeFloat ((float) n.end); o.writeByte ((char) n.pitch); o.writeFloat (n.vel); } o.writeInt ((int) deleted.size()); for (auto& d : deleted) { o.writeDouble (d.first); o.writeInt (d.second); } v.setProperty ("notes", o.getMemoryBlock(), nullptr); MemoryOutputStream z (m, false); v.writeToStream (z);
}
void RipProcessor::setStateInformation (const void* d, int n)
{
    auto v = ValueTree::readFromData (d, (size_t) n); if (! v.hasType ("MidiRip")) return; auto& s = set; s.mode = jlimit (0, (int) rip::Mode::Count - 1, (int) v["mode"]); s.sensitivity = v["sens"]; s.minNote = v["min"]; s.length = v["len"]; s.quantise = v["q"]; s.swing = v["sw"]; s.grid = v["grid"]; s.root = v["root"]; s.scale = v["scale"]; s.bpm = jlimit (20.0, 400.0, (double) v["bpm"]); s.followHost = v["host"]; s.blend = v["blend"]; s.everyHit = v.getProperty ("every", true); sourceFile = File::isAbsolutePath (v["src"].toString()) ? File (v["src"].toString()) : File(); sourceName = v["name"].toString(); seconds = v["secs"]; startBeat = v["beat"]; detected = v["key"].toString(); raw.clear(); deleted.clear();
    if (auto* b = v["notes"].getBinaryData()) { MemoryInputStream i (*b, false); int c = i.readInt(); for (int k = 0; k < c && ! i.isExhausted(); ++k) { rip::Note q; q.start = i.readFloat(); q.end = i.readFloat(); q.pitch = i.readByte(); q.vel = i.readFloat(); raw.push_back (q); } c = i.readInt(); for (int k = 0; k < c && ! i.isExhausted(); ++k) { double a = i.readDouble(); deleted.push_back ({ a, i.readInt() }); } } settingsChanged (false);
}
AudioProcessorEditor* RipProcessor::createEditor() { return new RipEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RipProcessor(); }
