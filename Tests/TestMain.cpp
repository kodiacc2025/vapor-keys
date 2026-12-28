#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

static double dftMag (const std::vector<float>& x, int start, int n, double sr, double f)
{
    double re = 0, im = 0;
    for (int i = 0; i < n; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2 * M_PI * i / (n - 1));
        re += x[(size_t) (start + i)] * w * std::cos (2 * M_PI * f * i / sr);
        im -= x[(size_t) (start + i)] * w * std::sin (2 * M_PI * f * i / sr);
    }
    return std::sqrt (re * re + im * im);
}

struct Runner
{
    VaporKeysProcessor& p; double sr; int block;
    juce::AudioBuffer<float> buf { 2, 512 };
    std::vector<float> L, R;
    juce::MidiBuffer lastOut;
    void run (double seconds, juce::MidiBuffer in = {})
    {
        const int total = (int) (seconds * sr);
        for (int pos = 0; pos < total; pos += block)
        {
            juce::MidiBuffer m;
            for (const auto meta : in)
                if (meta.samplePosition >= pos && meta.samplePosition < pos + block)
                    m.addEvent (meta.getMessage(), meta.samplePosition - pos);
            p.processBlock (buf, m);
            for (const auto meta : m) lastOut.addEvent (meta.getMessage(), (int) L.size() + meta.samplePosition);
            for (int i = 0; i < block; ++i) { L.push_back (buf.getSample (0, i)); R.push_back (buf.getSample (1, i)); }
        }
    }
};

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 48000; const int block = 512;
    int failures = 0;

    // ---------- tuning, loudness, decay per note
    {
        VaporKeysProcessor p; p.setPlayConfigDetails (0, 2, sr, block);
        p.apvts.getParameter ("room")->setValueNotifyingHost (0.0f);
        p.apvts.getParameter ("trigger")->setValueNotifyingHost (0.0f);
        if (getenv ("UNISON0")) p.apvts.getParameter ("unison")->setValueNotifyingHost (0.0f);
        p.prepareToPlay (sr, block);
        std::printf ("note  expected   measured  err(ct)  rms(0-.3s)  level@2s(dB rel)\n");
        for (int note : { 24, 33, 45, 57, 60, 69, 81, 93, 105 })
        {
            Runner r { p, sr, block };
            juce::MidiBuffer in; in.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), 0);
            r.run (2.5, in);
            // expected incl. stretch tuning
            const double d = note - 69; const double stretch = (d > 0 ? 1 : -1) * 0.0055 * d * d;
            const double fe = 440.0 * std::pow (2.0, (d + stretch * 0.01) / 12.0);
            const int n = 32768, start = (int) (0.3 * sr);
            double best = 0, bf = fe;
            for (double f = fe * 0.97; f <= fe * 1.03; f += fe * 0.0002) { double m = dftMag (r.L, start, n, sr, f); if (m > best) { best = m; bf = f; } }
            const double err = 1200 * std::log2 (bf / fe);
            double e1 = 0, e2 = 0;
            for (int i = 0; i < (int) (0.3 * sr); ++i) e1 += r.L[(size_t) i] * r.L[(size_t) i];
            for (int i = (int) (2.0 * sr); i < (int) (2.3 * sr); ++i) e2 += r.L[(size_t) i] * r.L[(size_t) i];
            const double rms = std::sqrt (e1 / (0.3 * sr));
            const double rel = 10 * std::log10 ((e2 + 1e-20) / (e1 + 1e-20));
            std::printf ("%4d %9.2f %9.2f %8.2f %10.4f %12.1f\n", note, fe, bf, err, rms, rel);
            if (std::abs (err) > 5.0 && note < 100) ++failures;
            juce::MidiBuffer off; off.addEvent (juce::MidiMessage::allNotesOff (1), 0);
            r.run (0.6, off);
        }
    }

    // ---------- chord trigger + MIDI out + release
    {
        VaporKeysProcessor p; p.setPlayConfigDetails (0, 2, sr, block);
        p.apvts.getParameter ("strum")->setValueNotifyingHost (0.0f);
        p.prepareToPlay (sr, block);
        Runner r { p, sr, block };
        juce::MidiBuffer in;
        in.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 100);   // slot 1 = Am
        in.addEvent (juce::MidiMessage::noteOff (1, 36), (int) (sr * 1.0));
        r.run (1.5, in);
        juce::StringArray ons, offs;
        for (const auto meta : r.lastOut)
        {
            auto m = meta.getMessage();
            if (m.isNoteOn()) ons.add (juce::MidiMessage::getMidiNoteName (m.getNoteNumber(), true, true, 4));
            if (m.isNoteOff()) offs.add (juce::MidiMessage::getMidiNoteName (m.getNoteNumber(), true, true, 4));
        }
        std::printf ("slot1 (%s) MIDI out on: %s | off: %s\n", Chords::name (p.getSlot (0)).c_str(),
                     ons.joinIntoString (" ").toRawUTF8(), offs.joinIntoString (" ").toRawUTF8());
        if (ons.size() != 4 || offs.size() != 4) ++failures;
        float tail = 0; for (int i = (int) (sr * 1.4); i < (int) (sr * 1.5); ++i) tail = std::max (tail, std::abs (r.L[(size_t) i]));
        float body = 0; for (int i = (int) (sr * 0.1); i < (int) (sr * 0.5); ++i) body = std::max (body, std::abs (r.L[(size_t) i]));
        std::printf ("chord peak %.3f, after release+0.4s %.4f\n", body, tail);
    }

    // ---------- voicing checks
    {
        Chords::Notes prev;
        for (auto [root, minor, ext, bass] : std::vector<std::tuple<int,bool,int,int>> {
                 { 9, true, 0, -1 }, { 5, false, 3, -1 }, { 0, false, 5, -1 }, { 7, false, 8, 11 }, { 1, true, 0, 3 }, { 2, true, 2, -1 } })
        {
            Chords::Spec s; s.root = root; s.minor = minor; s.ext = ext; s.bass = bass;
            Chords::Notes up; auto v = Chords::voice (s, prev, &up); prev = up;
            juce::String str;
            for (int i = 0; i < v.count; ++i) str << juce::MidiMessage::getMidiNoteName (v.n[(size_t) i], true, true, 4) << " ";
            std::printf ("%-10s -> %s\n", Chords::name (s).c_str(), str.toRawUTF8());
        }
    }

    // ---------- demo render + CPU
    {
        VaporKeysProcessor p; p.setPlayConfigDetails (0, 2, sr, block);
        p.prepareToPlay (sr, block);
        // progression via chord triggers: slot 1..4 (Am F C G), two bars each at 80 bpm, melody on top
        const double beat = 60.0 / 80.0;
        juce::MidiBuffer in;
        auto at = [&] (double beats) { return (int) (beats * beat * sr); };
        const int trig[4] = { 36, 38, 40, 41 };
        for (int bar = 0; bar < 8; ++bar)
        {
            const int k = trig[bar % 4];
            in.addEvent (juce::MidiMessage::noteOn (1, k, (juce::uint8) (bar % 2 ? 80 : 96)), at (bar * 4.0));
            in.addEvent (juce::MidiMessage::noteOff (1, k), at (bar * 4.0 + 3.8));
        }
        const int mel[] = { 76, 74, 72, 74, 76, 79, 77, 76, 72, 74, 76, 74, 72, 71, 72, 74 };
        for (int i = 0; i < 16; ++i)
        {
            const double st = 16.0 + i * 1.0;
            in.addEvent (juce::MidiMessage::noteOn (1, mel[i] + 12, (juce::uint8) (70 + (i % 3) * 12)), at (st));
            in.addEvent (juce::MidiMessage::noteOff (1, mel[i] + 12), at (st + 0.9));
        }
        in.addEvent (juce::MidiMessage::controllerEvent (1, 64, 127), at (31.9));
        in.addEvent (juce::MidiMessage::noteOn (1, 33, (juce::uint8) 90), at (32));
        in.addEvent (juce::MidiMessage::noteOn (1, 57, (juce::uint8) 75), at (32.05));
        in.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 72), at (32.1));
        in.addEvent (juce::MidiMessage::noteOn (1, 72, (juce::uint8) 70), at (32.15));
        in.addEvent (juce::MidiMessage::noteOn (1, 81, (juce::uint8) 68), at (32.2));
        Runner r { p, sr, block };
        auto t0 = juce::Time::getMillisecondCounterHiRes();
        r.run (at (40) / sr, in);
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        std::printf ("CPU: %.1f s audio in %.0f ms -> %.2f %% of one core\n", r.L.size() / sr, ms, ms / (r.L.size() / sr) / 10.0);
        float peak = 0; bool finite = true;
        for (size_t i = 0; i < r.L.size(); ++i) { peak = std::max ({ peak, std::abs (r.L[i]), std::abs (r.R[i]) }); if (! std::isfinite (r.L[i])) finite = false; }
        std::printf ("demo peak %.3f finite=%s\n", peak, finite ? "yes" : "NO");
        if (! finite) ++failures;

        juce::AudioBuffer<float> out (2, (int) r.L.size());
        const float norm = 0.89f / std::max (peak, 1e-6f);
        for (int i = 0; i < out.getNumSamples(); ++i) { out.setSample (0, i, r.L[(size_t) i] * norm); out.setSample (1, i, r.R[(size_t) i] * norm); }
        juce::File f ("/home/user/vapor-keys-out/VaporKeys-Demo.wav"); f.getParentDirectory().createDirectory(); f.deleteFile();
        juce::WavAudioFormat wav;
        if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 24, {}, 0)))
            w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
    }

    // ---------- auto-play player: timing, patterns, stop
    {
        VaporKeysProcessor p; p.setPlayConfigDetails (0, 2, sr, block);
        auto set = [&] (const char* id, float v) { auto* pr = p.apvts.getParameter (id); pr->setValueNotifyingHost (pr->convertTo0to1 (v)); };
        set ("tempo", 120.0f); set ("strum", 0.0f); set ("chordlen", 1.0f); set ("loop", 0.0f);
        p.prepareToPlay (sr, block);
        for (int pattern = 0; pattern < 6; ++pattern)
        {
            set ("pattern", (float) pattern); set ("play", 1.0f);
            Runner r { p, sr, block };
            r.run (8.2);
            set ("play", 0.0f);
            r.run (0.1);
            int ons = 0, offs = 0; std::vector<int> firstOnsPerBar (5, -1);
            std::array<int, 128> held {}; int stuck = 0;
            for (const auto meta : r.lastOut)
            {
                auto m = meta.getMessage();
                if (m.isNoteOn()) { ++ons; ++held[(size_t) m.getNoteNumber()]; const int bar = meta.samplePosition / (int) (sr * 2.0); if (bar < 5 && firstOnsPerBar[(size_t) bar] < 0) firstOnsPerBar[(size_t) bar] = meta.samplePosition - bar * (int) (sr * 2.0); }
                if (m.isNoteOff()) { ++offs; held[(size_t) m.getNoteNumber()] = 0; }
            }
            for (int k : held) stuck += k > 0;
            bool finite = true; float peak = 0;
            for (auto x : r.L) { if (! std::isfinite (x)) finite = false; peak = std::max (peak, std::abs (x)); }
            std::printf ("pattern %d: %3d note-ons, %3d offs, bar starts at samples %d/%d/%d/%d, stuck=%d, peak=%.2f finite=%s, playingSlot after stop=%d\n",
                         pattern, ons, offs, firstOnsPerBar[0], firstOnsPerBar[1], firstOnsPerBar[2], firstOnsPerBar[3], stuck, peak, finite ? "yes" : "NO", p.playingSlot.load());
            if (stuck > 0 || ! finite || ons < 4 || p.playingSlot.load() != -1) ++failures;
            for (int b = 1; b < 4; ++b) if (firstOnsPerBar[(size_t) b] > 2) ++failures;   // chord change exactly on the bar
            r.run (1.0);
        }
        // demo of the player: Ballad, 4 slots, 80 BPM
        set ("tempo", 80.0f); set ("strum", 8.0f); set ("pattern", 5.0f); set ("play", 1.0f);
        Runner r { p, sr, block };
        r.run (4 * 4 * 60.0 / 80.0 * 2 + 0.2);
        set ("play", 0.0f);
        r.run (3.0);
        float peak = 0; for (size_t i = 0; i < r.L.size(); ++i) peak = std::max ({ peak, std::abs (r.L[i]), std::abs (r.R[i]) });
        juce::AudioBuffer<float> out (2, (int) r.L.size());
        const float norm = 0.89f / std::max (peak, 1e-6f);
        for (int i = 0; i < out.getNumSamples(); ++i) { out.setSample (0, i, r.L[(size_t) i] * norm); out.setSample (1, i, r.R[(size_t) i] * norm); }
        juce::File f ("/home/user/vapor-keys-out/VaporKeys-AutoPlay-Demo.wav"); f.getParentDirectory().createDirectory(); f.deleteFile();
        juce::WavAudioFormat wav;
        if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 24, {}, 0)))
            w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
        std::printf ("autoplay demo written, peak %.2f\n", peak);
    }

    // ---------- UI screenshot
    {
        VaporKeysProcessor p; p.setPlayConfigDetails (0, 2, sr, block);
        p.prepareToPlay (sr, block);
        Chords::Spec s; s.root = 1; s.minor = true; s.bass = 3;  // C#m/D#
        p.setSlot (2, s); p.selectedSlot = 2;
        { Chords::Spec a = p.getSlot (0); a.ext = Chords::Add9; p.setSlot (0, a); }
        p.apvts.getParameter ("key")->setValueNotifyingHost (p.apvts.getParameter ("key")->convertTo0to1 (4.0f)); // E
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        p.apvts.getParameter ("play")->setValueNotifyingHost (1.0f);
        juce::AudioBuffer<float> b (2, block); juce::MidiBuffer m;
        for (int k = 0; k < 140; ++k) { p.processBlock (b, m); m.clear(); juce::MessageManager::getInstance()->runDispatchLoopUntil (20); }
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::File f ("/home/user/vapor-keys-out/screenshot.png"); f.getParentDirectory().createDirectory(); f.deleteFile();
        juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
        juce::Image im (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true);
        auto t0 = juce::Time::getMillisecondCounterHiRes();
        for (int k = 0; k < 30; ++k) { juce::Graphics g (im); ed->paintEntireComponent (g, true); }
        std::printf ("UI full frame: %.2f ms\n", (juce::Time::getMillisecondCounterHiRes() - t0) / 30.0);
    }
    std::printf ("failures: %d\n", failures);
    return failures;
}
