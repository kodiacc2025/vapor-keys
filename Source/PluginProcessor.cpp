#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

APVTS::ParameterLayout VaporKeysProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; });

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "tone", 1 },    "Tone",    NormalisableRange<float> (0, 1), 0.5f, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "hammer", 1 },  "Hammer",  NormalisableRange<float> (0, 1), 0.5f, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "decay", 1 },   "Decay",   NormalisableRange<float> (0, 1), 0.5f, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "release", 1 }, "Release", NormalisableRange<float> (0.03f, 2.0f, 0.001f, 0.45f), 0.22f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v < 1 ? String (roundToInt (v * 1000)) + " ms" : String (v, 2) + " s"; })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "unison", 1 },  "Unison",  NormalisableRange<float> (0, 1), 0.35f, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "width", 1 },   "Width",   NormalisableRange<float> (0, 1), 0.7f, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "room", 1 },    "Room",    NormalisableRange<float> (0, 1), 0.3f, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "strum", 1 },   "Strum",   NormalisableRange<float> (0, 150, 0.1f, 0.6f), 8.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " ms"; })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "volume", 1 },  "Volume",  NormalisableRange<float> (-24, 6, 0.01f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0 ? "+" : "") + String (v, 1) + " dB"; })));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "key", 1 }, "Key",
        StringArray { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "trigger", 1 }, "Chord Trigger", true));

    // auto-play
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "play", 1 }, "Play", false));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "sync", 1 }, "Host Sync", true));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "tempo", 1 }, "Tempo", NormalisableRange<float> (50.0f, 180.0f, 1.0f), 90.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " BPM"; })));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "pattern", 1 }, "Pattern",
        StringArray { "Hold", "Pulse", "8ths", "Arp Up", "Arp Up/Down", "Ballad" }, 5));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "chordlen", 1 }, "Chord Length",
        StringArray { "2 Beats", "1 Bar", "2 Bars" }, 1));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "loop", 1 }, "Loop",
        StringArray { "4 Slots", "8 Slots" }, 0));
    return { p.begin(), p.end() };
}

VaporKeysProcessor::VaporKeysProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    pTone = apvts.getRawParameterValue ("tone");     pHammer  = apvts.getRawParameterValue ("hammer");
    pDecay = apvts.getRawParameterValue ("decay");   pRelease = apvts.getRawParameterValue ("release");
    pUnison = apvts.getRawParameterValue ("unison"); pWidth   = apvts.getRawParameterValue ("width");
    pRoom = apvts.getRawParameterValue ("room");     pStrum   = apvts.getRawParameterValue ("strum");
    pVolume = apvts.getRawParameterValue ("volume"); pTrigger = apvts.getRawParameterValue ("trigger");
    pPlay = apvts.getRawParameterValue ("play");     pSync = apvts.getRawParameterValue ("sync");
    pTempo = apvts.getRawParameterValue ("tempo");   pPattern = apvts.getRawParameterValue ("pattern");
    pChordLen = apvts.getRawParameterValue ("chordlen"); pLoop = apvts.getRawParameterValue ("loop");

    // default progression: Am F C G Dm Am Em G (in C)
    const std::array<std::pair<int, bool>, numSlots> def { { { 9, true }, { 5, false }, { 0, false }, { 7, false },
                                                             { 2, true }, { 9, true }, { 4, true }, { 7, false } } };
    for (int i = 0; i < numSlots; ++i)
    {
        Chords::Spec s; s.root = def[(size_t) i].first; s.minor = def[(size_t) i].second;
        if (i == 4) s.ext = Chords::Seven;
        slots[(size_t) i].store (s.pack());
    }
}

