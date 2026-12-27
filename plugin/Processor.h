#pragma once
#include <JuceHeader.h>
#include "../src/Engine.h"
#include <map>
#include <set>

struct Settings {
    int mode = 0; float sensitivity = 50, minNote = 50, length = 100, quantise = 0, swing = 0; int grid = 3; int root = 0, scale = 0; double bpm = 120; bool followHost = true, everyHit = true; float blend = 50; int low = 0, high = 127;
};

class RipProcessor : public juce::AudioProcessor, public juce::ChangeBroadcaster, private juce::Thread, private juce::Timer
{
public:
    RipProcessor(); ~RipProcessor() override;
    const juce::String getName() const override { return "LLG MidiRip"; }
    void prepareToPlay (double r, int) override; void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override { auto o = l.getMainOutputChannelSet(); return (o == juce::AudioChannelSet::mono() || o == juce::AudioChannelSet::stereo()) && o == l.getMainInputChannelSet(); }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override; bool hasEditor() const override { return true; }
    bool acceptsMidi() const override { return false; } bool producesMidi() const override { return false; } bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0; } int getNumPrograms() override { return 1; } int getCurrentProgram() override { return 0; } void setCurrentProgram (int) override {} const juce::String getProgramName (int) override { return {}; } void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override; void setStateInformation (const void*, int) override;

    // --- message-thread API used by the editor
    bool loadFile (const juce::File&); void setMode (int); void analyse(); void cancel() { cancelled = true; }
    void settingsChanged (bool needsDecode); void deleteNote (int index); void undoDelete(); bool canUndo() const { return ! deleted.empty(); }
    void arm (bool); bool isArmed() const { return armed; } bool isRecording() const { return recording; } double recordedSeconds() const;
    void play (bool); bool isPlaying() const { return playing; } double position() const { return playPos.load(); } void seek (double s) { seekTo = s; playPos = s; }
    juce::File makeMidiFile (juce::File target = {});
    double tempo() const { return set.followHost && hostBpm > 0 ? hostBpm.load() : set.bpm; }
    bool busy() const { return isThreadRunning(); } float progress() const { return prog; }
    Settings set; std::vector<rip::Note> notes;                 // final notes, as they will be exported
    juce::String status { "Drop a stem here to start" }, sourceName; std::vector<float> peaks; double seconds = 0; juce::String detected; int peakRate = 100;
    juce::File modelFolder() const; std::function<void()> onWait;
private:
    void run() override; void timerCallback() override; void decode(); void rebuildPreview(); void setSource (rip::Audio&&, const juce::String&, double startBeat); void finishRecording();
    std::unique_ptr<rip::Engine> engine; std::shared_ptr<rip::Audio> audio; std::map<int, std::shared_ptr<rip::Analysis>> cache; std::shared_ptr<rip::Analysis> fresh; int jobMode = 0; juce::String jobError, stage; juce::CriticalSection jobLock;
    std::vector<rip::Note> raw; std::vector<std::pair<double, int>> deleted; juce::File sourceFile; double startBeat = 0; std::vector<int> rawIndex;
    std::atomic<float> prog { 0 }; std::atomic<bool> cancelled { false }, armed { false }, recording { false }, playing { false }, stopSeen { false }; std::atomic<double> hostBpm { 0 }, playPos { 0 }, seekTo { -1 }, recBeat { 0 }; double rate = 44100;
    // recording: audio thread -> fifo -> timer
    juce::AbstractFifo fifo { 1 << 19 }; juce::AudioBuffer<float> ring { 2, 1 << 19 }; std::vector<std::vector<float>> take; std::atomic<bool> overflow { false };
    // playback buffers, swapped under a try-lock so the audio thread never waits
    struct Play { std::vector<float> l, r, midi; double rate = 44100; }; std::shared_ptr<Play> pb; juce::SpinLock pbLock; std::atomic<float> gA { .7f }, gM { .7f }; double lastTempo = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RipProcessor)
};
