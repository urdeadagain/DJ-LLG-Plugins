#include "Processor.h"
#include "Editor.h"
using namespace juce;

static File appFolder()
{
    return File::getSpecialLocation (File::userApplicationDataDirectory)
       #if JUCE_MAC
        .getChildFile ("Application Support")
       #endif
        .getChildFile ("LLG BackLine");
}

BackLineProcessor::BackLineProcessor() : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true).withOutput ("Output", AudioChannelSet::stereo(), true)), Thread ("BackLine analysis")
{
    offs.reserve (256); if (modelFolder() == File()) status = "The model files are missing. Run the LLG BackLine installer again"; auto& s = bl::styles[0]; set.groove = { s.chordPattern, s.voicing, s.bassPattern, s.drumStyle, true, 0, 0, s.melodyStyle, 0 }; startTimerHz (20);
}
BackLineProcessor::~BackLineProcessor() { stopTimer(); cancelled = true; stopThread (60000); }
void BackLineProcessor::prepareToPlay (double r, int block) { rate = r; synth.prepare (r); mixL.setSize (2, jmax (block, 8192)); }

File BackLineProcessor::modelFolder() const
{
    auto exe = File::getSpecialLocation (File::currentExecutableFile);
    for (auto d : { exe.getParentDirectory().getParentDirectory().getChildFile ("Resources"), exe.getParentDirectory().getChildFile ("Resources"), exe.getParentDirectory().getChildFile ("LLG BackLine.vst3/Contents/Resources"), File::getSpecialLocation (File::globalApplicationsDirectory).getChildFile ("Common Files/VST3/LLG BackLine.vst3/Contents/Resources"), File (File::getSeparatorChar() == '/' ? String ("/Library/Application Support/LLG BackLine/Models") : String()) })
        if (d.getChildFile ("poly.onnx").existsAsFile()) return d;
    return {};
}