bool VaporKeysProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void VaporKeysProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    engine.prepare (sampleRate);
    reverb.setSampleRate (sampleRate);
    reverb.reset();
    events.ensureSize (4096);
    midiOut.ensureSize (4096);
    volume.reset (sampleRate, 0.05);
    volume.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pVolume->load()));
    for (auto& a : active) a = {};
    numPending = 0;
    chordRefCount.fill (0);
    keyState.fill (false);
    previousUpper = {};
    numPlayerEvents = 0; playerHeld.fill (0); playerRunning = false; playerChordSlot = -1;
    playingSlot.store (-1);
    juce::ignoreUnused (samplesPerBlock);
}

// ---------------------------------------------------------------- UI commands
void VaporKeysProcessor::uiChordOn (const Chords::Spec& spec, float velocity, bool autoRelease)
{
    const auto scope = fifo.write (1);
    if (scope.blockSize1 > 0) commands[(size_t) scope.startIndex1] = { CmdChordOn, spec.pack(), velocity, autoRelease };
}

void VaporKeysProcessor::uiChordOff()
{
    const auto scope = fifo.write (1);
    if (scope.blockSize1 > 0) commands[(size_t) scope.startIndex1] = { CmdChordOff, 0, 0.0f, false };
}

void VaporKeysProcessor::uiNoteOn (int note)
{
    const auto scope = fifo.write (1);
    if (scope.blockSize1 > 0) commands[(size_t) scope.startIndex1] = { CmdNoteOn, (uint32_t) note, 0.75f, false };
}

void VaporKeysProcessor::uiNoteOff (int note)
{
    const auto scope = fifo.write (1);
    if (scope.blockSize1 > 0) commands[(size_t) scope.startIndex1] = { CmdNoteOff, (uint32_t) note, 0.0f, false };
}

// ---------------------------------------------------------------- auto-play player
void VaporKeysProcessor::playerSchedule (double beat, int note, int velocity, double lengthBeats)
{
    if (numPlayerEvents + 2 > (int) playerEvents.size()) return;
    playerEvents[(size_t) numPlayerEvents++] = { beat, note, juce::jlimit (1, 127, velocity), true };
    playerEvents[(size_t) numPlayerEvents++] = { beat + std::max (0.05, lengthBeats), note, 0, false };
}

void VaporKeysProcessor::playerStrike (double beat, const int* notes, int count, int velocity, double lengthBeats, bool strum)
{
    const double strumBeats = strum ? pStrum->load() * 0.001 * playerBps * sr : 0.0;
    for (int i = 0; i < count; ++i)
    {
        playerSeed = playerSeed * 1664525u + 1013904223u;
        const int v = velocity + (int) ((playerSeed >> 24) % 7) - 3;
        playerSchedule (beat + strumBeats * i, notes[i], v, lengthBeats - strumBeats * i);
    }
}

void VaporKeysProcessor::playerFlush (int pos)
{
    for (int k = 0; k < 128; ++k)
        if (playerHeld[(size_t) k] > 0) { playerHeld[(size_t) k] = 0; emitNoteOff (k, pos); }
    numPlayerEvents = 0;
    playerChordSlot = -1;
    playerChordStart = INT64_MIN;
}

