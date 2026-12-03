#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <vector>

// Physically-modelled piano: per key 1-3 digital-waveguide strings with
// fractional-delay tuning, frequency-dependent loss, stiffness dispersion,
// a velocity-dependent hammer, dampers, sustain pedal and a soundboard body.
class PianoEngine
{
public:
    static constexpr int maxVoices = 48;

    struct Params
    {
        float tone = 0.5f, hammer = 0.5f, decay = 0.5f, release = 0.25f;
        float unison = 0.4f, width = 0.7f;
    };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        int need = (int) (sr / 25.0) + 64, size = 1;
        while (size < need) size <<= 1;
        for (auto& v : voices)
        {
            for (auto& s : v.strings) { s.buf.assign ((size_t) size, 0.0f); s.mask = size - 1; }
            v.exc.assign ((size_t) (sr * 0.03) + 64, 0.0f);
            v.active = false;
        }
        bodyL = bodyR = {};
        setupBody();
        buildLoudnessTable();
        sustain = false;
    }

    void setParams (const Params& p) { params = p; }

    void noteOn (int note, float velocity)
    {
        if (note < 21 || note > 108) return;
        Voice* v = nullptr;
        for (auto& x : voices) if (x.active && x.note == note) { v = &x; break; }   // re-strike same strings
        const bool restrike = v != nullptr;
        if (! v) for (auto& x : voices) if (! x.active) { v = &x; break; }
        if (! v)
        {   // steal quietest, preferring released voices
            float best = 1e9f;
            for (auto& x : voices)
            {
                const float score = x.level * (x.keyDown ? 4.0f : 1.0f);
                if (score < best) { best = score; v = &x; }
            }
        }
        startVoice (*v, note, juce::jlimit (0.0f, 1.0f, velocity), restrike);
    }

    void noteOff (int note)
    {
        for (auto& v : voices)
            if (v.active && v.note == note && v.keyDown)
            {
                v.keyDown = false;
                if (! sustain) damp (v);
            }
    }

    void setSustain (bool down)
    {
        sustain = down;
        if (! down)
            for (auto& v : voices)
                if (v.active && ! v.keyDown) damp (v);
    }

    void allNotesOff()
    {
        for (auto& v : voices) if (v.active) { v.keyDown = false; damp (v); }
        sustain = false;
    }

    void render (float* outL, float* outR, int n)
    {
        for (auto& v : voices)
        {
            if (! v.active) continue;
            float peak = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                float e = 0.0f;
                if (v.excPos < v.excLen) e = v.exc[(size_t) v.excPos++];

                // smooth damper engagement (felt touching the string)
                for (int k = 0; k < v.numStrings; ++k)
                    v.strings[(size_t) k].g += (v.strings[(size_t) k].gTarget - v.strings[(size_t) k].g) * v.gSlew;

                float l = 0.0f, r = 0.0f;
                for (int k = 0; k < v.numStrings; ++k)
                {
                    const float s = v.strings[(size_t) k].tick (e * stringAmp[(size_t) k]);
                    l += s * v.panL[(size_t) k];
                    r += s * v.panR[(size_t) k];
                }
                l = l * v.gain + e * v.thump * v.panL[0];
                r = r * v.gain + e * v.thump * v.panR[0];
                outL[i] += l; outR[i] += r;
                peak = std::max (peak, std::abs (l) + std::abs (r));
            }
            v.level = std::max (peak, v.level * 0.97f);
            v.age += n;
            if (v.excPos >= v.excLen && v.level < 2.0e-5f) v.active = false;
        }

        // soundboard / body colouration
        for (int i = 0; i < n; ++i)
        {
            outL[i] += bodyL.process (outL[i], body) * 0.35f;
            outR[i] += bodyR.process (outR[i], body) * 0.35f;
        }
    }

    // for the UI keyboard
    bool isKeyDown (int note) const
    {
        for (auto& v : voices) if (v.active && v.note == note && v.keyDown) return true;
        return false;
    }

