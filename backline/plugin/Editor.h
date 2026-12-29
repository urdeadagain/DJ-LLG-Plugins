#pragma once
#include "Processor.h"

// Palette from www.djllg.com, shared with MidiRip
namespace ui { const juce::Colour bg (0xff050505), well (0xff080808), panel (0xff101010), line (0xff263244), text (0xffffffff), dim (0xff9ca3af), hot (0xff00d4ff), hotOver (0xff3ce0ff), purple (0xff9b6bff), green (0xff34d399), drum (0xffe5e7eb), onHot (0xff000000), warn (0xffffc857);
    inline juce::Colour part (int i) { return i == 0 ? hot : i == 1 ? purple : i == 3 ? green : drum; } }

struct Look : juce::LookAndFeel_V4 { Look(); void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override; void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override; juce::Font getTextButtonFont (juce::TextButton&, int) override { return juce::Font (14.f); } juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::Font (14.f); } juce::Font getPopupMenuFont() override { return juce::Font (15.f); } };

class IdeaList : public juce::Component { public: explicit IdeaList (BackLineProcessor& q) : p (q) { setMouseCursor (juce::MouseCursor::PointingHandCursor); } void paint (juce::Graphics&) override; void mouseMove (const juce::MouseEvent&) override; void mouseExit (const juce::MouseEvent&) override { over = -1; repaint(); } void mouseDown (const juce::MouseEvent&) override; private: BackLineProcessor& p; int over = -1; int rowH() const { return juce::jmin (62, getHeight() / 8); } };

// waveform, chord blocks and the written notes, all on one timeline
class Stage : public juce::Component { public: explicit Stage (BackLineProcessor& q) : p (q) {} void paint (juce::Graphics&) override; void mouseDown (const juce::MouseEvent&) override; void mouseMove (const juce::MouseEvent&) override; void mouseExit (const juce::MouseEvent&) override { over = -1; repaint(); } std::function<void()> onOpen; void menuFor (int chord);
private: BackLineProcessor& p; int over = -1; static constexpr int ruler = 20; int wave() const { return p.writing() ? 0 : 52; } int lane() const { return p.writing() ? 78 : 58; } double span() const, page() const; float x (double beat) const { return (float) ((beat - page()) / span() * getWidth()); } int chordAt (juce::Point<int>, double* start = nullptr) const; };

class DragPad : public juce::Component, public juce::SettableTooltipClient { public: DragPad (BackLineProcessor& q, int prt, bool w) : p (q), part (prt), wav (w) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); } void paint (juce::Graphics&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override { going = false; } private: BackLineProcessor& p; int part; bool wav, going = false; };

struct Strip : juce::Component { Strip (BackLineProcessor&, int); void paint (juce::Graphics&) override; void resized() override; BackLineProcessor& p; int part; juce::ToggleButton on; juce::ComboBox pattern, extra, octave; juce::ToggleButton kick { "Kick" }; juce::TextButton more { "New" }; juce::Slider level; DragPad midi, wav; };

class BackLineEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::ChangeListener, private juce::Timer {
public: explicit BackLineEditor (BackLineProcessor&); ~BackLineEditor() override; void paint (juce::Graphics&) override; void resized() override; bool isInterestedInFileDrag (const juce::StringArray&) override { return true; } void filesDropped (const juce::StringArray&, int, int) override; void fileDragEnter (const juce::StringArray&, int, int) override { over = true; repaint(); } void fileDragExit (const juce::StringArray&) override { over = false; repaint(); } bool keyPressed (const juce::KeyPress&) override;
private: void changeListenerCallback (juce::ChangeBroadcaster*) override { sync(); } void timerCallback() override; void sync(); void open();
    BackLineProcessor& p; Look look; juce::TextButton audioTab { "From audio" }, chordsTab { "Chords" }, rerollB { "Reroll" }, openB { "Open audio" }, recB { "Record" }, playB { "Play" }, cancelB { "Cancel" }, undoB { "Undo" }, moreB { "New ideas" }; juce::ToggleButton daw { "Play with DAW" }, autoKey { "Auto" }, host { "Host" }, mout { "MIDI out" }; juce::ComboBox browse, colour, pedal, source, root, scale, style, loop, rate, shift; juce::Slider bpm, audioLevel, pump; juce::OwnedArray<juce::Label> labels; IdeaList list; Stage stage; juce::OwnedArray<Strip> strips; std::unique_ptr<juce::FileChooser> chooser; juce::TooltipWindow tips { this, 500 }; bool over = false, syncing = false, wasWriting = false; juce::Rectangle<int> statusArea, prog, mixArea; juce::Label lAudio, lPump;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BackLineEditor) };