// one 16th-note step of the pattern
void VaporKeysProcessor::playerStep (int64_t step)
{
    static constexpr int stepsPerChordTable[] = { 8, 16, 32 };
    const int spc = stepsPerChordTable[juce::jlimit (0, 2, (int) pChordLen->load())];
    const int loopLen = pLoop->load() > 0.5f ? 8 : 4;
    auto floorDiv = [] (int64_t a, int64_t b) { return (a >= 0) ? a / b : -((-a + b - 1) / b); };

    const int64_t chordIndex = floorDiv (step, spc);
    const int inChord = (int) (step - chordIndex * spc);
    const int slot = (int) (((chordIndex % loopLen) + loopLen) % loopLen);

    if (chordIndex * spc != playerChordStart || slot != playerChordSlot)
    {
        playerChordStart = chordIndex * spc;
        playerChordSlot = slot;
        const auto spec = getSlot (slot);
        Chords::Notes upper;
        playerNotes = Chords::voice (spec, playerPrevUpper, &upper);
        playerPrevUpper = upper;
        publishMask (playerNotes);
        playingSlot.store (slot);
        lastTriggeredSlot.store (slot);
        triggerCounter.fetch_add (1);
    }

    const auto spec = getSlot (slot);
    const bool hasBass = spec.bass != Chords::bassOff && playerNotes.count > 1;
    const int bass = playerNotes.n[0];
    const int* up = playerNotes.n.data() + (hasBass ? 1 : 0);
    const int upCount = playerNotes.count - (hasBass ? 1 : 0);
    const int bar = inChord % 16;                         // pattern repeats every bar
    const double beat = (double) step / 4.0;
    const double stepB = 0.25;
    const double toChordEnd = (spc - inChord) * stepB;
    const int pattern = juce::jlimit (0, 5, (int) pPattern->load());

    auto bassHit = [&] (int vel, double len) { if (hasBass) playerSchedule (beat, bass, vel, std::min (len, toChordEnd) - 0.02); };
    auto chord   = [&] (int vel, double len) { playerStrike (beat, up, upCount, vel, std::min (len, toChordEnd) - 0.02, true); };

    switch (pattern)
    {
        case 0: // Hold
            if (inChord == 0) { bassHit (92, toChordEnd); chord (88, toChordEnd); }
            break;
        case 1: // Pulse (quarters)
            if (bar == 0) bassHit (94, 16 * stepB);
            if (bar % 4 == 0) chord (bar == 0 ? 92 : 76, 3.6 * stepB);
            break;
        case 2: // 8ths
            if (bar == 0 || bar == 8) bassHit (90, 7.6 * stepB);
            if (bar % 2 == 0) chord (bar % 4 == 0 ? 84 : 66, 1.7 * stepB);
            break;
        case 3: // Arp up
        case 4: // Arp up/down
            if (bar == 0) bassHit (90, 16 * stepB);
            if (bar % 2 == 0 && upCount > 0)
            {
                const int k = bar / 2 + (inChord / 16) * 8;
                int idx;
                if (pattern == 3 || upCount < 3) idx = k % upCount;
                else { const int cyc = 2 * (upCount - 1); const int m = k % cyc; idx = m < upCount ? m : cyc - m; }
                playerSchedule (beat, up[idx], bar % 4 == 0 ? 84 : 72, std::min (4.0 * stepB, toChordEnd) - 0.02);
            }
            break;
        case 5: // Ballad
            if (bar == 0)  { bassHit (94, 16 * stepB); chord (88, 5.6 * stepB); }
            if (bar == 6)  chord (68, 1.8 * stepB);
            if (bar == 8)  chord (80, 3.8 * stepB);
            if (bar == 12) chord (72, 3.8 * stepB);
            break;
        default: break;
    }
}

