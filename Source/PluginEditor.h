#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

namespace VK
{
    const juce::Colour bgTop    { 0xff15111f };
    const juce::Colour bgBottom { 0xff09070e };
    const juce::Colour panel    { 0xff100c19 };
    const juce::Colour panel2   { 0xff1a1528 };
    const juce::Colour accentA  { 0xff8b5cff };
    const juce::Colour accentB  { 0xffff4fd8 };
    const juce::Colour accentC  { 0xff4fd8ff };
    const juce::Colour text     { 0xffe9e4f5 };
    const juce::Colour dimText  { 0xff7d7592 };
    juce::Font font (float size, bool bold = false);
}

class VKLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
};

class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::String& name);
    void resized() override;
    void paint (juce::Graphics&) override;
private:
    juce::Slider slider;
    juce::String name, valueText;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// "<  value  >" stepper card
class Stepper : public juce::Component
{
public:
    std::function<void (int delta)> onStep;
    juce::String title, value;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
};

class ChordWheel : public juce::Component
{
public:
    std::function<void (int root, bool minor)> onPress;
    std::function<void()> onRelease, onCentre;
    int key = 0;
    Chords::Spec current;
    bool hasCurrent = false;
    juce::String centreName, centreNotes;
    void setRotationTarget (float r) { rotationTarget = r; }
    bool animate();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
private:
    struct Hit { int ring = -1, pos = -1; };   // ring 0 = major, 1 = minor, 2 = centre
    Hit hitAt (juce::Point<float>) const;
    Hit hover, pressed;
    float rotation = 0.0f, rotationTarget = 0.0f;
};

class ExtensionPanel : public juce::Component
{
public:
    std::function<void (int ext)> onSelect;
    int selected = 0;
    bool minor = false;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    std::function<void()> onRelease;
private:
    juce::Rectangle<float> cell (int i) const;
};

class KeyboardView : public juce::Component
{
public:
    uint64_t soundLo = 0, soundHi = 0, chordLo = 0, chordHi = 0;
    bool triggerZone = true;
    std::function<void (int)> onNoteOn, onNoteOff;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    static constexpr int lowNote = 36, highNote = 96;
private:
    juce::Rectangle<float> keyRect (int note) const;
    int noteAt (juce::Point<float>) const;
    int heldNote = -1;
};

// Step through a parameter's values: "<  value  >", optionally drag up/down
class ParamStepper : public juce::Component
{
public:
    ParamStepper (juce::RangedAudioParameter&, const juce::String& title, bool draggable);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    juce::String overrideText;   // shown instead of the value when set (e.g. host tempo)
private:
    void step (float delta);
    juce::RangedAudioParameter& param;
    juce::ParameterAttachment attachment;
    juce::String title;
    bool draggable;
    float dragStartValue = 0.0f;
    bool dragged = false;
};

class ToggleParam : public juce::Component
{
public:
    ToggleParam (juce::RangedAudioParameter&, const juce::String& title, const juce::String& onText, const juce::String& offText);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool dimmed = false;
private:
    juce::RangedAudioParameter& param;
    juce::ParameterAttachment attachment;
    juce::String title, onText, offText;
    bool on = false;
};

class PlayButton : public juce::Component
{
public:
    explicit PlayButton (juce::RangedAudioParameter&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool running = false, waiting = false;
    float pulse = 0.0f;
private:
    juce::RangedAudioParameter& param;
    juce::ParameterAttachment attachment;
    bool on = false;
};

class SlotStrip : public juce::Component
{
public:
    std::function<void (int)> onPress;
    std::function<void()> onRelease;
    std::function<void()> onToggleTrigger;
    std::array<juce::String, VaporKeysProcessor::numSlots> names;
    int selected = 0, flashSlot = -1, playingSlot = -1, loopLen = 4;
    float flash = 0.0f, progress = 0.0f;
    bool triggerOn = true;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    juce::Rectangle<float> slotRect (int i) const;
    juce::Rectangle<float> toggleRect() const;
};

class VaporKeysEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit VaporKeysEditor (VaporKeysProcessor&);
    ~VaporKeysEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override;
    void refresh();
    Chords::Spec& editSpec();
    void commit (bool preview);
    int getKey() const;

    VaporKeysProcessor& proc;
    VKLookAndFeel lnf;
    KeyboardView keyboard;
    ChordWheel wheel;
    ExtensionPanel extensions;
    Stepper keyStep, invStep, octStep, bassStep;
    SlotStrip strip;
    PlayButton playButton;
    ParamStepper patternStep, tempoStep, lengthStep, loopStep;
    ToggleParam syncToggle;
    Knob tone, hammer, decay, release, unison, width, room, strum, volume;
    Chords::Spec spec;
    int lastTriggerCount = 0;
    juce::Image background;
    float bgScale = 0.0f;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VaporKeysEditor)
};