// ------------------------------------------------------------------ audio thread
void BackLineProcessor::processBlock (AudioBuffer<float>& b, MidiBuffer& midi)
{
    ScopedNoDenormals nd; midi.clear(); const int n = b.getNumSamples(), ch = b.getNumChannels(); bool hostPlaying = false; double ppq = 0;
    if (auto* h = getPlayHead()) if (auto p = h->getPosition()) { hostPlaying = p->getIsPlaying(); if (auto t = p->getBpm()) hostBpm = *t; ppq = p->getPpqPosition().orFallback (0.0); }
    const bool alone = wrapperType == wrapperType_Standalone;
    if (armed && ! recording && (hostPlaying || alone)) { recBeat = alone ? 0 : ppq; recording = true; }
    if (recording && armed) { if (hostPlaying || alone) { int s1, z1, s2, z2; fifo.prepareToWrite (n, s1, z1, s2, z2); if (z1 + z2 < n) overflow = true; for (int c = 0; c < 2; ++c) { const int sc = jmin (c, ch - 1); if (z1) ring.copyFrom (c, s1, b, sc, 0, z1); if (z2) ring.copyFrom (c, s2, b, sc, z1, z2); } fifo.finishedWrite (z1 + z2); } else stopSeen = true; }
    if (alone) b.clear();

    SpinLock::ScopedTryLockType l (liveLock); if (! l.isLocked() || ! live || live->beats <= 0 || n > mixL.getNumSamples()) { synced = false; return; }
    const auto& L = *live; const bool daw = hostPlaying && L.withDaw && ! armed && ! playing; synced = daw; const double bps = (daw && hostBpm > 0 ? hostBpm.load() : L.bpm) / 60 / rate; double b0 = daw ? ppq - L.ref : pos.load(); const double sk = seekTo.exchange (-1); if (! daw && sk >= 0) b0 = sk;
    const bool run = daw || playing; auto flush = [&] { for (auto& o : offs) midi.addEvent (MidiMessage::noteOff (o.ch, o.pitch), 0); offs.clear(); };
    if (! run || std::abs (b0 - expect) > .02) { synth.release(); flush(); } const double b1 = b0 + n * bps; expect = run ? b1 : -1;
    // note-offs that fall inside this block
    for (size_t i = 0; i < offs.size();) { if (offs[i].left < n * bps) { midi.addEvent (MidiMessage::noteOff (offs[i].ch, offs[i].pitch), jlimit (0, n - 1, (int) (offs[i].left / bps))); offs[i] = offs.back(); offs.pop_back(); } else offs[i++].left -= n * bps; }
    if (run) for (int p = 0; p < 4; ++p) for (auto& q : L.parts[p]) { double at = q.start + std::ceil ((b0 - q.start) / L.beats - 1e-9) * L.beats; if (at < b0 - 1e-9 || at >= b1 || at < 0) continue; const int d = jlimit (0, n - 1, (int) ((at - b0) / bps)); synth.start ((PartSynth::Part) p, q.pitch, q.vel, q.len / bps / rate, d);
        if (L.midiOut && offs.size() < 250) { const int c = p == 2 ? 10 : p == 3 ? 3 : p + 1; midi.addEvent (MidiMessage::noteOn (c, q.pitch, q.vel), d); offs.push_back ({ c, q.pitch, jmax (.02, q.len) + (at - b0) - n * bps }); if (offs.back().left < 0) { midi.addEvent (MidiMessage::noteOff (c, q.pitch), n - 1); offs.pop_back(); } } }
    for (int p = 0; p < 4; ++p) { mixL.clear (0, n); auto *x = mixL.getWritePointer (0), *y = mixL.getWritePointer (1); synth.render ((PartSynth::Part) p, x, y, n); const float g = L.level[p + 1]; for (int i = 0; i < n; ++i) { const float k = g * (p != 2 && run ? pumpGain (b0 + i * bps, L.pump) : 1.f); if (ch > 1) { b.addSample (0, i, x[i] * k); b.addSample (1, i, y[i] * k); } else b.addSample (0, i, .5f * (x[i] + y[i]) * k); } }
    if (playing && ! daw) {
        if (L.audio) { const auto &A = L.audio->ch.front(), &B = L.audio->ch.back(); const double st = L.audio->rate / rate; double q = (b0 * 60 / L.bpm + L.origin) * L.audio->rate; for (int i = 0; i < n; ++i, q += st) { if (q < 0 || q + 1 >= (double) A.size()) continue; const auto k = (size_t) q; const float f = (float) (q - (double) k); const float a = (A[k] + f * (A[k + 1] - A[k])) * L.level[0], c = (B[k] + f * (B[k + 1] - B[k])) * L.level[0]; if (ch > 1) { b.addSample (0, i, a); b.addSample (1, i, c); } else b.addSample (0, i, .5f * (a + c)); } }
        pos = b1 >= L.end ? 0.0 : b1; if (b1 >= L.end) expect = 0;
    } else if (daw) pos = jmax (0.0, b1);
    if (! daw) for (int c = 0; c < ch; ++c) { auto* x = b.getWritePointer (c); if (playing) for (int i = 0; i < n; ++i) if (std::abs (x[i]) > .7f) x[i] = std::copysign (.7f + .3f * std::tanh ((std::abs (x[i]) - .7f) / .3f), x[i]); }
}

