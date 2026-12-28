#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include "PianoEngine.h"
#include "ChordEngine.h"

class VaporKeysProcessor : public juce::AudioProcessor
{
public:
    static constexpr int numSlots = 8;
    static constexpr int uiSource = 1000;
    static constexpr int triggerKeys[numSlots] = { 36, 38, 40, 41, 43, 45, 47, 48 }; // white keys C1..C2

    VaporKeysProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Vapor Keys"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 3.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // ---- UI -> audio thread -----------------------------------------------
    void uiChordOn (const Chords::Spec& spec, float velocity, bool autoRelease);
    void uiChordOff();
    void uiNoteOn (int note);
    void uiNoteOff (int note);
    Chords::Spec getSlot (int i) const { return Chords::Spec::unpack (slots[(size_t) i].load()); }
    void setSlot (int i, const Chords::Spec& s) { slots[(size_t) i].store (s.pack()); }
    int  selectedSlot = 0;   // UI thread only (saved in state)

    // ---- audio thread -> UI -----------------------------------------------
    std::atomic<uint64_t> soundingLo { 0 }, soundingHi { 0 };   // keys currently down
    std::atomic<uint64_t> chordLo { 0 }, chordHi { 0 };         // notes of last voiced chord
    std::atomic<int> lastTriggeredSlot { -1 };
    std::atomic<int> triggerCounter { 0 };
    std::atomic<float> outputLevel { 0.0f };
    std::atomic<int> playingSlot { -1 };        // player: slot currently playing, -1 = stopped
    std::atomic<float> playProgress { 0.0f };   // player: 0..1 within the current chord
    std::atomic<float> currentBpm { 90.0f };
    std::atomic<bool> syncActive { false };     // player follows the host transport

    juce::AudioProcessorValueTreeState apvts;

private:
    struct Command { int type; uint32_t spec; float velocity; bool autoRelease; };
    enum { CmdChordOn, CmdChordOff, CmdNoteOn, CmdNoteOff };
    juce::AbstractFifo fifo { 64 };
    std::array<Command, 64> commands;

    struct ActiveChord
    {
        int source = -1;
        Chords::Notes notes;
        std::array<bool, 8> fired {};
        int autoReleaseIn = -1;   // samples, -1 = held
    };
    struct Pending { int note; int velocity; int at; int chord; int idx; };

    void startChord (int source, const Chords::Spec&, int velocity, int pos, int autoReleaseSamples);
    void stopChord (int source, int pos);
    void emitNoteOn (int note, int velocity, int pos);
    void emitNoteOff (int note, int pos);
    void publishMask (const Chords::Notes&);

    // ---- auto-play player ---------------------------------------------------
    struct PlayerEvent { double beat; int note; int velocity; bool on; };
    void runPlayer (int n);
    void playerStep (int64_t step);
    void playerSchedule (double beat, int note, int velocity, double lengthBeats);
    void playerStrike (double beat, const int* notes, int count, int velocity, double lengthBeats, bool strum);
    void playerFlush (int pos);
    std::array<PlayerEvent, 512> playerEvents;
    int numPlayerEvents = 0;
    std::array<int, 128> playerHeld {};
    bool playerRunning = false;
    double playerBeat = 0.0, playerB0 = 0.0, playerBps = 0.0;
    int playerChordSlot = -1;
    int64_t playerChordStart = INT64_MIN;
    Chords::Notes playerNotes, playerPrevUpper;
    uint32_t playerSeed = 777u;

    PianoEngine engine;
    juce::Reverb reverb;
    std::array<std::atomic<uint32_t>, numSlots> slots;
    std::array<ActiveChord, 16> active;
    std::array<Pending, 128> pending;
    int numPending = 0;
    std::array<int, 128> chordRefCount {};
    Chords::Notes previousUpper;
    juce::MidiBuffer events, midiOut;
    juce::SmoothedValue<float> volume;
    std::array<bool, 128> keyState {};
    double sr = 44100.0;

    std::atomic<float>* pTone; std::atomic<float>* pHammer; std::atomic<float>* pDecay; std::atomic<float>* pRelease;
    std::atomic<float>* pUnison; std::atomic<float>* pWidth; std::atomic<float>* pRoom; std::atomic<float>* pStrum;
    std::atomic<float>* pVolume; std::atomic<float>* pTrigger;
    std::atomic<float>* pPlay; std::atomic<float>* pSync; std::atomic<float>* pTempo;
    std::atomic<float>* pPattern; std::atomic<float>* pChordLen; std::atomic<float>* pLoop;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VaporKeysProcessor)
};