private:
    struct String
    {
        std::vector<float> buf;
        int mask = 0, w = 0, N = 100;
        float eta = 0.0f, apX = 0.0f, apY = 0.0f;   // Thiran fractional delay
        float lossA = 0.0f, lossY = 0.0f;           // one-pole loss filter
        float g = 0.999f, gTarget = 0.999f, gSustain = 0.999f, gDamped = 0.99f;
        int M = 0; float c = 0.0f;                  // dispersion allpasses
        std::array<float, 4> dX {}, dY {};

        inline float tick (float exc)
        {
            const float x = buf[(size_t) ((w - N) & mask)];
            const float y = eta * x + apX - eta * apY; apX = x; apY = y;
            lossY = (1.0f - lossA) * y + lossA * lossY;
            float v = lossY * g;
            for (int m = 0; m < M; ++m)
            {
                const float o = c * v + dX[(size_t) m] - c * dY[(size_t) m];
                dX[(size_t) m] = v; dY[(size_t) m] = o; v = o;
            }
            const float out = v + exc;
            buf[(size_t) w] = out;
            w = (w + 1) & mask;
            return out;
        }

        void clear()
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            apX = apY = lossY = 0.0f; dX.fill (0.0f); dY.fill (0.0f); w = 0;
        }
    };

    struct Voice
    {
        std::array<String, 3> strings;
        std::array<float, 3> panL {}, panR {};
        std::vector<float> exc;
        int excLen = 0, excPos = 0, numStrings = 3, note = -1;
        int64_t age = 0;
        float gain = 1.0f, thump = 0.0f, level = 0.0f, gSlew = 0.01f;
        bool active = false, keyDown = false;
    };

    struct BodyFilter // three resonant band-passes (soundboard modes)
    {
        struct BP { float s1 = 0, s2 = 0; };
        std::array<BP, 3> bp;
        float process (float x, const std::array<std::array<float, 3>, 3>& c)
        {
            float y = 0.0f;
            for (size_t i = 0; i < 3; ++i)
            {   // TPT SVF band-pass: c = {g, k, gain}
                auto& s = bp[i];
                const float g = c[i][0], k = c[i][1];
                const float hp = (x - (g + k) * s.s1 - s.s2) / (1.0f + g * (g + k));
                const float b = g * hp + s.s1; s.s1 = g * hp + b;
                const float lp = g * b + s.s2; s.s2 = g * b + lp;
                y += b * c[i][2];
            }
            return y;
        }
    };

    static float noteFreq (int note)
    {
        const float d = (float) (note - 69);
        const float stretch = (d > 0 ? 1.0f : -1.0f) * 0.0055f * d * d;   // piano stretch tuning (cents)
        return 440.0f * std::exp2 ((d + stretch * 0.01f) / 12.0f);
    }

    static float hash01 (int n, int k)
    {
        uint32_t h = (uint32_t) (n * 73856093) ^ (uint32_t) (k * 19349663);
        h ^= h >> 13; h *= 0x5bd1e995; h ^= h >> 15;
        return (float) (h & 0xffff) / 65535.0f;
    }

    float noise()
    {
        rng = rng * 1664525u + 1013904223u;
        return (float) (int32_t) rng * (1.0f / 2147483648.0f);
    }

    void tuneString (String& s, int note, float f0)
    {
        const double w0 = juce::MathConstants<double>::twoPi * f0 / sr;
        const float pitch01 = (float) (note - 21) / 87.0f;

        // frequency-dependent loss: higher partials decay faster
        const double fcLoss = std::min (sr * 0.45, (1800.0 + 9000.0 * params.tone) * (1.0 + 2.5 * pitch01));
        s.lossA = (float) std::exp (-juce::MathConstants<double>::twoPi * fcLoss / sr);

        // stiffness: cascaded first-order allpasses (stronger in the bass)
        s.M = note < 40 ? 4 : (note < 64 ? 3 : (note < 84 ? 2 : 1));
        s.c = -(0.06f + 0.34f * (1.0f - pitch01));

        // decay: T60 of the fundamental, long in the bass, short in the treble
        const double t60 = (0.35 + 2.2 * params.decay * params.decay) * 30.0 * std::pow (0.06, pitch01) + 0.3;
        const double gWanted = std::pow (10.0, -3.0 / (t60 * f0));

        const std::complex<double> z1 = std::polar (1.0, -w0);
        auto lossAt = [&] (double a) { return std::abs ((1.0 - a) / (1.0 - a * z1)); };
        // the loss filter must not eat the fundamental itself (matters in the treble)
        for (int it = 0; it < 12 && gWanted / lossAt (s.lossA) > 0.99995; ++it) s.lossA *= 0.5f;

        const auto hLoss = (1.0 - s.lossA) / (1.0 - (double) s.lossA * z1);
        const auto hAp   = ((double) s.c + z1) / (1.0 + (double) s.c * z1);
        const double tauLoss = -std::arg (hLoss) / w0;
        const double tauAp   = -std::arg (hAp) / w0;

        const double total = sr / f0 - tauLoss - s.M * tauAp;
        const int Ni = std::max (2, (int) std::floor (total - 0.5));
        const double d = total - Ni;
        s.N = std::min (Ni, s.mask - 4);
        s.eta = (float) ((1.0 - d) / (1.0 + d));

        const double mag = std::abs (hLoss);
        s.gSustain = (float) std::min (0.99995, gWanted / mag);
        const double rel = std::max (0.03, (double) params.release);
        s.gDamped  = (float) std::min ((double) s.gSustain, std::pow (10.0, -3.0 / (rel * f0)) / mag);
    }

    void startVoice (Voice& v, int note, float vel, bool restrike)
    {
        const float f0 = noteFreq (note);
        const float pitch01 = (float) (note - 21) / 87.0f;

        if (! restrike || v.note != note)
            for (auto& s : v.strings) s.clear();

        v.note = note;
        v.numStrings = note < 33 ? 1 : (note < 46 ? 2 : 3);
        const float spread = 0.15f + 2.2f * params.unison;   // cents
        for (int k = 0; k < v.numStrings; ++k)
        {
            float cents = 0.0f;
            if (k == 1) cents =  spread * (0.6f + 0.8f * hash01 (note, 1));
            if (k == 2) cents = -spread * (0.5f + 0.8f * hash01 (note, 2));
            auto& s = v.strings[(size_t) k];
            tuneString (s, note, f0 * std::exp2 (cents / 1200.0f));
            s.g = s.gTarget = s.gSustain;

            // stereo: low notes left, high notes right (player perspective), strings slightly spread
            const float pan = juce::jlimit (-1.0f, 1.0f, ((float) (note - 64) / 58.0f + (float) (k - 1) * 0.12f) * params.width);
            const float ang = (pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
            v.panL[(size_t) k] = std::cos (ang);
            v.panR[(size_t) k] = std::sin (ang);
        }

        // ---- hammer excitation -------------------------------------------------
        const float hard = juce::jlimit (0.0f, 1.0f, 0.25f + 0.75f * params.hammer);
        float contactMs = juce::jmap (std::pow (vel, 0.7f) * hard, 4.0f, 0.6f) * std::exp2 (-(float) (note - 60) / 30.0f);
        contactMs = juce::jlimit (0.25f, 6.0f, contactMs);
        const int L = std::max (2, (int) (contactMs * 0.001f * (float) sr));
        const int P = std::max (1, (int) std::round (sr / f0 / 7.7));   // strike point ~1/7.7 of the string
        const float fc = std::min ((float) sr * 0.45f,
                                   f0 * 1.5f + (600.0f + 7000.0f * hard * (0.4f + 0.6f * params.tone)) * std::pow (vel, 1.3f) * (1.0f + pitch01));
        const float a = std::exp (-juce::MathConstants<float>::twoPi * fc / (float) sr);

        const int len = std::min ((int) v.exc.size() - 1, L + P + (int) (sr * 0.004));
        float lp1 = 0.0f, lp2 = 0.0f;
        for (int i = 0; i < len; ++i)
        {
            float x = 0.0f;
            if (i < L)
            {
                const float ph = (float) i / (float) L;
                x = std::pow (std::sin (juce::MathConstants<float>::pi * ph), 1.5f) + 0.12f * noise() * (0.3f + vel);
            }
            lp1 = (1.0f - a) * x + a * lp1;
            lp2 = (1.0f - a) * lp1 + a * lp2;
            v.exc[(size_t) i] = lp2;
        }
        for (int i = len - 1; i >= P; --i) v.exc[(size_t) i] -= v.exc[(size_t) (i - P)];  // strike-position comb
        v.excLen = len; v.excPos = 0;

        const float amp = std::pow (vel, 1.7f) * loudness[(size_t) juce::jlimit (0, 87, note - 21)];
        for (int i = 0; i < len; ++i) v.exc[(size_t) i] *= amp;
        v.gain  = v.numStrings == 1 ? 1.0f : (v.numStrings == 2 ? 1.0f / 1.72f : 1.0f / 2.22f);
        v.thump = 0.05f * (1.0f - 0.7f * pitch01);
        v.gSlew = 1.0f - std::exp (-1.0f / (0.012f * (float) sr));
        v.keyDown = true;
        v.active  = true;
        v.level   = std::max (v.level, 1.0f);
        v.age     = 0;
    }

    void damp (Voice& v)
    {
        if (v.note >= 89) return;   // top octaves have no dampers
        for (int k = 0; k < v.numStrings; ++k) v.strings[(size_t) k].gTarget = v.strings[(size_t) k].gDamped;
    }

    void setupBody()
    {
        const float freqs[3] = { 110.0f, 240.0f, 520.0f }, qs[3] = { 1.2f, 1.6f, 2.0f }, gains[3] = { 0.9f, 0.6f, 0.35f };
        for (size_t i = 0; i < 3; ++i)
        {
            body[i][0] = std::tan (juce::MathConstants<float>::pi * freqs[i] / (float) sr);
            body[i][1] = 1.0f / qs[i];
            body[i][2] = gains[i];
        }
    }

    // Equalise loudness across the keyboard by simulating each key briefly.
    void buildLoudnessTable()
    {
        loudness.fill (1.0f);
        const Params saved = params;
        params = Params {};
        Voice& v = voices[0];
        const int len = (int) (sr * 0.25);
        for (int note = 21; note <= 108; note += 3)
        {
            startVoice (v, note, 0.8f, false);
            double sum = 0.0;
            for (int i = 0; i < len; ++i)
            {
                float e = v.excPos < v.excLen ? v.exc[(size_t) v.excPos++] : 0.0f;
                float s = 0.0f;
                for (int k = 0; k < v.numStrings; ++k) s += v.strings[(size_t) k].tick (e * stringAmp[(size_t) k]);
                s *= v.gain;
                sum += (double) s * s;
            }
            const float rms = (float) std::sqrt (sum / len);
            const float g = rms > 1e-9f ? 0.065f / rms : 1.0f;
            for (int k = note; k < std::min (109, note + 3); ++k) loudness[(size_t) (k - 21)] = g;
        }
        // slight treble roll-off like a real instrument
        for (int k = 0; k < 88; ++k) loudness[(size_t) k] *= 1.0f - 0.25f * (float) k / 87.0f;
        for (auto& s : v.strings) s.clear();
        v.active = false; v.level = 0.0f;
        params = saved;
    }

    static constexpr std::array<float, 3> stringAmp { 1.0f, 0.72f, 0.5f };
    double sr = 44100.0;
    Params params;
    std::array<Voice, maxVoices> voices;
    std::array<float, 88> loudness {};
    std::array<std::array<float, 3>, 3> body {};
    BodyFilter bodyL, bodyR;
    uint32_t rng = 12345u;
    bool sustain = false;
};