// ------------------------------------------------------------------ audio in
bool BackLineProcessor::loadFile (const File& f)
{
    if (busy()) return false; AudioFormatManager m; m.registerBasicFormats(); std::unique_ptr<AudioFormatReader> r (m.createReaderFor (f)); String e; if (! r || r->sampleRate <= 0 || r->lengthInSamples < 2048) e = "That file could not be read as audio"; else if (r->lengthInSamples / r->sampleRate > 900) e = "That file is over 15 minutes. Trim it first"; else if (r->lengthInSamples / r->sampleRate < 1.5) e = "That file is too short. Use at least one bar"; if (e.isNotEmpty()) { status = e; sendChangeMessage(); return false; }
    const int n = (int) r->lengthInSamples, c = (int) jmin (2u, r->numChannels); AudioBuffer<float> b (c, n); r->read (&b, 0, n, 0, true, c > 1); rip::Audio a; a.rate = r->sampleRate; for (int i = 0; i < c; ++i) a.ch.emplace_back (b.getReadPointer (i), b.getReadPointer (i) + n);
    sourceFile = f; if (! keepIdea) { recPpq = -1; set.shift = 0; } setSource (std::move (a), f.getFileName()); analyse(); return true;
}
void BackLineProcessor::setSource (rip::Audio&& a, const String& name)
{
    play (false); pos = 0; audio = std::make_shared<rip::Audio> (std::move (a)); sourceName = name; seconds = audio->seconds(); heard.reset(); harmony = {}; warning.clear(); if (! keepIdea) { ideas.clear(); idea = {}; chosen = -1; history.clear(); for (auto& p : parts) p.clear(); }
    const int step = jmax (1, (int) (audio->rate / peakRate)); peaks.clear(); const auto& x = audio->ch[0]; for (size_t i = 0; i < x.size(); i += (size_t) step) { float p = 0; for (size_t k = i; k < jmin (x.size(), i + (size_t) step); ++k) p = jmax (p, std::abs (x[k])); peaks.push_back (p); }
    grooveChanged();
}
void BackLineProcessor::arm (bool on)
{
    if (on == armed) return;
    if (on) { if (busy()) return; play (false); fifo.reset(); take.assign (2, {}); overflow = false; stopSeen = false; recording = false; armed = true; status = wrapperType == wrapperType_Standalone ? "Recording your input. Press Stop when done" : "Armed. Press play in your DAW, then stop when you have enough"; }
    else { const bool had = recording; armed = false; if (had) finishRecording(); else status = "Recording cancelled"; }
    sendChangeMessage();
}
double BackLineProcessor::recordedSeconds() const { return take.empty() ? 0 : (double) take[0].size() / rate; }
void BackLineProcessor::finishRecording()
{
    armed = false; recording = false; int s1, z1, s2, z2; fifo.prepareToRead (fifo.getNumReady(), s1, z1, s2, z2); for (int c = 0; c < 2; ++c) { auto* p = ring.getReadPointer (c); auto& t = take[(size_t) c]; t.insert (t.end(), p + s1, p + s1 + z1); t.insert (t.end(), p + s2, p + s2 + z2); } fifo.finishedRead (z1 + z2);
    float pk = 0; for (auto& c : take) for (float f : c) pk = jmax (pk, std::abs (f)); if (take[0].size() < (size_t) (rate * 1.5) || pk < 1e-4f) { status = pk < 1e-4f ? "Nothing was recorded. Check audio is reaching this track" : "That was too short. Record at least one bar"; take.clear(); sendChangeMessage(); return; }
    rip::Audio a; a.rate = rate; a.ch = std::move (take); take.clear(); auto dir = appFolder().getChildFile ("Recordings"); dir.createDirectory(); auto f = dir.getChildFile ("Take " + Time::getCurrentTime().formatted ("%Y-%m-%d %H%M%S") + ".wav");
    if (auto os = f.createOutputStream()) { WavAudioFormat w; if (std::unique_ptr<AudioFormatWriter> wr { w.createWriterFor (os.get(), a.rate, 2, 24, {}, 0) }) { os.release(); const float* p[] = { a.ch[0].data(), a.ch[1].data() }; wr->writeFromFloatArrays (p, 2, (int) a.ch[0].size()); } }
    sourceFile = f; keepIdea = false; set.shift = 0; recPpq = wrapperType == wrapperType_Standalone ? -1 : jmax (0.0, recBeat.load()); setSource (std::move (a), "Recorded take"); analyse(); if (overflow) warning = "Some audio was dropped while recording. Consider recording again";
}

