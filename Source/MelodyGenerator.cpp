#include "MelodyGenerator.h"

#include <cmath>
#include <set>

#include "Rng.h"

namespace mdf
{
namespace
{
struct StyleDef
{
    float densMul, restAdd, lenMul, leapMul, moveAdd, repAdd, sync, accent, chordBonus;
    int grid;        // 1 = sixteenth grid, 2 = eighth grid
    bool arp;
    float regBias;   // -1 low .. +1 high
    bool descending; // contour tends to fall
    float stepBias;  // >1 favours small intervals and repeated notes
    float triadPull; // how strongly strong beats pull towards chord/triad tones
};

const StyleDef& styleDef (int s)
{
    static const StyleDef d[12] = {
        //  dens  rest  len   leap  move  rep   sync  acc   chord grid arp   reg   desc
        { 1.0f, 0.00f, 1.0f, 1.0f, 0.00f, 0.00f, 0.15f, 1.0f, 0.5f, 1, false, 0.0f, false, 1.0f, 1.0f }, // Balanced
        { 0.9f, -0.05f, 1.25f, 0.8f, 0.10f, 0.00f, 0.10f, 0.6f, 0.4f, 1, false, 0.1f, false, 1.2f, 1.0f }, // Flowing
        { 0.7f, 0.05f, 1.0f, 0.4f, 0.20f, 0.25f, 0.05f, 0.8f, 0.6f, 2, false, 0.0f, false, 2.0f, 0.4f }, // Simple
        { 0.7f, 0.05f, 1.3f, 1.1f, 0.00f, 0.05f, 0.10f, 1.2f, 0.7f, 2, false, 0.2f, false, 1.0f, 1.0f }, // Emotional
        { 0.8f, 0.10f, 0.9f, 0.7f, 0.10f, 0.15f, 0.10f, 1.0f, 0.5f, 1, false, -0.4f, true, 1.2f, 1.0f }, // Dark
        { 0.5f, 0.15f, 1.6f, 0.6f, 0.15f, 0.00f, 0.05f, 0.5f, 0.6f, 2, false, 0.3f, false, 1.3f, 0.7f }, // Dreamy
        { 1.15f, 0.00f, 0.6f, 1.6f, -0.15f, 0.10f, 0.30f, 1.6f, 0.4f, 1, false, 0.0f, false, 0.7f, 1.2f }, // Aggressive
        { 0.4f, 0.20f, 1.8f, 0.5f, 0.20f, 0.05f, 0.00f, 0.4f, 0.6f, 2, false, 0.2f, false, 1.4f, 0.8f }, // Atmospheric
        { 1.0f, 0.00f, 0.7f, 1.0f, -0.05f, 0.25f, 0.45f, 1.2f, 0.5f, 1, false, 0.1f, false, 1.0f, 1.0f }, // Bouncy
        { 1.4f, -0.05f, 0.6f, 0.9f, 0.05f, 0.10f, 0.20f, 1.0f, 0.4f, 1, false, 0.1f, false, 0.9f, 1.0f }, // Fast
        { 1.0f, 0.00f, 0.8f, 0.8f, 0.00f, 0.15f, 0.10f, 1.0f, 1.0f, 1, true, 0.0f, false, 1.0f, 1.0f },  // Arpeggiated
        { 0.4f, 0.20f, 1.2f, 0.5f, 0.10f, 0.25f, 0.05f, 0.7f, 0.6f, 2, false, 0.0f, false, 1.5f, 0.6f }, // Minimal
    };
    return d[std::max (0, std::min (11, s))];
}

float clamp01 (float v) { return std::max (0.f, std::min (1.f, v)); }

struct NoteSpec
{
    int step = 0;   // within bar
    int dur = 1;    // steps (grid units of the bar, filled in later)
    int pidx = 0;   // index into pitch list
    bool strong = false;
};

float stepWeight (int step, int sig, int steps)
{
    if (sig == (int) TimeSig::SixEight)
        return step == 0 ? 1.f : step == 6 ? 0.8f : step % 3 == 0 ? 0.55f : step % 2 == 0 ? 0.42f : 0.22f;
    if (sig == (int) TimeSig::ThreeFour)
        return step == 0 ? 1.f : step % 4 == 0 ? 0.7f : step % 2 == 0 ? 0.42f : 0.22f;
    (void) steps;
    return step == 0 ? 1.f : step == 8 ? 0.85f : (step == 4 || step == 12) ? 0.7f : step % 2 == 0 ? 0.45f : 0.22f;
}

bool isStrong (int step, int sig)
{
    if (sig == (int) TimeSig::SixEight)
        return step == 0 || step == 6;
    if (sig == (int) TimeSig::ThreeFour)
        return step % 4 == 0;
    return step % 4 == 0;
}

int weightedPick (Rng& rng, const std::vector<double>& w)
{
    double total = 0;
    for (double x : w)
        total += std::max (0.0, x);
    if (total <= 0)
        return (int) (rng.next() % std::max<size_t> (1, w.size()));
    double r = rng.uniform() * total;
    for (size_t i = 0; i < w.size(); ++i)
    {
        r -= std::max (0.0, w[i]);
        if (r <= 0)
            return (int) i;
    }
    return (int) w.size() - 1;
}
} // namespace

// ---------------------------------------------------------------------------------
void sanitizeMelodyParams (MelodyParams& p)
{
    static const int validBars[] = { 1, 2, 4, 8, 16 };
    int best = 4, bestD = 1000;
    for (int b : validBars)
        if (std::abs (b - p.bars) < bestD)
        {
            bestD = std::abs (b - p.bars);
            best = b;
        }
    p.bars = best;
    p.sig = std::max (0, std::min (2, p.sig));
    p.key = ((p.key % 12) + 12) % 12;
    p.scale = std::max (0, std::min ((int) scaleDefs().size() - 1, p.scale));
    p.style = std::max (0, std::min (11, p.style));
    p.baseOctave = std::max (-1, std::min (8, p.baseOctave));
    p.minPitch = std::max (0, std::min (127, p.minPitch));
    p.maxPitch = std::max (0, std::min (127, p.maxPitch));
    if (p.minPitch > p.maxPitch)
        std::swap (p.minPitch, p.maxPitch);
    if (p.maxPitch - p.minPitch < 12)
    {
        p.maxPitch = std::min (127, p.minPitch + 12);
        if (p.maxPitch - p.minPitch < 12)
            p.minPitch = std::max (0, p.maxPitch - 12);
    }
    auto c = [] (float& v, float lo, float hi) { v = std::max (lo, std::min (hi, v)); };
    c (p.density, 0.f, 1.f);
    c (p.variation, 0.f, 1.f);
    c (p.swing, 0.f, 1.f);
    c (p.noteLength, 0.05f, 1.f);
    c (p.velocity, 0.05f, 1.f);
    c (p.velVar, 0.f, 1.f);
    c (p.repetition, 0.f, 1.f);
    c (p.movement, 0.f, 1.f);
    c (p.leap, 0.f, 1.f);
    c (p.chromatic, 0.f, 1.f);
    c (p.rest, 0.f, 1.f);
    c (p.chordPref, 0.f, 1.f);
    p.progression = std::max (0, std::min (6, p.progression));
}

std::vector<int> scalePitches (int key, int scale, int lo, int hi)
{
    std::vector<int> out;
    for (int n = lo; n <= hi; ++n)
        if (inScale (n, key, scale))
            out.push_back (n);
    return out;
}

std::vector<Chord> progressionFor (const MelodyParams& p)
{
    if (p.progression == 6)
    {
        std::vector<Chord> c;
        if (parseProgression (p.customProgression, p.scale, c))
            return c;
    }
    return presetProgression (std::min (5, p.progression));
}

std::vector<int> chordPitchClasses (const MelodyParams& p, const std::vector<Chord>& prog, int bar)
{
    std::vector<int> pcs;
    if (prog.empty())
        return pcs;
    const Chord& c = prog[(size_t) bar % prog.size()];
    const int offs[3] = { 0, c.quality == ChordQuality::Minor ? 3 : 4, 7 };
    for (int o : offs)
    {
        const int pc = (p.key + c.root + o) % 12;
        if (inScale (pc, p.key, p.scale))
            pcs.push_back (pc);
    }
    if (pcs.empty())
    {
        const auto& iv = scaleDefs()[(size_t) p.scale].intervals;
        for (size_t k : { (size_t) 0, iv.size() / 2, iv.size() > 4 ? (size_t) 4 : iv.size() - 1 })
            pcs.push_back ((p.key + iv[k]) % 12);
    }
    return pcs;
}

void sanitizeMelody (Pattern& pat)
{
    const int total = pat.totalTicks();
    auto& m = pat.melody;
    for (auto& n : m)
    {
        n.pitch = std::max (0, std::min (127, n.pitch));
        n.vel = std::max (1, std::min (127, n.vel));
        n.tick = std::max (0, std::min (total - 1, n.tick));
        n.length = std::max (1, n.length);
    }
    std::stable_sort (m.begin(), m.end(), [] (const MelodyNote& a, const MelodyNote& b) { return a.tick != b.tick ? a.tick < b.tick : a.pitch < b.pitch; });
    // remove duplicates (same tick and pitch)
    m.erase (std::unique (m.begin(), m.end(), [] (const MelodyNote& a, const MelodyNote& b) { return a.tick == b.tick && a.pitch == b.pitch; }), m.end());
    // trim same-pitch overlaps
    for (size_t i = 0; i < m.size(); ++i)
        for (size_t j = i + 1; j < m.size(); ++j)
            if (m[j].pitch == m[i].pitch && m[j].tick < m[i].tick + m[i].length)
            {
                m[i].length = m[j].tick - m[i].tick;
                break;
            }
    m.erase (std::remove_if (m.begin(), m.end(), [] (const MelodyNote& n) { return n.length < 1; }), m.end());
    for (auto& n : m)
        n.length = std::max (1, std::min (n.length, total - n.tick));
}

// ---------------------------------------------------------------------------------
void generateMelody (const MelodyParams& in, Pattern& pat, const CoordHints* hints)
{
    MelodyParams p = in;
    sanitizeMelodyParams (p);
    const StyleDef st = styleDef (p.style);
    const auto info = timeSigInfo ((TimeSig) p.sig);
    const int S = info.stepsPerBar;

    pat.bars = p.bars;
    pat.sig = (TimeSig) p.sig;
    pat.melodySwing = p.swing;
    pat.melody.clear();

    Rng rng (p.seed, 1);
    std::vector<int> pitches = scalePitches (p.key, p.scale, p.minPitch, p.maxPitch);
    if (pitches.size() < 5)
        for (int n = p.minPitch; n <= p.maxPitch; ++n)
            pitches.push_back (n);
    std::sort (pitches.begin(), pitches.end());
    pitches.erase (std::unique (pitches.begin(), pitches.end()), pitches.end());
    const int np = (int) pitches.size();

    auto indexNear = [&] (int pitch)
    {
        int best = 0;
        for (int i = 0; i < np; ++i)
            if (std::abs (pitches[(size_t) i] - pitch) < std::abs (pitches[(size_t) best] - pitch))
                best = i;
        return best;
    };

    const float density = clamp01 (p.density * st.densMul);
    const float restP = clamp01 (p.rest + st.restAdd);
    const float repP = clamp01 (p.repetition + st.repAdd);
    const float leapP = clamp01 (p.leap * st.leapMul);
    const float moveW = clamp01 (p.movement + st.moveAdd);
    const std::vector<Chord> prog = progressionFor (p);

    // register centre
    const int centrePitch = p.key + 12 * (p.baseOctave + 1) + (int) std::lround (st.regBias * 5.0);
    int cur = indexNear (std::max (p.minPitch, std::min (p.maxPitch, centrePitch)));

    auto tonicPcs = [&] (int bar) -> std::vector<int>
    {
        if (p.chordAware)
            return chordPitchClasses (p, prog, bar);
        const auto& iv = scaleDefs()[(size_t) p.scale].intervals;
        std::vector<int> pcs;
        for (size_t k : { (size_t) 0, iv.size() > 2 ? (size_t) 2 : (size_t) 1, iv.size() > 4 ? (size_t) 4 : iv.size() - 1 })
            pcs.push_back ((p.key + iv[k]) % 12);
        return pcs;
    };
    auto isChordTone = [&] (int idx, const std::vector<int>& pcs)
    {
        const int pc = pitches[(size_t) idx] % 12;
        return std::find (pcs.begin(), pcs.end(), pc) != pcs.end();
    };

    // ----- rhythm for a fresh bar
    auto makeRhythm = [&] (int bar) -> std::vector<int>
    {
        std::vector<double> w ((size_t) S);
        const int totalSteps = S * p.bars;
        for (int s = 0; s < S; ++s)
        {
            double x = stepWeight (s, p.sig, S);
            if (s % 2 == 1)
                x *= 1.0 + st.sync * 2.0;
            else if (s % 4 == 2)
                x *= 1.0 + st.sync;
            if (st.grid == 2 && s % 2 == 1)
                x = 0.0;
            if (hints && hints->amount > 0.f && (size_t) (bar * S + s) < hints->accent.size() && bar * S + s < totalSteps)
                x *= 1.0 + hints->amount * 1.2 * hints->accent[(size_t) (bar * S + s)];
            w[(size_t) s] = x;
        }
        const double slots = st.grid == 2 ? S / 2.0 : (double) S;
        int target = (int) std::lround (slots * (0.10 + 0.55 * density));
        target = std::max (1, std::min ((int) slots, target));
        std::vector<int> chosen;
        std::vector<double> ww = w;
        if (rng.chance (0.85 - restP * 0.3))
        {
            chosen.push_back (0);
            ww[0] = 0;
        }
        while ((int) chosen.size() < target)
        {
            int s = weightedPick (rng, ww);
            if (ww[(size_t) s] <= 0)
                break;
            chosen.push_back (s);
            ww[(size_t) s] = 0;
            // discourage direct neighbours so notes have room
            if (s > 0)
                ww[(size_t) s - 1] *= 0.35;
            if (s + 1 < S)
                ww[(size_t) s + 1] *= 0.35;
        }
        std::sort (chosen.begin(), chosen.end());
        // rests: remove some notes (never all of them)
        std::vector<int> out;
        for (size_t i = 0; i < chosen.size(); ++i)
        {
            bool drop = i > 0 && rng.chance (restP * 0.55);
            if (hints && hints->amount > 0.f && (size_t) (bar * S + chosen[i]) < hints->leaveGap.size() && hints->leaveGap[(size_t) (bar * S + chosen[i])] && i > 0)
                drop = drop || rng.chance (hints->amount * 0.9);
            if (! drop)
                out.push_back (chosen[i]);
        }
        if (out.empty())
            out.push_back (0);
        return out;
    };

    // ----- pitch walk for fresh bars
    int arpDir = 1;
    int lastLeapDir = 0;
    auto choosePitch = [&] (int curIdx, int bar, int posInPhrase, int step, bool strong, bool last) -> int
    {
        const auto tones = tonicPcs (bar);
        // contour target for this part of the phrase
        double targetFrac = 0.5;
        switch (posInPhrase)
        {
            case 0: targetFrac = 0.55; break;
            case 1: targetFrac = 0.72; break;
            case 2: targetFrac = 0.55; break;
            default: targetFrac = 0.35; break;
        }
        if (st.descending)
            targetFrac -= 0.15;
        targetFrac += st.regBias * 0.1;
        const int mid = indexNear (p.minPitch + (int) std::lround ((p.maxPitch - p.minPitch) * targetFrac));

        std::vector<double> w ((size_t) np, 0.0);
        const int lo = std::max (0, curIdx - 7), hi = std::min (np - 1, curIdx + 7);
        for (int c = lo; c <= hi; ++c)
        {
            const int d = c - curIdx;
            const int ad = std::abs (d);
            double x;
            if (st.arp)
                x = 0.05;
            else if (ad == 0)
                x = (0.18 + 0.5 * repP * (1.0 - moveW)) * st.stepBias;
            else if (ad == 1)
                x = (1.0 + 1.2 * moveW) * st.stepBias;
            else if (ad == 2)
                x = 0.55 + 0.6 * moveW;
            else
                x = (0.04 + 0.7 * leapP) * (1.0 / (ad - 1.0)) * (1.0 - 0.4 * moveW);
            // after a leap, prefer to come back the other way by step
            if (lastLeapDir != 0 && ad >= 1 && ad <= 2)
                x *= (d * lastLeapDir < 0) ? 2.2 : 0.6;
            // contour
            const int toTarget = mid - curIdx;
            if (toTarget != 0 && d != 0)
                x *= ((d > 0) == (toTarget > 0)) ? 1.0 + 0.45 : 0.75;
            const bool ct = isChordTone (c, tones);
            if (strong)
                x *= ct ? 1.0 + (p.chordAware ? 1.0 + 3.0 * p.chordPref : 1.2 * st.triadPull) + st.chordBonus * 0.5 * st.triadPull : 1.0 - 0.55 * std::min (1.0, (double) st.triadPull);
            else if (st.arp || (p.chordAware && ct))
                x *= ct ? 1.0 + st.chordBonus * (st.arp ? 6.0 : 1.0) * p.chordPref : (st.arp ? 0.2 : 1.0);
            if (c == 0 || c == np - 1)
                x *= 0.6;
            w[(size_t) c] = x;
        }
        if (last)
        {
            // phrase ending resolves to a stable tone (tonic, or the chord root)
            const int rootPc = p.chordAware ? (p.key + prog[(size_t) bar % prog.size()].root) % 12 : p.key;
            for (int c = lo; c <= hi; ++c)
                if (pitches[(size_t) c] % 12 == rootPc)
                    w[(size_t) c] = w[(size_t) c] * 8.0 + 2.0;
        }
        if (st.arp)
        {
            // arpeggio: go to the next chord tone in the current direction
            int idx = curIdx;
            for (int tries = 0; tries < 8; ++tries)
            {
                idx += arpDir;
                if (idx < 0 || idx >= np)
                {
                    arpDir = -arpDir;
                    idx = curIdx;
                    continue;
                }
                if (isChordTone (idx, tones) && std::abs (idx - mid) <= np)
                    break;
            }
            if (idx >= 0 && idx < np && isChordTone (idx, tones) && ! rng.chance (0.12))
            {
                if (idx == 0 || idx == np - 1)
                    arpDir = -arpDir;
                return idx;
            }
        }
        const int pick = weightedPick (rng, w);
        const int d = pick - curIdx;
        lastLeapDir = std::abs (d) >= 3 ? (d > 0 ? 1 : -1) : 0;
        (void) step;
        return pick;
    };

    std::vector<std::vector<NoteSpec>> barNotes ((size_t) p.bars);
    const int phraseLen = std::min (4, p.bars);

    for (int b = 0; b < p.bars; ++b)
    {
        const int pos = b % phraseLen;
        const bool phraseEnd = (pos == phraseLen - 1);
        std::vector<NoteSpec> notes;

        // choose a source bar to repeat
        int ref = -1;
        if (b > 0 && rng.chance (repP))
        {
            if (pos == 0)
                ref = b - phraseLen >= 0 ? b - phraseLen : -1;       // phrase start repeats the previous phrase opening
            else if (pos == 1)
                ref = b - 1;                                         // answer repeats the motif
            else if (pos == 2)
                ref = rng.chance (0.5) ? b - 2 : -1;                 // contrast, or return
            else
                ref = b - 2;                                         // cadence reuses the answer bar
        }

        if (ref >= 0 && ref < (int) barNotes.size() && ! barNotes[(size_t) ref].empty())
        {
            notes = barNotes[(size_t) ref];
            const int shift = rng.chance (0.5) ? 0 : (rng.chance (0.5) ? 1 : -1) * rng.range (1, 2);
            for (auto& n : notes)
                n.pidx = std::max (0, std::min (np - 1, n.pidx + shift));
            // variation of the copy
            for (size_t i = 0; i < notes.size(); ++i)
            {
                if (! rng.chance (p.variation * 0.6))
                    continue;
                const int kind = rng.range (0, 2);
                if (kind == 0)
                    notes[i].pidx = std::max (0, std::min (np - 1, notes[i].pidx + (rng.chance (0.5) ? 1 : -1) * rng.range (1, 2)));
                else if (kind == 1 && i > 0 && notes[i].step - 1 > notes[i - 1].step)
                    notes[i].step -= 1;
                else if (kind == 2 && i + 1 < notes.size() && notes[i].step + 1 < notes[i + 1].step)
                    notes[i].step += 1;
            }
        }
        else
        {
            const auto rhythm = makeRhythm (b);
            int idx = cur;
            lastLeapDir = 0;
            for (size_t i = 0; i < rhythm.size(); ++i)
            {
                NoteSpec n;
                n.step = rhythm[i];
                n.strong = isStrong (n.step, p.sig);
                const bool last = phraseEnd && i + 1 == rhythm.size();
                idx = choosePitch (idx, b, pos, n.step, n.strong, last);
                n.pidx = idx;
                notes.push_back (n);
            }
        }

        // phrase endings resolve to a stable tone
        if (phraseEnd && ! notes.empty())
        {
            NoteSpec& n = notes.back();
            const int rootPc = p.chordAware ? (p.key + prog[(size_t) b % prog.size()].root) % 12 : p.key;
            int best = n.pidx;
            for (int d = 0; d < np; ++d)
            {
                bool found = false;
                for (int sgn : { 1, -1 })
                {
                    const int c = n.pidx + sgn * d;
                    if (c >= 0 && c < np && pitches[(size_t) c] % 12 == rootPc)
                    {
                        best = c;
                        found = true;
                        break;
                    }
                }
                if (found)
                    break;
            }
            // only snap if reasonably near (avoid big jumps)
            if (std::abs (best - n.pidx) <= 4)
                n.pidx = best;
        }
        if (! notes.empty())
            cur = notes.back().pidx;
        barNotes[(size_t) b] = notes;
    }

    // ----- convert to ticks
    for (int b = 0; b < p.bars; ++b)
    {
        auto& notes = barNotes[(size_t) b];
        std::sort (notes.begin(), notes.end(), [] (const NoteSpec& x, const NoteSpec& y) { return x.step < y.step; });
        const bool phraseEnd = (b % phraseLen == phraseLen - 1);
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const int startStep = notes[i].step;
            const int nextStep = (i + 1 < notes.size()) ? notes[i + 1].step : S;
            const int gap = (nextStep - startStep) * kStepTicks;
            float lenF = clamp01 (p.noteLength * st.lenMul);
            lenF = std::max (0.12f, lenF);
            int len = (int) std::lround (gap * lenF);
            if (i + 1 == notes.size() && phraseEnd)
                len = (int) std::lround (gap * std::max (0.7f, lenF));
            len = std::max (60, std::min (len, gap));

            MelodyNote mn;
            mn.tick = (b * S + startStep) * kStepTicks;
            mn.length = len;
            int pitch = pitches[(size_t) notes[i].pidx];

            // chromatic notes (off by default)
            if (p.chromatic > 0.f && ! isStrong (startStep, p.sig) && rng.chance (p.chromatic * 0.5))
            {
                const int alt = pitch + (rng.chance (0.5) ? 1 : -1);
                if (alt >= p.minPitch && alt <= p.maxPitch)
                    pitch = alt;
            }
            mn.pitch = pitch;

            float v = p.velocity * 127.f;
            const bool strong = isStrong (startStep, p.sig);
            if (strong)
                v += 11.f * st.accent;
            if (startStep == 0)
                v += 4.f;
            if (hints && hints->amount > 0.f && (size_t) (b * S + startStep) < hints->accent.size())
                v += hints->amount * 8.f * hints->accent[(size_t) (b * S + startStep)];
            v += (float) (rng.between (-1.0, 1.0) * p.velVar * 35.0);
            mn.vel = std::max (1, std::min (127, (int) std::lround (v)));
            pat.melody.push_back (mn);
        }
    }
    sanitizeMelody (pat);
}