void VaporKeysProcessor::runPlayer (int n)
{
    const bool playOn = pPlay->load() > 0.5f;
    double bpm = pTempo->load();
    bool hostPlaying = false, hostHasPos = false;
    double ppq = 0.0;
    if (wrapperType != wrapperType_Standalone)
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
            {
                hostPlaying = pos->getIsPlaying();
                if (auto b = pos->getBpm()) if (*b > 1.0) { if (pSync->load() > 0.5f) bpm = *b; }
                if (auto p = pos->getPpqPosition()) { ppq = *p; hostHasPos = true; }
            }
    const bool sync = pSync->load() > 0.5f && hostHasPos && wrapperType != wrapperType_Standalone;
    syncActive.store (sync);
    currentBpm.store ((float) bpm);

    const bool shouldRun = playOn && (! sync || hostPlaying);
    if (! shouldRun)
    {
        if (playerRunning) playerFlush (0);
        playerRunning = false;
        playingSlot.store (-1);
        return;
    }

    playerBps = bpm / 60.0 / sr;
    if (! playerRunning)
    {
        playerRunning = true;
        playerBeat = sync ? ppq : 0.0;
        playerPrevUpper = {};
        numPlayerEvents = 0;
        playerChordSlot = -1; playerChordStart = INT64_MIN;
    }
    else if (sync && std::abs (ppq - playerBeat) > 0.05)
    {   // host jumped (loop / locate)
        playerFlush (0);
        playerBeat = ppq;
    }
    if (sync) playerBeat = ppq;

    const double b0 = playerBeat, b1 = b0 + n * playerBps;
    playerB0 = b0;
    for (int64_t st = (int64_t) std::ceil (b0 * 4.0 - 1e-9); (double) st < b1 * 4.0; ++st)
        playerStep (st);

    // emit due events: note-offs before note-ons at the same time
    std::sort (playerEvents.begin(), playerEvents.begin() + numPlayerEvents,
               [] (const PlayerEvent& a, const PlayerEvent& b) { return a.beat < b.beat || (! (b.beat < a.beat) && ! a.on && b.on); });
    int keep = 0;
    for (int i = 0; i < numPlayerEvents; ++i)
    {
        const auto& e = playerEvents[(size_t) i];
        if (e.beat < b1)
        {
            const int pos = juce::jlimit (0, n - 1, (int) ((e.beat - b0) / playerBps));
            if (e.on)
            {
                if (playerHeld[(size_t) e.note] > 0) emitNoteOff (e.note, pos);   // re-strike
                ++playerHeld[(size_t) e.note];
                emitNoteOn (e.note, e.velocity, pos);
            }
            else if (playerHeld[(size_t) e.note] > 0 && --playerHeld[(size_t) e.note] == 0)
                emitNoteOff (e.note, pos);
        }
        else playerEvents[(size_t) keep++] = e;
    }
    numPlayerEvents = keep;
    playerBeat = b1;

    static constexpr int spcTable[] = { 8, 16, 32 };
    const double chordBeats = spcTable[juce::jlimit (0, 2, (int) pChordLen->load())] / 4.0;
    playProgress.store ((float) std::fmod (std::max (0.0, b1), chordBeats) / (float) chordBeats);
}

// ---------------------------------------------------------------- chord scheduling
void VaporKeysProcessor::emitNoteOn (int note, int velocity, int pos)
{
    events.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) juce::jlimit (1, 127, velocity)), pos);
}

void VaporKeysProcessor::emitNoteOff (int note, int pos)
{
    events.addEvent (juce::MidiMessage::noteOff (1, note), pos);
}

void VaporKeysProcessor::publishMask (const Chords::Notes& n)
{
    uint64_t lo = 0, hi = 0;
    for (int i = 0; i < n.count; ++i)
    {
        const int x = n.n[(size_t) i];
        if (x < 64) lo |= (1ull << x); else hi |= (1ull << (x - 64));
    }
    chordLo.store (lo); chordHi.store (hi);
}

void VaporKeysProcessor::startChord (int source, const Chords::Spec& spec, int velocity, int pos, int autoReleaseSamples)
{
    stopChord (source, pos);
    int slot = -1;
    for (int i = 0; i < (int) active.size(); ++i) if (active[(size_t) i].source < 0) { slot = i; break; }
    if (slot < 0) return;

    Chords::Notes upper;
    auto notes = Chords::voice (spec, previousUpper, &upper);
    previousUpper = upper;
    publishMask (notes);

    auto& a = active[(size_t) slot];
    a.source = source;
    a.notes = notes;
    a.fired.fill (false);
    a.autoReleaseIn = autoReleaseSamples;

    const float strumSamples = pStrum->load() * 0.001f * (float) sr;
    uint32_t seed = (uint32_t) (source * 7919 + velocity * 31 + numPending);
    for (int i = 0; i < notes.count; ++i)
    {
        seed = seed * 1664525u + 1013904223u;
        const int humanVel = velocity + (int) ((seed >> 24) % 9) - 4 - (i == 0 ? 0 : 6);   // bass a bit louder
        const int at = pos + (int) std::round (strumSamples * (float) i * (1.0f + 0.15f * (float) ((seed >> 16) % 100) / 100.0f));
        if (numPending < (int) pending.size())
            pending[(size_t) numPending++] = { notes.n[(size_t) i], humanVel, at, slot, i };
    }
}