// ------------------------------------------------------------------ listening
void BackLineProcessor::analyse() { if (busy() || ! audio) return; cancelled = false; prog = 0; jobError.clear(); fresh.reset(); stage = "Starting"; startThread (Priority::normal); sendChangeMessage(); }
void BackLineProcessor::run()
{
    std::shared_ptr<rip::Analysis> A; String err;
    try {
        if (! engine) { auto d = modelFolder(); if (d == File()) throw std::runtime_error ("The model files are missing. Run the LLG BackLine installer again");
            auto lib = d.getChildFile (
               #if JUCE_WINDOWS
                "llg_ort.dll"
               #elif JUCE_MAC
                "llg_ort.dylib"
               #else
                "llg_ort.so"
               #endif
                ); engine = std::make_unique<rip::Engine> (d.getFullPathName().toStdString(), lib.getFullPathName().toStdString()); }
        rip::Params P; P.passes = 1; P.raw = true;
        A = engine->analyse (*audio, bl::modeFor ((bl::Source) set.source), [this] (float p, const char* s) { prog = p; { const ScopedLock l (jobLock); stage = s; } return ! (cancelled || threadShouldExit()); }, P);
    } catch (const std::exception& e) { err = String::fromUTF8 (e.what()); } catch (...) { err = "Something went wrong while listening"; }
    const ScopedLock l (jobLock); fresh = A; jobError = err;
}
void BackLineProcessor::timerCallback()
{
    if (reload && ! busy()) { reload = false; if (sourceFile.existsAsFile()) loadFile (sourceFile); keepIdea = keepIdea && busy(); }
    if (recording) { int s1, z1, s2, z2; fifo.prepareToRead (fifo.getNumReady(), s1, z1, s2, z2); for (int c = 0; c < 2 && ! take.empty(); ++c) { auto* p = ring.getReadPointer (c); auto& t = take[(size_t) c]; t.insert (t.end(), p + s1, p + s1 + z1); t.insert (t.end(), p + s2, p + s2 + z2); } fifo.finishedRead (z1 + z2); if (stopSeen || recordedSeconds() > 900) finishRecording(); }
    if (! isThreadRunning()) { std::shared_ptr<rip::Analysis> a; String e; { const ScopedLock l (jobLock); a = std::move (fresh); fresh.reset(); e = jobError; jobError.clear(); } if (a) { heard = a; listened(); } else if (e.isNotEmpty()) { status = e == "cancelled" ? String ("Cancelled") : e; keepIdea = false; sendChangeMessage(); } }
    else { const ScopedLock l (jobLock); status = stage + "  " + String (roundToInt (prog * 100)) + "%"; sendChangeMessage(); }
    if (std::abs (tempo() - lastTempo) > .005 && heard && ! busy()) timingChanged();
}
void BackLineProcessor::listened() { found = bl::findTempo (*heard); if (! set.followHost || hostBpm <= 0) { if (found.confidence > .3f && ! keepIdea) set.bpm = found.bpm; } timingChanged(); }
void BackLineProcessor::checkTempo()
{
    if (found.confidence < .5f) return; const double t = tempo(); for (double k : { 1.0, .5, 2.0, 2.0 / 3, 1.5, .75, 4.0 / 3 }) if (std::abs (found.bpm * k / t - 1) < .012) return;
    warning = "This audio sounds like " + String (found.bpm, 1) + " BPM but the tempo is " + String (t, 1);
}
void BackLineProcessor::place()
{
    const double spb = 60 / tempo(); refPpq = set.shift; if (recPpq >= 0) { const double bar = std::floor (recPpq / 4 + 1e-6) * 4; origin = (bar - recPpq + set.shift) * spb; refPpq += bar; } else origin = (found.confidence > .5f && set.source != (int) bl::Source::Vocal && std::abs (found.bpm / tempo() - 1) < .012 ? found.phase : 0) + set.shift * spb;
}
void BackLineProcessor::timingChanged()
{
    lastTempo = tempo(); if (! heard) return; if (warning.startsWith ("This audio")) warning.clear(); checkTempo(); place(); harmony = bl::Harmony (*heard, (bl::Source) set.source, tempo(), origin);
    if (keepIdea && ready()) { keepIdea = false; grooveChanged(); status = "Ready"; sendChangeMessage(); return; } keepIdea = false; rewrite();
}
void BackLineProcessor::rewrite()
{
    if (! heard) { sendChangeMessage(); return; } if (set.autoKey) { auto k = bl::findKey (*heard, (bl::Source) set.source, harmony); set.root = k.root; set.scale = k.scale; }
    static const int bars[] = { 4, 8, 0 }; static const double slots[] = { 2, 4, 8 }; bl::Shape s; s.loopBars = bars[jlimit (0, 2, set.loop)]; s.slotBeats = slots[jlimit (0, 2, set.rate)]; s.style = set.style; s.seed = set.seed; ideas = bl::suggest (harmony, key(), s, 8); history.clear();
    if (ideas.empty()) { idea = {}; chosen = -1; status = "No notes found to work with. Try a different source"; grooveChanged(); return; } status = "Pick an idea, then click any chord to change it"; choose (0);
}
void BackLineProcessor::choose (int i) { if (! isPositiveAndBelow (i, (int) ideas.size())) return; chosen = i; idea = ideas[(size_t) i]; history.clear(); melodies.clear(); grooveChanged(); }

