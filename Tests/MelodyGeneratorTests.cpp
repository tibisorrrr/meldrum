#include <set>

#include "Forge.h"
#include "TestUtil.h"

using namespace mdf;

static bool validMelody (const Pattern& pat, const MelodyParams& p, bool inScaleRequired, std::string& why)
{
    const int total = pat.totalTicks();
    if (pat.melody.empty()) { why = "empty"; return false; }
    for (size_t i = 0; i < pat.melody.size(); ++i)
    {
        const auto& n = pat.melody[i];
        if (n.pitch < p.minPitch || n.pitch > p.maxPitch) { why = "pitch range " + std::to_string (n.pitch); return false; }
        if (inScaleRequired && ! inScale (n.pitch, p.key, p.scale)) { why = "not in scale " + std::to_string (n.pitch); return false; }
        if (n.vel < 1 || n.vel > 127) { why = "velocity"; return false; }
        if (n.length < 1) { why = "length"; return false; }
        if (n.tick < 0 || n.tick >= total) { why = "tick"; return false; }
        if (n.tick + n.length > total) { why = "extends past pattern"; return false; }
        if (i + 1 < pat.melody.size() && n.tick + n.length > pat.melody[i + 1].tick) { why = "overlap"; return false; }
    }
    return true;
}

int main()
{
    // 1. every key x every scale x every length x every time signature
    {
        int combos = 0;
        for (int key = 0; key < 12; ++key)
            for (int scale = 0; scale < (int) scaleDefs().size(); ++scale)
                for (int bars : { 1, 2, 4, 8, 16 })
                    for (int sig = 0; sig < 3; ++sig)
                    {
                        MelodyParams p;
                        p.key = key; p.scale = scale; p.bars = bars; p.sig = sig; p.seed = (uint32_t) (key * 131 + scale * 17 + bars + sig);
                        p.style = (key + scale + sig) % 12;
                        Pattern pat;
                        generateMelody (p, pat);
                        std::string why;
                        const bool ok = validMelody (pat, p, true, why);
                        CHECK_MSG (ok, "key " + std::to_string (key) + " scale " + std::to_string (scale) + " bars " + std::to_string (bars) + " sig " + std::to_string (sig) + ": " + why);
                        CHECK (pat.bars == bars);
                        CHECK ((int) pat.sig == sig);
                        ++combos;
                    }
        std::printf ("  checked %d key/scale/length/signature combinations\n", combos);
    }
    // 2. every style
    for (int st = 0; st < 12; ++st)
        for (int seed = 1; seed <= 6; ++seed)
        {
            MelodyParams p;
            p.style = st; p.seed = (uint32_t) seed; p.bars = 4;
            Pattern pat;
            generateMelody (p, pat);
            std::string why;
            CHECK_MSG (validMelody (pat, p, true, why), "style " + std::to_string (st) + ": " + why);
        }
    // 3. pitch range extremes and invalid ranges
    for (int octave : { -1, 0, 4, 8, 20 })
        for (auto range : { std::pair<int, int> { 0, 12 }, { 115, 127 }, { 84, 48 }, { 60, 60 }, { -10, 300 }, { 0, 127 } })
        {
            MelodyParams p;
            p.baseOctave = octave; p.minPitch = range.first; p.maxPitch = range.second; p.seed = 5;
            Pattern pat;
            generateMelody (p, pat);
            MelodyParams s = p;
            sanitizeMelodyParams (s);
            CHECK (s.minPitch <= s.maxPitch);
            CHECK (s.minPitch >= 0 && s.maxPitch <= 127);
            std::string why;
            CHECK_MSG (validMelody (pat, s, true, why), "octave " + std::to_string (octave) + " range " + std::to_string (range.first) + ".." + std::to_string (range.second) + ": " + why);
        }
    // 4. zero density, max density, high swing, extreme rest
    for (float d : { 0.f, 1.f })
        for (float sw : { 0.f, 1.f })
            for (float rest : { 0.f, 1.f })
            {
                MelodyParams p;
                p.density = d; p.swing = sw; p.rest = rest; p.seed = 9; p.bars = 8;
                Pattern pat;
                generateMelody (p, pat);
                std::string why;
                CHECK_MSG (validMelody (pat, p, true, why), "density " + std::to_string (d) + ": " + why);
                CHECK (pat.melodySwing == sw);
            }
    {
        double lo = 0, hi = 0;
        for (int s = 1; s <= 20; ++s)
        {
            MelodyParams p; p.seed = (uint32_t) s; p.bars = 4; p.style = 0;
            Pattern a, b;
            p.density = 0.f; generateMelody (p, a); lo += (double) a.melody.size();
            p.density = 1.f; generateMelody (p, b); hi += (double) b.melody.size();
        }
        CHECK (hi > lo * 2.0);
    }
    // 5. determinism
    {
        MelodyParams p; p.seed = 12345;
        Pattern a, b;
        generateMelody (p, a);
        generateMelody (p, b);
        CHECK (a.melody == b.melody);
        int differing = 0;
        for (uint32_t s = 1; s <= 8; ++s)
        {
            MelodyParams q = p; q.seed = 12345 + s;
            Pattern c;
            generateMelody (q, c);
            differing += (c.melody == a.melody) ? 0 : 1;
        }
        CHECK (differing >= 7);
    }
    // 6. chromatic notes: none by default, some when enabled
    {
        int outside0 = 0, outside1 = 0;
        for (uint32_t s = 1; s <= 30; ++s)
        {
            MelodyParams p; p.seed = s; p.bars = 8; p.density = 0.8f;
            Pattern a;
            generateMelody (p, a);
            for (auto& n : a.melody) outside0 += inScale (n.pitch, p.key, p.scale) ? 0 : 1;
            p.chromatic = 1.f;
            generateMelody (p, a);
            for (auto& n : a.melody) outside1 += inScale (n.pitch, p.key, p.scale) ? 0 : 1;
        }
        CHECK (outside0 == 0);
        CHECK (outside1 > 0);
    }
    // 7. chord aware generation favours chord tones on strong beats
    {
        int strong = 0, chordTones = 0, strongPlain = 0, triadPlain = 0;
        for (uint32_t s = 1; s <= 40; ++s)
        {
            MelodyParams p; p.seed = s; p.bars = 4; p.key = 0; p.scale = 0; p.progression = 0; p.chordAware = true; p.chordPref = 1.f; p.style = 0;
            Pattern pat;
            generateMelody (p, pat);
            const auto prog = progressionFor (p);
            for (auto& n : pat.melody)
            {
                if ((n.tick % 3840) % 960 != 0) continue;
                const int bar = n.tick / 3840;
                const auto pcs = chordPitchClasses (p, prog, bar);
                ++strong;
                chordTones += std::find (pcs.begin(), pcs.end(), n.pitch % 12) != pcs.end() ? 1 : 0;
            }
            p.chordAware = false;
            (void) strongPlain; (void) triadPlain;
        }
        CHECK (strong > 50);
        CHECK ((double) chordTones / std::max (1, strong) > 0.6);
    }
    // 8. progressions
    {
        std::vector<Chord> c;
        CHECK (parseProgression ("i VI III VII", 1, c));
        CHECK (c.size() == 4);
        CHECK (c[0].root == 0 && c[0].quality == ChordQuality::Minor);
        CHECK (c[1].root == 8 && c[1].quality == ChordQuality::Major);
        CHECK (c[2].root == 3 && c[2].quality == ChordQuality::Major);
        CHECK (c[3].root == 10 && c[3].quality == ChordQuality::Major);
        CHECK (parseProgression ("I-V-vi-IV", 0, c));
        CHECK (c[1].root == 7 && c[2].root == 9 && c[2].quality == ChordQuality::Minor);
        CHECK (parseProgression ("I bVII IV", 0, c));
        CHECK (c[1].root == 10);
        CHECK (! parseProgression ("banana", 0, c));
        CHECK (! parseProgression ("", 0, c));
        for (int i = 0; i < 6; ++i)
            CHECK (presetProgression (i).size() == 4);
        MelodyParams p; p.progression = 6; p.customProgression = "i iv v i"; p.scale = 1; p.chordAware = true;
        Pattern pat; generateMelody (p, pat);
        CHECK (! pat.melody.empty());
        p.customProgression = "garbage";
        generateMelody (p, pat); // falls back to a preset, must not crash
        CHECK (! pat.melody.empty());
    }
    // 9. variation keeps the identity of the melody
    {
        MelodyParams p; p.seed = 77; p.bars = 4;
        Pattern a;
        generateMelody (p, a);
        Pattern b = a;
        varyMelody (b, p, 0.35f, 4242);
        std::string why;
        CHECK_MSG (validMelody (b, p, true, why), why);
        size_t same = 0;
        for (auto& n : b.melody)
            same += std::find (a.melody.begin(), a.melody.end(), n) != a.melody.end() ? 1 : 0;
        CHECK ((double) same / (double) b.melody.size() > 0.35);
        CHECK (b.melody != a.melody);
        Pattern c = a;
        varyMelody (c, p, 0.f, 4242);
        CHECK (c.melody == a.melody);
    }
    // 10. genres and styles are real: every genre gives valid output and different results
    {
        std::set<size_t> distinct;
        for (int g = 0; g < (int) genrePresets().size(); ++g)
        {
            Project pr = Project();
            pr.pattern.lanes = makeDefaultLanes (0);
            applyGenre (pr, g, false);
            const auto& gp = genrePresets()[(size_t) g];
            CHECK (gp.mLen > 0.f && gp.mLen <= 1.f && gp.mSwing >= 0.f && gp.mSwing <= 1.f && gp.dSwing >= 0.f && gp.dSwing <= 1.f);
            CHECK (gp.dTriplet >= 0.f && gp.dTriplet <= 1.f && gp.dDensity <= 1.f && gp.mDensity <= 1.f);
            CHECK (gp.bpm >= 60 && gp.bpm <= 200);
            pr.mel.seed = 3;
            Pattern pat;
            generateMelody (pr.mel, pat);
            std::string why;
            CHECK_MSG (validMelody (pat, pr.mel, true, why), std::string (gp.name) + ": " + why);
            distinct.insert (pat.melody.size() * 1000 + (size_t) pat.melody.front().pitch);
        }
        CHECK (distinct.size() >= 10);
        // style behaviour: Simple moves less than Aggressive; Dreamy has longer notes than Fast
        double leapSimple = 0, leapAggr = 0, lenDreamy = 0, lenFast = 0; int ns = 0, na = 0, nd = 0, nf = 0;
        for (uint32_t s = 1; s <= 40; ++s)
        {
            MelodyParams p; p.seed = s; p.bars = 8;
            Pattern pat;
            p.style = 2; generateMelody (p, pat);
            for (size_t i = 1; i < pat.melody.size(); ++i) { leapSimple += std::abs (pat.melody[i].pitch - pat.melody[i - 1].pitch); ++ns; }
            p.style = 6; generateMelody (p, pat);
            for (size_t i = 1; i < pat.melody.size(); ++i) { leapAggr += std::abs (pat.melody[i].pitch - pat.melody[i - 1].pitch); ++na; }
            p.style = 5; generateMelody (p, pat);
            for (auto& n : pat.melody) { lenDreamy += n.length; ++nd; }
            p.style = 9; generateMelody (p, pat);
            for (auto& n : pat.melody) { lenFast += n.length; ++nf; }
        }
        CHECK (leapSimple / ns < leapAggr / na);
        CHECK (lenDreamy / nd > lenFast / nf);
    }
    // 11. sanitize removes problems in edited data
    {
        Pattern pat; pat.bars = 1;
        pat.melody = { { 0, 480, 60, 100 }, { 0, 240, 60, 100 }, { 240, 480, 60, 90 }, { 100000, 10, 200, 0 }, { 3000, 5000, 62, 300 } };
        sanitizeMelody (pat);
        for (size_t i = 0; i < pat.melody.size(); ++i)
        {
            const auto& n = pat.melody[i];
            CHECK (n.pitch >= 0 && n.pitch <= 127 && n.vel >= 1 && n.vel <= 127 && n.length >= 1 && n.tick + n.length <= pat.totalTicks());
            for (size_t j = i + 1; j < pat.melody.size(); ++j)
                CHECK (! (pat.melody[j].pitch == n.pitch && pat.melody[j].tick < n.tick + n.length));
        }
    }
    // 12. note names
    {
        CHECK (noteName (60, false, 0) == "C5"); // FL Studio convention
        CHECK (noteName (60, false, 1) == "C4");
        CHECK (noteName (61, false, 1) == "C#4");
        CHECK (noteName (61, true, 1) == "Db4");
        CHECK (noteLabel (36, false, 0) == "36 (C3)");
        CHECK (pitchClassName (10, true) == "Bb" && pitchClassName (10, false) == "A#");
    }
    return finishTests ("MelodyGeneratorTests");
}
