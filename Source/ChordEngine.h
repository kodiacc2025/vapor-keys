#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>

// Pure music-theory helpers. No allocation, safe on the audio thread.
namespace Chords
{
    inline const char* noteName (int pc)
    {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return names[((pc % 12) + 12) % 12];
    }

    enum Extension : int
    {
        None = 0, Six, Seven, Maj7, Nine, Add9, Eleven, Thirteen, SevenSharp9, Sus2, Sus4, Dim, Aug,
        NumExtensions
    };

    inline const char* extensionLabel (int e)
    {
        static const char* l[] = { "Triad", "6", "7", "Maj7", "9", "Add9", "11", "13", "7#9", "Sus2", "Sus4", "Dim", "Aug" };
        return l[std::clamp (e, 0, (int) NumExtensions - 1)];
    }

    enum Inversion : int { Auto = 0, Root, First, Second, Third, NumInversions };

    inline const char* inversionLabel (int i)
    {
        static const char* l[] = { "Auto", "Root", "1st", "2nd", "3rd" };
        return l[std::clamp (i, 0, (int) NumInversions - 1)];
    }

    constexpr int bassOff  = -2;
    constexpr int bassRoot = -1;

    struct Spec
    {
        int root = 0;        // pitch class 0..11
        bool minor = false;
        int ext = None;
        int inversion = Auto;
        int octave = 0;      // -1..+2
        int bass = bassRoot; // -2 off, -1 root, 0..11 slash bass

        uint32_t pack() const
        {
            return (uint32_t) (root & 15)
                 | ((uint32_t) (minor ? 1 : 0) << 4)
                 | ((uint32_t) (ext & 15) << 5)
                 | ((uint32_t) (inversion & 7) << 9)
                 | ((uint32_t) ((octave + 2) & 7) << 12)
                 | ((uint32_t) ((bass + 2) & 31) << 15)
                 | (1u << 31); // valid flag
        }

        static Spec unpack (uint32_t v)
        {
            Spec s;
            s.root      = (int) (v & 15) % 12;
            s.minor     = ((v >> 4) & 1) != 0;
            s.ext       = std::clamp ((int) ((v >> 5) & 15), 0, (int) NumExtensions - 1);
            s.inversion = std::clamp ((int) ((v >> 9) & 7), 0, (int) NumInversions - 1);
            s.octave    = std::clamp ((int) ((v >> 12) & 7) - 2, -1, 2);
            s.bass      = std::clamp ((int) ((v >> 15) & 31) - 2, -2, 11);
            return s;
        }

        bool operator== (const Spec& o) const { return pack() == o.pack(); }
    };

    // Is an extension meaningful for the given quality? (7#9 is a dominant colour)
    inline bool extensionAvailable (int ext, bool minor) { return ! (minor && ext == SevenSharp9); }

    inline std::string name (const Spec& s)
    {
        std::string n = noteName (s.root);
        const bool m = s.minor;
        switch (s.ext)
        {
            case None:        n += m ? "m" : ""; break;
            case Six:         n += m ? "m6" : "6"; break;
            case Seven:       n += m ? "m7" : "7"; break;
            case Maj7:        n += m ? "mMaj7" : "maj7"; break;
            case Nine:        n += m ? "m9" : "9"; break;
            case Add9:        n += m ? "madd9" : "add9"; break;
            case Eleven:      n += m ? "m11" : "11"; break;
            case Thirteen:    n += m ? "m13" : "13"; break;
            case SevenSharp9: n += "7#9"; break;
            case Sus2:        n += "sus2"; break;
            case Sus4:        n += "sus4"; break;
            case Dim:         n += "dim"; break;
            case Aug:         n += "aug"; break;
            default: break;
        }
        if (s.bass >= 0 && s.bass != s.root) { n += "/"; n += noteName (s.bass); }
        return n;
    }

    struct Notes
    {
        std::array<int, 8> n {};
        int count = 0;
        void add (int x) { if (count < (int) n.size() && x >= 0 && x < 128) n[(size_t) count++] = x; }
        void sort() { std::sort (n.begin(), n.begin() + count); }
    };