// ------------------------------------------------------------------ editing
void BackLineProcessor::remember() { history.push_back (idea); if (history.size() > 50) history.erase (history.begin()); }
void BackLineProcessor::editChord (int i, const bl::Chord& c) { if (! isPositiveAndBelow (i, (int) idea.chords.size())) return; remember(); auto& d = idea.chords[(size_t) i]; d.root = c.root; d.type = c.type; bl::refreshFit (harmony, idea); grooveChanged(); }
void BackLineProcessor::splitChord (int i) { if (! isPositiveAndBelow (i, (int) idea.chords.size()) || idea.chords[(size_t) i].len < 2) return; remember(); auto c = idea.chords[(size_t) i]; const double h = c.len / 2; idea.chords[(size_t) i].len = h; c.start += h; c.len = h; idea.chords.insert (idea.chords.begin() + i + 1, c); grooveChanged(); }
void BackLineProcessor::removeChord (int i) { if (idea.chords.size() < 2 || ! isPositiveAndBelow (i, (int) idea.chords.size())) return; remember(); auto c = idea.chords[(size_t) i]; if (i > 0) idea.chords[(size_t) i - 1].len += c.len; else { idea.chords[1].start = 0; idea.chords[1].len += c.len; } idea.chords.erase (idea.chords.begin() + i); bl::refreshFit (harmony, idea); grooveChanged(); }
void BackLineProcessor::addPassing (int i) { auto old = idea; if (bl::passingChord (harmony, key(), idea, i)) { history.push_back (old); grooveChanged(); } }
void BackLineProcessor::chooseMelody (int i) { if (isPositiveAndBelow (i, (int) melodies.size())) { melody = i; grooveChanged(); } }
void BackLineProcessor::moreMelodies() { ++set.melodyBatch; melodies.clear(); grooveChanged(); }
void BackLineProcessor::melodyStyleChanged() { melodies.clear(); grooveChanged(); }
void BackLineProcessor::undo() { if (history.empty()) return; idea = history.back(); history.pop_back(); grooveChanged(); }

void BackLineProcessor::grooveChanged()
{
    if (ready()) { parts[0] = bl::writeChords (idea, set.groove); parts[1] = bl::writeBass (idea, key(), set.groove); parts[2] = bl::writeDrums (idea, set.groove);
        if (melodies.empty()) { melodies = bl::suggestMelodies (idea, key(), harmony, set.groove, set.melodyBatch, 6); melody = 0; }
        if (isPositiveAndBelow (melody, (int) melodies.size())) parts[3] = bl::writeMelody (idea, key(), harmony, set.groove, melodies[(size_t) melody]); else parts[3].clear(); } else for (auto& p : parts) p.clear();
    auto q = std::make_shared<Live>(); for (int i = 0; i < 4; ++i) if (set.on[i]) q->parts[i] = parts[i]; q->beats = ready() ? bl::partBeats (idea) : 4; q->bpm = tempo(); q->origin = origin; q->ref = refPpq; q->audio = audio; q->end = jmax (1.0, (seconds - origin) / 60 * q->bpm); q->withDaw = set.withDaw; q->midiOut = set.midiOut; for (int i = 0; i < 5; ++i) q->level[i] = std::pow (set.level[i] / 80.f, 2.f); q->pump = set.pump / 100.f;
    { SpinLock::ScopedLockType l (liveLock); std::swap (live, q); } sendChangeMessage();
}
void BackLineProcessor::play (bool p) { if (p && ! audio && ! ready()) return; playing = p; sendChangeMessage(); }