// ---------------------------------------------------------------------------------
void varyMelody (Pattern& pat, const MelodyParams& in, float strength, uint32_t seed)
{
    MelodyParams p = in;
    sanitizeMelodyParams (p);
    strength = clamp01 (strength);
    auto& m = pat.melody;
    if (m.empty())
        return;
    Rng rng (seed, 7);
    const auto pitches = scalePitches (p.key, p.scale, p.minPitch, p.maxPitch);
    const int total = pat.totalTicks();
    const size_t maxChanges = (size_t) std::max (1.0, std::ceil (m.size() * 0.6 * strength + 0.5));
    size_t changes = 0;
    std::vector<MelodyNote> out;
    for (size_t i = 0; i < m.size(); ++i)
    {
        MelodyNote n = m[i];
        if (changes < maxChanges && rng.chance (strength * 0.6))
        {
            ++changes;
            const int kind = rng.range (0, 4);
            if (kind <= 1 && ! pitches.empty())
            {
                // move to a neighbouring scale pitch
                int idx = 0;
                for (size_t k = 0; k < pitches.size(); ++k)
                    if (std::abs (pitches[k] - n.pitch) < std::abs (pitches[(size_t) idx] - n.pitch))
                        idx = (int) k;
                idx = std::max (0, std::min ((int) pitches.size() - 1, idx + (rng.chance (0.5) ? 1 : -1) * rng.range (1, 2)));
                n.pitch = pitches[(size_t) idx];
            }
            else if (kind == 2)
            {
                const int shift = (rng.chance (0.5) ? 1 : -1) * kStepTicks;
                const int newTick = n.tick + shift;
                const bool freeSlot = newTick >= 0 && newTick + n.length <= total
                                      && std::none_of (m.begin(), m.end(), [&] (const MelodyNote& o) { return o.tick == newTick; });
                if (freeSlot)
                    n.tick = newTick;
            }
            else if (kind == 3)
                n.length = std::max (60, (int) (n.length * (rng.chance (0.5) ? 0.6 : 1.4)));
            else if (strength > 0.4f && i > 0 && i + 1 < m.size())
                continue; // drop this note
        }
        out.push_back (n);
    }
    if (out.empty())
        out.push_back (m.front());
    m = out;
    sanitizeMelody (pat);
    // never leave a note longer than the gap before the next one
    for (size_t i = 0; i + 1 < m.size(); ++i)
        if (m[i].tick + m[i].length > m[i + 1].tick)
            m[i].length = std::max (1, m[i + 1].tick - m[i].tick);
}
} // namespace mdf