void VaporKeysProcessor::stopChord (int source, int pos)
{
    for (int c = 0; c < (int) active.size(); ++c)
    {
        auto& a = active[(size_t) c];
        if (a.source != source) continue;
        // drop notes not yet strummed
        for (int p = 0; p < numPending;)
            if (pending[(size_t) p].chord == c) pending[(size_t) p] = pending[(size_t) --numPending];
            else ++p;
        for (int i = 0; i < a.notes.count; ++i)
        {
            if (! a.fired[(size_t) i]) continue;
            const int note = a.notes.n[(size_t) i];
            if (--chordRefCount[(size_t) note] <= 0) { chordRefCount[(size_t) note] = 0; emitNoteOff (note, pos); }
        }
        a = {};
    }
}

// ---------------------------------------------------------------- audio
void VaporKeysProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();
    events.clear();

    PianoEngine::Params pp;
    pp.tone = pTone->load(); pp.hammer = pHammer->load(); pp.decay = pDecay->load();
    pp.release = pRelease->load(); pp.unison = pUnison->load(); pp.width = pWidth->load();
    engine.setParams (pp);

    // UI commands
    {
        const auto scope = fifo.read (fifo.getNumReady());
        auto handle = [&] (int start, int size)
        {
            for (int i = start; i < start + size; ++i)
            {
                const auto& c = commands[(size_t) i];
                if (c.type == CmdNoteOn)       midi.addEvent (juce::MidiMessage::noteOn (1, (int) c.spec, (juce::uint8) 96), 0);
                else if (c.type == CmdNoteOff) midi.addEvent (juce::MidiMessage::noteOff (1, (int) c.spec), 0);
                else if (c.type == CmdChordOn)
                    startChord (uiSource, Chords::Spec::unpack (c.spec), (int) (c.velocity * 127.0f), 0,
                                c.autoRelease ? (int) (sr * 0.9) : -1);
                else
                    stopChord (uiSource, 0);
            }
        };
        handle (scope.startIndex1, scope.blockSize1);
        handle (scope.startIndex2, scope.blockSize2);
    }

    // incoming MIDI: chord triggers on C1..C2 white keys, everything else passes through
    const bool triggerOn = pTrigger->load() > 0.5f;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        const int pos = meta.samplePosition;
        if (triggerOn && (m.isNoteOn() || m.isNoteOff()) && m.getNoteNumber() >= 36 && m.getNoteNumber() <= 48)
        {
            int slot = -1;
            for (int i = 0; i < numSlots; ++i) if (triggerKeys[i] == m.getNoteNumber()) slot = i;
            if (slot >= 0)
            {
                if (m.isNoteOn())
                {
                    startChord (m.getNoteNumber(), getSlot (slot), m.getVelocity(), pos, -1);
                    lastTriggeredSlot.store (slot);
                    triggerCounter.fetch_add (1);
                }
                else stopChord (m.getNoteNumber(), pos);
            }
            continue;   // black keys in the trigger zone are ignored
        }
        if (m.isAllNotesOff() || m.isAllSoundOff())
            for (auto& a : active) if (a.source >= 0) stopChord (a.source, pos);
        events.addEvent (m, pos);
    }

    runPlayer (n);

    // auto-released previews
    for (auto& a : active)
        if (a.source >= 0 && a.autoReleaseIn >= 0)
        {
            if (a.autoReleaseIn < n) stopChord (a.source, a.autoReleaseIn);
            else a.autoReleaseIn -= n;
        }

    // strum scheduler
    for (int p = 0; p < numPending;)
    {
        auto& pe = pending[(size_t) p];
        if (pe.at < n)
        {
            emitNoteOn (pe.note, pe.velocity, std::max (0, pe.at));
            ++chordRefCount[(size_t) pe.note];
            active[(size_t) pe.chord].fired[(size_t) pe.idx] = true;
            pending[(size_t) p] = pending[(size_t) --numPending];
        }
        else { pe.at -= n; ++p; }
    }

    // render with sample-accurate events
    auto* L = buffer.getWritePointer (0);
    auto* R = buffer.getWritePointer (1);
    int pos = 0;
    for (const auto meta : events)
    {
        const int at = juce::jlimit (0, n, meta.samplePosition);
        if (at > pos) { engine.render (L + pos, R + pos, at - pos); pos = at; }
        const auto m = meta.getMessage();
        if (m.isNoteOn())       { engine.noteOn (m.getNoteNumber(), m.getFloatVelocity()); keyState[(size_t) m.getNoteNumber()] = true; }
        else if (m.isNoteOff()) { engine.noteOff (m.getNoteNumber()); keyState[(size_t) m.getNoteNumber()] = false; }
        else if (m.isSustainPedalOn())  engine.setSustain (true);
        else if (m.isSustainPedalOff()) engine.setSustain (false);
        else if (m.isAllNotesOff() || m.isAllSoundOff()) { engine.allNotesOff(); keyState.fill (false); }
    }
    if (pos < n) engine.render (L + pos, R + pos, n - pos);

    // room
    juce::Reverb::Parameters rp;
    const float room = pRoom->load();
    rp.roomSize = 0.55f + 0.35f * room; rp.damping = 0.45f; rp.width = 1.0f;
    rp.wetLevel = 0.42f * room; rp.dryLevel = 1.0f - 0.25f * room; rp.freezeMode = 0.0f;
    reverb.setParameters (rp);
    reverb.processStereo (L, R, n);

    volume.setTargetValue (juce::Decibels::decibelsToGain (pVolume->load()));
    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float g = volume.getNextValue();
        // gentle safety soft-clip above -2 dBFS
        auto soft = [] (float x) { const float a = std::abs (x); return a < 0.8f ? x : std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) * 5.0f), x); };
        L[i] = soft (L[i] * g); R[i] = soft (R[i] * g);
        peak = std::max (peak, std::max (std::abs (L[i]), std::abs (R[i])));
    }
    outputLevel.store (std::max (peak, outputLevel.load() * 0.9f));

    uint64_t lo = 0, hi = 0;
    for (int k = 0; k < 128; ++k) if (keyState[(size_t) k]) { if (k < 64) lo |= 1ull << k; else hi |= 1ull << (k - 64); }
    soundingLo.store (lo); soundingHi.store (hi);

    midi.swapWith (events);   // MIDI out = played notes incl. generated chords
}

juce::AudioProcessorEditor* VaporKeysProcessor::createEditor() { return new VaporKeysEditor (*this); }

void VaporKeysProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    juce::String s;
    for (int i = 0; i < numSlots; ++i) s << (juce::int64) slots[(size_t) i].load() << " ";
    state.setProperty ("slots", s.trim(), nullptr);
    state.setProperty ("selected", selectedSlot, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void VaporKeysProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            auto tokens = juce::StringArray::fromTokens (tree.getProperty ("slots").toString(), " ", "");
            for (int i = 0; i < std::min (numSlots, tokens.size()); ++i)
                slots[(size_t) i].store ((uint32_t) tokens[i].getLargeIntValue());
            selectedSlot = juce::jlimit (0, numSlots - 1, (int) tree.getProperty ("selected", 0));
            apvts.replaceState (tree);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VaporKeysProcessor(); }