// ------------------------------------------------------------------ export
static const char* const partName[] = { "Chords", "Bass", "Drums", "Melody" };
static File outFile (const String& kind, const String& src, int part, const char* ext) { auto d = appFolder().getChildFile (kind); d.createDirectory(); auto n = src.upToLastOccurrenceOf (".", false, false); if (n.isEmpty()) n = src.isEmpty() ? String ("BackLine") : src; return d.getChildFile (File::createLegalFileName (n + " " + partName[part]) + ext); }
File BackLineProcessor::makeMidi (int part, File t)
{
    if (! isPositiveAndBelow (part, 4) || parts[part].empty()) return {}; if (t == File()) t = outFile ("MIDI", sourceName, part, ".mid"); const double spb = 60 / tempo(); std::vector<rip::Note> n; for (auto& q : parts[part]) n.push_back ({ q.start * spb, (q.start + q.len) * spb, q.pitch, q.vel });
    auto b = rip::midiBytes (n, tempo(), part == 2, partName[part]); return t.replaceWithData (b.data(), b.size()) ? t : File();
}
File BackLineProcessor::makeWav (int part)
{   // plays the loop twice and keeps the second pass, so reverb-free tails wrap and the file loops cleanly
    if (! isPositiveAndBelow (part, 4) || parts[part].empty()) return {}; auto t = outFile ("WAV", sourceName, part, ".wav"); const double sr = 44100, beats = bl::partBeats (idea), bps = tempo() / 60 / sr; const int len = roundToInt (beats / bps), B = 512; PartSynth s; s.prepare (sr); AudioBuffer<float> out (2, len * 2 + B); out.clear();
    for (int i = 0; i < len * 2; i += B) { const double b0 = i * bps, b1 = (i + B) * bps; for (auto& q : parts[part]) { double at = q.start + std::ceil ((b0 - q.start) / beats - 1e-9) * beats; if (at >= b0 - 1e-9 && at < b1) s.start ((PartSynth::Part) part, q.pitch, q.vel, q.len / bps / sr, jlimit (0, B - 1, (int) ((at - b0) / bps))); } s.render ((PartSynth::Part) part, out.getWritePointer (0, i), out.getWritePointer (1, i), B); }
    if (part != 2) for (int i = 0; i < len; ++i) { const float g = pumpGain (i * bps, set.pump / 100.f); for (int c = 0; c < 2; ++c) out.getWritePointer (c)[len + i] *= g; } const float pk = out.getMagnitude (len, len); if (pk > 0) out.applyGain (len, len, .7f / pk);
    t.deleteFile(); auto os = t.createOutputStream(); if (! os) return {}; WavAudioFormat w; std::unique_ptr<AudioFormatWriter> wr (w.createWriterFor (os.get(), sr, 2, 24, {}, 0)); if (! wr) return {}; os.release(); wr->writeFromAudioSampleBuffer (out, len, len); return t;
}

