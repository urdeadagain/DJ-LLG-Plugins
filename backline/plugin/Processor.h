#pragma once
#include <JuceHeader.h>
#include "Synth.h"

struct Settings {
    int source = 0, root = 0, scale = 1; bool autoKey = true, followHost = true, withDaw = true, midiOut = false; double bpm = 128; int loop = 0, rate = 1, shift = 0, style = 0, seed = 0, colour = 0;
    bl::Groove groove; float level[5] = { 70, 70, 75, 75, 72 }, pump = 35; bool on[4] = { true, true, true, true };   // parts: chords, bass, drums, melody. level[0] is the source audio
};

// What each page keeps to itself, so switching between them never loses work
struct Page { std::vector<bl::Idea> ideas, history; bl::Idea idea; int chosen = -1, root = 0, scale = 2, loop = 0, rate = 1, style = 0, seed = 0; bl::Groove groove; std::vector<int> melodies; int melody = 0, melodyBatch = 0; std::vector<int> grooves; int drum = 0, drumBatch = 0; bool drumAuto = true; };

class BackLineProcessor : public juce::AudioProcessor, public juce::ChangeBroadcaster, private juce::Thread, private juce::Timer
{
public:
    BackLineProcessor(); ~BackLineProcessor() override;
    const juce::String getName() const override { return "LLG BackLine"; }
    void prepareToPlay (double, int) override; void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override { auto o = l.getMainOutputChannelSet(); return (o == juce::AudioChannelSet::mono() || o == juce::AudioChannelSet::stereo()) && o == l.getMainInputChannelSet(); }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override; bool hasEditor() const override { return true; }
    bool acceptsMidi() const override { return false; } bool producesMidi() const override { return true; } bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0; } int getNumPrograms() override { return 1; } int getCurrentProgram() override { return 0; } void setCurrentProgram (int) override {} const juce::String getProgramName (int) override { return {}; } void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override; void setStateInformation (const void*, int) override;

    // ---- message-thread API used by the editor
    bool loadFile (const juce::File&, bool restoring = false); void analyse(); void cancel() { cancelled = true; }
    void arm (bool); bool isArmed() const { return armed; } bool isRecording() const { return recording; } double recordedSeconds() const;
    void play (bool); bool isPlaying() const { return playing; } bool hearing() const { return playing || synced; } double position() const { return pos; } void seek (double beat) { seekTo = beat; pos = beat; }
    void timingChanged();                                       // tempo or bar position: listen again on the new grid
    void rewrite();                                             // key, style, loop or rate: new list of ideas
    void grooveChanged();                                       // patterns, levels: same chords, new parts
    void choose (int); void editChord (int, const bl::Chord&); void splitChord (int); void removeChord (int); void addPassing (int); void undo(); void chooseMelody (int); void moreMelodies(); void melodyStyleChanged(); void chooseDrums (int); void moreDrums(); void drumStyleChanged(); bool canUndo() const { return ! history.empty(); }
    std::vector<bl::Chord> alternatives (int i) const { return bl::alternatives (hears(),  key(), idea, i, 12); } float fitOf (const bl::Chord& c) const { return bl::chordFit (hears(), c, idea.beats); }
    // ---- the Chords page
    bool writing() const { return chordsPage; } void showPage (bool chords); void rerollChords (int index = -1); void lockChord (int); int numLocked() const; void setKey (int root, int scale); void setColour (int); void relist();
    juce::File makeMidi (int part, juce::File target = {}); juce::File makeWav (int part); juce::String exportName() const;
    double tempo() const { return set.followHost && hostBpm > 0 ? hostBpm.load() : set.bpm; } bl::Key key() const { return { set.root, set.scale, 1 }; }
    bool busy() const { return isThreadRunning(); } float progress() const { return prog; } bool ready() const { return ! idea.chords.empty(); }

    Settings set; std::vector<bl::Idea> ideas; bl::Idea idea; int chosen = -1; std::vector<bl::BeatNote> parts[4]; std::vector<int> melodies; int melody = 0, melodyBatch = 0;      // melodies: seeds on offer, melody: the one playing
    std::vector<int> grooves; int drum = 0, drumBatch = 0; bool drumAuto = true;      // the same for drums. drumAuto: each chord idea brings its own groove until you pick one
    juce::String status { "Drop a loop, stem or vocal here to start" }, warning, sourceName; std::vector<float> peaks; int peakRate = 200; double seconds = 0, origin = 0;
    juce::File modelFolder() const;
private:
    void run() override; void timerCallback() override; void listened(); void place(); void finishRecording(); void setSource (rip::Audio&&, const juce::String&); void remember(); void write(); void checkTempo();
    std::unique_ptr<rip::Engine> engine; std::shared_ptr<rip::Audio> audio; std::shared_ptr<rip::Analysis> heard, fresh; juce::CriticalSection jobLock; juce::String jobError, stage; bl::Harmony harmony; bl::Tempo found; std::vector<bl::Idea> history; bool keepIdea = false, reload = false, chordsPage = false; Page other; double heardTempo = 0; unsigned rolls = 0;
    const bl::Harmony& hears() const { static const bl::Harmony none; return chordsPage ? none : harmony; } void swapPages(); bl::Recipe recipe() const; void setGrooveFromStyle();
    juce::File sourceFile; double recPpq = -1, refPpq = 0, lastTempo = 0;
    std::atomic<float> prog { 0 }; std::atomic<bool> cancelled { false }, armed { false }, recording { false }, stopSeen { false }, playing { false }, synced { false }, overflow { false }; std::atomic<double> hostBpm { 0 }, pos { 0 }, seekTo { -1 }, recBeat { 0 }; double rate = 44100, expect = -1;
    juce::AbstractFifo fifo { 1 << 19 }; juce::AudioBuffer<float> ring { 2, 1 << 19 }, mixL { 1, 0 }; std::vector<std::vector<float>> take;
    // everything the audio thread needs, swapped under a try-lock so it never waits
    struct Live { std::vector<bl::BeatNote> parts[4]; double beats = 0, bpm = 128, origin = 0, ref = 0, end = 0; std::shared_ptr<rip::Audio> audio; bool withDaw = true, midiOut = false; float level[5] {}, pump = 0; int kit = 0; };
    std::shared_ptr<Live> live; juce::SpinLock liveLock; PartSynth synth; struct Off { int ch, pitch; double left; }; std::vector<Off> offs;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BackLineProcessor)
};