    // intervals above the root for the upper-structure (bass handled separately)
    inline Notes intervals (const Spec& s)
    {
        Notes r;
        const int t = s.minor ? 3 : 4;
        auto set = [&] (std::initializer_list<int> l) { for (int x : l) r.add (x); };
        switch (s.ext)
        {
            case None:        set ({ 0, t, 7 }); break;
            case Six:         set ({ 0, t, 7, 9 }); break;
            case Seven:       set ({ 0, t, 7, 10 }); break;
            case Maj7:        set ({ 0, t, 7, 11 }); break;
            case Nine:        set ({ 0, t, 7, 10, 14 }); break;
            case Add9:        set ({ 0, t, 7, 14 }); break;
            case Eleven:      if (s.minor) set ({ 0, 3, 7, 10, 14, 17 }); else set ({ 0, 7, 10, 14, 17 }); break;
            case Thirteen:    set ({ 0, t, 10, 14, 21 }); break;
            case SevenSharp9: set ({ 0, 4, 7, 10, 15 }); break;
            case Sus2:        set ({ 0, 2, 7 }); break;
            case Sus4:        set ({ 0, 5, 7 }); break;
            case Dim:         set ({ 0, 3, 6 }); break;
            case Aug:         set ({ 0, 4, 8 }); break;
            default:          set ({ 0, t, 7 }); break;
        }
        return r;
    }

    // Root-position voicing with the root placed around middle C.
    inline Notes rootPosition (const Spec& s)
    {
        int base = 60 + s.root;
        if (s.root > 5) base -= 12;  // keep chords centred around C4 (54..65)
        base += 12 * s.octave;
        Notes iv = intervals (s), out;
        for (int i = 0; i < iv.count; ++i) out.add (base + iv.n[(size_t) i]);
        out.sort();
        return out;
    }

    inline Notes invert (Notes v, int k)
    {
        for (int i = 0; i < k && v.count > 1; ++i)
        {
            v.sort();
            v.n[0] += 12;
        }
        v.sort();
        return v;
    }

    inline int distance (const Notes& a, const Notes& b)
    {
        // sum of each note's distance to the nearest note of the other chord (both ways)
        int d = 0;
        for (int i = 0; i < a.count; ++i)
        {
            int best = 128;
            for (int j = 0; j < b.count; ++j) best = std::min (best, std::abs (a.n[(size_t) i] - b.n[(size_t) j]));
            d += best;
        }
        for (int j = 0; j < b.count; ++j)
        {
            int best = 128;
            for (int i = 0; i < a.count; ++i) best = std::min (best, std::abs (a.n[(size_t) i] - b.n[(size_t) j]));
            d += best;
        }
        return d;
    }

    // Full voicing incl. inversion, auto voice-leading and bass. `previous` = upper notes of last chord.
    inline Notes voice (const Spec& s, const Notes& previous, Notes* upperOut = nullptr)
    {
        Notes rp = rootPosition (s);
        Notes upper;

        if (s.inversion == Auto && previous.count > 0)
        {
            const int centre = 62 + 12 * s.octave;
            int bestScore = 1 << 30;
            for (int shift = -12; shift <= 12; shift += 12)
                for (int k = 0; k < rp.count; ++k)
                {
                    Notes cand = invert (rp, k);
                    for (int i = 0; i < cand.count; ++i) cand.n[(size_t) i] += shift;
                    int sum = 0; for (int i = 0; i < cand.count; ++i) sum += cand.n[(size_t) i];
                    const int mean = sum / std::max (1, cand.count);
                    // voice-leading cost + keep the register from drifting away
                    const int score = distance (cand, previous) * 4 + std::abs (mean - centre) * 3;
                    if (score < bestScore) { bestScore = score; upper = cand; }
                }
        }
        else
        {
            const int k = s.inversion == Auto ? 0 : std::min (s.inversion - Root, rp.count - 1);
            upper = invert (rp, k);
        }

        if (upperOut) *upperOut = upper;

        Notes out;
        if (s.bass != bassOff && upper.count > 0)
        {
            const int bpc = s.bass == bassRoot ? s.root : s.bass;
            int b = upper.n[0] - 1;
            while (((b % 12) + 12) % 12 != bpc) --b;
            if (upper.n[0] - b < 5) b -= 12;   // keep the bass clearly below the chord
            while (b > 52) b -= 12;            // bass register
            while (b < 28) b += 12;
            out.add (b);
        }
        for (int i = 0; i < upper.count; ++i) out.add (upper.n[(size_t) i]);
        out.sort();
        return out;
    }

    // position on the circle of fifths (C=0, G=1, D=2 ...)
    inline int circlePosition (int pc) { return (pc * 7) % 12; }
    inline int pcAtCirclePosition (int pos) { return (((pos % 12) + 12) % 12 * 7) % 12; }
}