// ------------------------------------------------------------------ project state
void BackLineProcessor::getStateInformation (MemoryBlock& m)
{
    ValueTree v ("BackLine"); auto& s = set; auto put = [&] (const char* k, const var& x) { v.setProperty (k, x, nullptr); }; auto& g = s.groove; put ("source", s.source); put ("root", s.root); put ("scale", s.scale); put ("autoKey", s.autoKey); put ("host", s.followHost); put ("daw", s.withDaw); put ("mout", s.midiOut); put ("bpm", s.bpm); put ("loop", s.loop); put ("rate", s.rate); put ("shift", s.shift); put ("style", s.style); put ("seed", s.seed); put ("cp", g.chordPattern); put ("vo", g.voicing); put ("bp", g.bassPattern); put ("ds", g.drumStyle); put ("kick", g.kick); put ("oct", g.octave); put ("boct", g.bassOctave); put ("pump", s.pump); for (int i = 0; i < 5; ++i) put (("lv" + std::to_string (i)).c_str(), s.level[i]); for (int i = 0; i < 4; ++i) put (("on" + std::to_string (i)).c_str(), s.on[i]);
    put ("file", sourceFile.getFullPathName()); put ("name", sourceName); put ("rec", recPpq); put ("ref", refPpq); put ("chosen", chosen); put ("ms", g.melodyStyle); put ("moct", g.melodyOctave); put ("mbatch", s.melodyBatch); put ("mpick", melody); { StringArray a; for (int m : melodies) a.add (String (m)); put ("melodies", a.joinIntoString (" ")); } auto save = [&] (const bl::Idea& I, const char* tag) { ValueTree t (tag); t.setProperty ("beats", I.beats, nullptr).setProperty ("fit", I.fit, nullptr); String c; for (auto& q : I.chords) c << q.start << " " << q.len << " " << q.root << " " << q.type << " "; t.setProperty ("c", c, nullptr); v.appendChild (t, nullptr); }; save (idea, "Now"); for (auto& I : ideas) save (I, "Idea"); MemoryOutputStream z (m, false); v.writeToStream (z);
}
void BackLineProcessor::setStateInformation (const void* d, int n)
{
    auto v = ValueTree::readFromData (d, (size_t) n); if (! v.hasType ("BackLine")) return; auto& s = set; auto& g = s.groove; auto num = [&] (const char* k, int lo, int hi) { return jlimit (lo, hi, (int) v[k]); };
    s.source = num ("source", 0, 3); s.root = num ("root", 0, 11); s.scale = num ("scale", 1, rip::numScales() - 1); s.autoKey = v["autoKey"]; s.followHost = v["host"]; s.withDaw = v["daw"]; s.midiOut = v["mout"]; s.bpm = jlimit (40.0, 240.0, (double) v["bpm"]); s.loop = num ("loop", 0, 2); s.rate = num ("rate", 0, 2); s.shift = num ("shift", 0, 3); s.style = num ("style", 0, bl::numStyles() - 1); s.seed = num ("seed", 0, 1 << 20); g.chordPattern = num ("cp", 0, bl::numChordPatterns() - 1); g.voicing = num ("vo", 0, bl::numVoicings() - 1); g.bassPattern = num ("bp", 0, bl::numBassPatterns() - 1); g.drumStyle = num ("ds", 0, bl::numDrumStyles() - 1); g.kick = v["kick"]; g.octave = num ("oct", -1, 1); g.bassOctave = num ("boct", -1, 1); s.pump = jlimit (0.f, 100.f, (float) v["pump"]); for (int i = 0; i < 5; ++i) s.level[i] = jlimit (0.f, 100.f, (float) v.getProperty (("lv" + std::to_string (i)).c_str(), 72)); for (int i = 0; i < 4; ++i) s.on[i] = v[("on" + std::to_string (i)).c_str()];      // a 0.1 project has no melody, so it stays off
    g.melodyStyle = num ("ms", 0, bl::numMelodyStyles() - 1); g.melodyOctave = num ("moct", -1, 1); s.melodyBatch = num ("mbatch", 0, 1 << 20); melodies.clear(); for (auto& t : StringArray::fromTokens (v["melodies"].toString(), " ", "")) if (t.isNotEmpty() && melodies.size() < 6) melodies.push_back (t.getIntValue()); melody = jlimit (0, 5, (int) v["mpick"]); if (melody >= (int) melodies.size()) melody = 0;
    ideas.clear(); idea = {}; history.clear(); for (auto t : v) { bl::Idea I; I.beats = jlimit (1.0, 8192.0, (double) t["beats"]); I.fit = t["fit"]; auto w = StringArray::fromTokens (t["c"].toString().trim(), " ", ""); for (int i = 0; i + 3 < w.size(); i += 4) I.chords.push_back ({ w[i].getDoubleValue(), jmax (.25, w[i + 1].getDoubleValue()), jlimit (0, 11, w[i + 2].getIntValue()), jlimit (0, bl::numTypes() - 1, w[i + 3].getIntValue()) }); if (I.chords.empty()) continue; if (t.hasType ("Now")) idea = I; else ideas.push_back (I); }
    chosen = num ("chosen", -1, (int) ideas.size() - 1); recPpq = v["rec"]; refPpq = v["ref"]; sourceName = v["name"].toString(); const auto f = v["file"].toString(); sourceFile = File::isAbsolutePath (f) ? File (f) : File(); keepIdea = ready(); reload = sourceFile.existsAsFile(); if (sourceName.isNotEmpty()) status = reload ? "Reloading your audio" : "The original audio has moved. Your ideas are still here"; grooveChanged();
}
AudioProcessorEditor* BackLineProcessor::createEditor() { return new BackLineEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BackLineProcessor(); }
