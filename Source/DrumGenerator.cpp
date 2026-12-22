#include "DrumGenerator.h"

#include <cmath>

#include "Rng.h"

namespace mdf
{
namespace
{
struct FeelDef
{
    float kick[16];
    float snare[16];
    bool clapPrimary; // backbeat is a clap, the snare lane only plays ghosts and fills
    bool openOffbeat; // open hat on every offbeat eighth
    bool ride;
    bool crash;
    float rim[16];
    float perc[16];
};

const FeelDef& feelDef (int f)
{
    static const FeelDef d[10] = {
        // 0 backbeat
        { { 1, 0, 0, .2f, 0, 0, .25f, .2f, .85f, 0, .45f, .3f, 0, 0, .25f, 0 },
          { 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0 }, false, false, false, true,
          { 0, 0, 0, .1f, 0, 0, 0, .15f, 0, 0, 0, .15f, 0, 0, .2f, .2f }, { .1f, .2f, .8f, .3f, .2f, .3f, .8f, .3f, .2f, .3f, .8f, .3f, .2f, .3f, .8f, .3f } },
        // 1 half-time
        { { 1, 0, 0, .3f, 0, 0, .3f, .35f, 0, 0, .5f, .35f, 0, .25f, .25f, 0 },
          { 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0 }, false, false, false, true,
          { 0, 0, 0, 0, 0, 0, 0, .2f, 0, 0, 0, 0, 0, 0, .2f, .25f }, { 0, .2f, .6f, .3f, .1f, .3f, .7f, .3f, 0, .3f, .7f, .3f, .1f, .3f, .7f, .35f } },
        // 2 four on the floor
        { { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 },
          { 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0 }, true, true, false, true,
          { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, .2f, 0, 0, .2f, 0 }, { 0, .2f, .9f, .35f, 0, .3f, .9f, .35f, 0, .3f, .9f, .35f, 0, .3f, .9f, .4f } },
        // 3 breakbeat (dnb)
        { { 1, 0, 0, .3f, 0, 0, .25f, .3f, 0, 0, .9f, .2f, 0, .25f, 0, 0 },
          { 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0 }, false, false, true, true,
          { 0, 0, 0, 0, 0, 0, .2f, 0, 0, 0, 0, 0, 0, .2f, 0, .3f }, { 0, .2f, .6f, .3f, .1f, .3f, .6f, .3f, 0, .3f, .6f, .3f, .1f, .3f, .7f, .35f } },
        // 4 dembow
        { { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 },
          { 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 1, 0 }, false, false, false, true,
          { 0, 0, 0, 0, 0, 0, 0, .3f, 0, 0, 0, 0, 0, 0, 0, .35f }, { 0, .2f, .7f, .3f, 0, .3f, .7f, .35f, 0, .3f, .7f, .3f, 0, .3f, .7f, .35f } },
        // 5 afro groove
        { { 1, 0, 0, .3f, 0, 0, .65f, 0, 0, 0, .6f, .2f, 0, .3f, 0, 0 },
          { 0, 0, 0, 0, .6f, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0 }, false, true, false, false,
          { 0, 0, 0, .6f, 0, 0, 0, .6f, 0, 0, 0, .6f, 0, 0, 0, .5f }, { 0, .5f, .8f, .6f, 0, .6f, .8f, .5f, 0, .6f, .8f, .5f, .1f, .6f, .8f, .6f } },
        // 6 shuffle (amapiano)
        { { 1, 0, 0, .3f, 0, 0, .5f, 0, .4f, 0, .6f, 0, 0, 0, .3f, 0 },
          { 0, 0, 0, 0, .4f, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0 }, false, false, false, false,
          { 0, 0, 0, .2f, 0, 0, 0, .3f, 0, 0, 0, .3f, 0, 0, 0, .3f }, { .1f, .4f, .7f, .5f, .1f, .5f, .7f, .5f, .1f, .5f, .7f, .5f, .1f, .5f, .7f, .5f } },
        // 7 jersey club
        { { 1, 0, 0, .9f, 0, 0, .8f, 0, .6f, 0, .5f, .3f, 0, 0, .3f, 0 },
          { 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0 }, false, false, false, true,
          { 0, 0, 0, 0, 0, 0, 0, .2f, 0, 0, 0, 0, 0, 0, 0, .3f }, { 0, .3f, .6f, .3f, 0, .3f, .6f, .3f, 0, .3f, .6f, .3f, 0, .3f, .7f, .4f } },
        // 8 drill
        { { 1, 0, 0, .3f, 0, 0, 0, .65f, 0, 0, .7f, 0, 0, .5f, 0, 0 },
          { 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, .3f }, false, false, false, true,
          { 0, 0, 0, 0, 0, 0, 0, .2f, 0, 0, 0, 0, 0, 0, .25f, .3f }, { 0, .2f, .6f, .3f, .1f, .3f, .6f, .3f, 0, .3f, .6f, .3f, .1f, .3f, .6f, .3f } },
        // 9 sparse / ambient
        { { .9f, 0, 0, 0, 0, 0, 0, 0, 0, 0, .3f, 0, 0, 0, 0, 0 },
          { 0, 0, 0, 0, 0, 0, 0, 0, .4f, 0, 0, 0, 0, 0, 0, 0 }, false, false, false, false,
          { 0, 0, 0, 0, 0, 0, 0, .15f, 0, 0, 0, 0, 0, 0, 0, 0 }, { 0, 0, .3f, 0, 0, 0, .3f, 0, 0, 0, .3f, 0, 0, 0, .3f, 0 } },
    };
    return d[std::max (0, std::min (9, f))];
}

float clamp01 (float v) { return std::max (0.f, std::min (1.f, v)); }
int clampVel (int v) { return std::max (1, std::min (127, v)); }

struct Ctx
{
    DrumParams p;
    int S = 16;      // steps per bar
    int bars = 4;
    int sig = 0;
    int ticksPerBar = 3840;
    FeelDef feel;
    std::vector<FillRegion> fills;
    uint32_t salt = 0;

    int stepTick (int bar, int step) const { return (bar * S + step) * kStepTicks; }
    int total() const { return bars * ticksPerBar; }
    int absStep (int bar, int step) const { return bar * S + step; }
    bool inFill (int absStp) const
    {
        for (const auto& f : fills)
            if (absStp >= f.startStep && absStp < f.endStep)
                return true;
        return false;
    }
};

// Feel weights for 12-step bars (3/4 and 6/8)
void adjustForSig (Ctx& c)
{
    if (c.sig == (int) TimeSig::FourFour)
        return;
    auto& f = c.feel;
    for (int i = 0; i < 16; ++i)
        f.kick[i] = f.snare[i] = f.rim[i] = f.perc[i] = 0.f;
    if (c.sig == (int) TimeSig::ThreeFour)
    {
        f.kick[0] = 1.f; f.kick[6] = .3f; f.kick[8] = .25f; f.kick[10] = .2f;
        f.snare[4] = 1.f; f.snare[8] = .9f;
        f.rim[7] = .2f; f.rim[11] = .2f;
        for (int i = 0; i < 12; ++i)
            f.perc[i] = (i % 4 == 2) ? .7f : (i % 2 == 1 ? .3f : .15f);
    }
    else // 6/8: two groups of three eighths
    {
        f.kick[0] = 1.f; f.kick[6] = .55f; f.kick[3] = .25f; f.kick[9] = .3f; f.kick[8] = .2f;
        f.snare[6] = 1.f; f.snare[10] = .15f;
        f.rim[3] = .2f; f.rim[9] = .25f;
        for (int i = 0; i < 12; ++i)
            f.perc[i] = (i % 2 == 0) ? ((i % 6 == 0) ? .2f : .65f) : .3f;
    }
    f.openOffbeat = false;
    f.clapPrimary = false;
}

DrumEvent makeEv (int tick, int vel, int len = 120, int prob = 100)
{
    DrumEvent e;
    e.tick = tick;
    e.vel = clampVel (vel);
    e.length = len;
    e.prob = std::max (1, std::min (100, prob));
    return e;
}

void humanizeEvent (DrumEvent& e, const Ctx& c, Rng& rng, float timingScale = 1.f)
{
    const float h = c.p.humanize;
    e.vel = clampVel (e.vel + (int) std::lround (rng.between (-1.0, 1.0) * (c.p.velVar * 26.0 + h * 8.0)));
    if (h > 0.f && e.tick > 0)
        e.offset = (int) std::lround (rng.between (-1.0, 1.0) * h * 24.0 * timingScale);
}

bool hasTick (const DrumLane& l, int tick)
{
    for (const auto& e : l.events)
        if (e.tick == tick)
            return true;
    return false;
}

void eraseRange (DrumLane& l, int t0, int t1)
{
    l.events.erase (std::remove_if (l.events.begin(), l.events.end(), [&] (const DrumEvent& e) { return e.tick >= t0 && e.tick < t1; }), l.events.end());
}

// bar index that backbeat is "clap only" for (when snare + clap alternate)
bool clapOnlyBar (const Ctx&, int bar) { return bar % 2 == 1; }

// beat structure helpers
int beatSteps (const Ctx& c) { return c.sig == (int) TimeSig::SixEight ? 6 : 4; }

// ---------------------------------------------------------------------------------
// velocity roll across n hits
int rollVel (int shape, int i, int n, int base, int top)
{
    const float f = n <= 1 ? 1.f : (float) i / (float) (n - 1);
    switch (shape)
    {
        case 1: return (int) std::lround (base + (top - base) * f);
        case 2: return (int) std::lround (top - (top - base) * f);
        default: return (int) std::lround ((base + top) * 0.5);
    }
}

void addRoll (DrumLane& l, int startTick, int endTick, int spacing, int shape, int loVel, int hiVel, int prob = 100)
{
    eraseRange (l, startTick, endTick);
    const int n = std::max (1, (endTick - startTick) / spacing);
    for (int i = 0; i < n; ++i)
        l.events.push_back (makeEv (startTick + i * spacing, rollVel (shape, i, n, loVel, hiVel), std::min (spacing, 100), prob));
}

// ---------------------------------------------------------------------------------
void genKick (const Ctx& c, Pattern& pat, DrumLane& lane, Rng& rng)
{
    lane.events.clear();
    const auto& f = c.feel;
    const bool isFloor = c.sig == (int) TimeSig::FourFour && c.p.feel == 2;
    const float dens = c.p.density;
    // snare backbeat ticks to stay clear of
    std::vector<int> snareTicks;
    if (pat.lanes.size() > L_SNARE)
        for (const auto& e : pat.lanes[L_SNARE].events)
            if (e.vel >= 70)
                snareTicks.push_back (e.tick);

    auto makeBar = [&] (std::vector<int>& steps, bool varied)
    {
        steps.clear();
        std::vector<std::pair<float, int>> optional;
        for (int s = 0; s < c.S; ++s)
        {
            const float w = f.kick[s];
            if (w <= 0.f)
                continue;
            if (w >= 0.95f)
            {
                steps.push_back (s);
                continue;
            }
            float prob = w * (0.30f + 1.35f * dens);
            const bool off = (s % beatSteps (c)) != 0;
            if (off)
                prob *= 0.35f + 1.3f * c.p.syncopation;
            if (varied)
                prob = prob * (1.f - c.p.kickVar * 0.5f) + (float) rng.uniform() * c.p.kickVar * 0.5f;
            prob = std::min (0.95f, prob);
            if (rng.chance (prob))
                optional.push_back ({ w, s });
        }
        // cap kick count so low density never gets cluttered
        const int maxExtra = isFloor ? 2 : 1 + (int) std::lround (dens * 4.0 + c.p.kickVar * 1.5);
        std::sort (optional.begin(), optional.end(), [] (const auto& a, const auto& b) { return a.first > b.first; });
        for (int i = 0; i < (int) optional.size() && i < maxExtra; ++i)
            steps.push_back (optional[(size_t) i].second);
        std::sort (steps.begin(), steps.end());
    };

    std::vector<int> base, var;
    makeBar (base, false);
    makeBar (var, true);
    for (int b = 0; b < c.bars; ++b)
    {
        const bool useVar = (b % 4 == 3) || (b % 2 == 1 && rng.chance (c.p.kickVar * 0.5));
        const auto& steps = useVar ? var : base;
        for (int s : steps)
        {
            const int t = c.stepTick (b, s);
            // optional kicks stay clear of the snare; the structural kicks (weight ~1) always play
            if (f.kick[s] < 0.95f && std::find (snareTicks.begin(), snareTicks.end(), t) != snareTicks.end())
                continue;
            int vel = (s % beatSteps (c) == 0) ? 118 : 100;
            DrumEvent e = makeEv (t, vel, 120);
            humanizeEvent (e, c, rng, 0.25f);
            lane.events.push_back (e);
        }
    }
}

void genSnare (const Ctx& c, Pattern&, DrumLane& lane, Rng& rng, bool clapLane)
{
    lane.events.clear();
    const auto& f = c.feel;
    for (int b = 0; b < c.bars; ++b)
    {
        // backbeat
        for (int s = 0; s < c.S; ++s)
        {
            const float w = f.snare[s];
            if (w <= 0.f)
                continue;
            bool play;
            if (c.p.clapWithSnare)
                play = true;                                   // layered: both lanes play the backbeat
            else if (f.clapPrimary)
                play = clapLane;                               // house style: the clap is the backbeat
            else
                play = clapLane ? clapOnlyBar (c, b) : ! clapOnlyBar (c, b); // alternate bars
            if (! play)
                continue;
            float prob = w >= 0.95f ? 1.f : w * (0.5f + c.p.density);
            if (! c.p.backbeatLock && b % 4 == 3 && ! clapLane && rng.chance (c.p.snareVar * 0.2) && w < 0.95f)
                prob = 0.f;
            if (! rng.chance (prob))
                continue;
            int tick = c.stepTick (b, s);
            if (! c.p.backbeatLock && ! clapLane && b % 4 == 3 && w >= 0.95f && rng.chance (c.p.snareVar * 0.15) && s >= 2)
                tick -= kStepTicks * 2; // anticipated snare
            DrumEvent e = makeEv (tick, clapLane ? 104 : 112, 120);
            humanizeEvent (e, c, rng, 0.6f);
            lane.events.push_back (e);
        }
    }
    if (! clapLane)
    {
        // ghost snares: quiet hits on weak positions away from the backbeat
        for (int b = 0; b < c.bars; ++b)
            for (int s = 0; s < c.S; ++s)
            {
                if (f.snare[s] > 0.f || f.kick[s] >= 0.95f)
                    continue;
                bool nearBack = false;
                for (int d : { -1, 1, 2 })
                {
                    const int q = s + d;
                    if (q >= 0 && q < c.S && f.snare[q] >= 0.95f)
                        nearBack = true;
                }
                float prob = c.p.ghost * (nearBack ? 0.45f : 0.18f) * (s % 2 == 1 ? (0.6f + c.p.syncopation) : 0.7f);
                if (c.p.ghost <= 0.001f || ! rng.chance (prob))
                    continue;
                DrumEvent e = makeEv (c.stepTick (b, s), 38 + rng.range (0, 14), 100, rng.chance (0.5) ? 100 : 80);
                humanizeEvent (e, c, rng, 0.6f);
                lane.events.push_back (e);
            }
        // snare variation: occasional extra hit near the end of the phrase
        for (int b = 3; b < c.bars; b += 4)
            if (rng.chance (c.p.snareVar * 0.6))
            {
                const int s = c.S - 1 - rng.range (0, 2);
                if (! hasTick (lane, c.stepTick (b, s)))
                    lane.events.push_back (makeEv (c.stepTick (b, s), 78 + rng.range (0, 12)));
            }
    }
}

void genOpenHat (const Ctx& c, Pattern&, DrumLane& lane, Rng& rng)
{
    lane.events.clear();
    for (int b = 0; b < c.bars; ++b)
    {
        std::vector<int> steps;
        if (c.feel.openOffbeat && c.sig == (int) TimeSig::FourFour)
        {
            for (int s = 2; s < c.S; s += 4)
                if (rng.chance (0.35 + 0.65 * c.p.openHat * 1.4))
                    steps.push_back (s);
        }
        else
        {
            // sparse open hats on the "and" of a beat, usually just before the next bar
            const int cand[] = { c.S - 2, c.S / 2 - 2, c.S - 1 };
            for (int s : cand)
                if (s >= 0 && rng.chance (c.p.openHat * 0.5))
                {
                    steps.push_back (s);
                    break;
                }
        }
        for (int s : steps)
        {
            DrumEvent e = makeEv (c.stepTick (b, s), 84, 240);
            humanizeEvent (e, c, rng, 0.8f);
            lane.events.push_back (e);
        }
    }
}

void genHat (const Ctx& c, Pattern& pat, DrumLane& lane, Rng& rng)
{
    lane.events.clear();
    const int div = c.sig == (int) TimeSig::FourFour ? c.p.hatDiv : std::min (c.p.hatDiv, 1);
    const int stepStride = div == 0 ? 2 : 1;
    const float cx = c.p.hatComplexity;
    const int bsteps = beatSteps (c);

    std::vector<int> openTicks;
    if (pat.lanes.size() > L_OHAT)
        for (const auto& e : pat.lanes[L_OHAT].events)
            openTicks.push_back (e.tick);

    // one bar motif: velocity + omissions, repeated with small variations
    struct Cell { bool on; int vel; int prob; };
    auto makeMotif = [&] ()
    {
        std::vector<Cell> m ((size_t) c.S, Cell { false, 0, 100 });
        for (int s = 0; s < c.S; s += stepStride)
        {
            Cell cell { true, 66, 100 };
            const bool onBeat = s % bsteps == 0;
            const bool eighth = s % 2 == 0;
            if (onBeat)
                cell.vel += (int) std::lround (28 * c.p.accent) + 8;
            else if (eighth)
                cell.vel += (int) std::lround (10 * c.p.accent);
            else
                cell.vel -= 8;
            float restP = (eighth ? 0.0f : 0.05f + 0.10f * cx) * (1.1f - c.p.density) + (cx * 0.06f);
            if (c.p.density < 0.25f)
                restP += 0.2f;
            if (rng.chance (restP) && ! onBeat)
                cell.on = false;
            if (cell.on && ! eighth && cx > 0.5f && rng.chance (cx * 0.25))
                cell.prob = 70 + rng.range (0, 20);
            m[(size_t) s] = cell;
        }
        return m;
    };
    auto motif = makeMotif();
    auto motifB = makeMotif();

    for (int b = 0; b < c.bars; ++b)
    {
        const auto& m = (b % 2 == 1 && rng.chance (0.35 + 0.4 * cx)) || b % 4 == 3 ? motifB : motif;
        for (int s = 0; s < c.S; s += stepStride)
        {
            const Cell& cell = m[(size_t) s];
            if (! cell.on)
                continue;
            const int t = c.stepTick (b, s);
            if (std::find (openTicks.begin(), openTicks.end(), t) != openTicks.end())
                continue;
            DrumEvent e = makeEv (t, cell.vel, 60, cell.prob);
            humanizeEvent (e, c, rng, 1.f);
            lane.events.push_back (e);
            if (div == 2 && rng.chance (0.18 + 0.5 * cx)) // 32nd note between sixteenths
            {
                DrumEvent x = makeEv (t + kStepTicks / 2, cell.vel - 22, 50, 85);
                humanizeEvent (x, c, rng, 0.4f);
                lane.events.push_back (x);
            }
        }

        // triplet beats: three eighth triplets (320 ticks) or six sixteenth triplets (160 ticks)
        const int beats = c.S / bsteps;
        for (int beat = 0; beat < beats; ++beat)
        {
            if (c.p.tripletProb <= 0.f || ! rng.chance (c.p.tripletProb * (0.5 + cx)))
                continue;
            const int t0 = c.stepTick (b, beat * bsteps);
            const int len = bsteps * kStepTicks;
            const int spacing = (div >= 1 && rng.chance (0.5)) ? len / 6 : len / 3;
            eraseRange (lane, t0, t0 + len);
            for (int k = 0; k < len / spacing; ++k)
            {
                DrumEvent e = makeEv (t0 + k * spacing, (k % (spacing == len / 3 ? 1 : 2) == 0 ? 92 : 70) + (int) std::lround (6 * c.p.accent), spacing - 20);
                humanizeEvent (e, c, rng, 0.3f);
                lane.events.push_back (e);
            }
        }
    }

    // rolls (32nd notes or sixteenth triplets)
    const int rollTicks = c.p.rollLength == 0 ? 2 * kStepTicks : c.p.rollLength == 1 ? bsteps * kStepTicks : 2 * bsteps * kStepTicks;
    for (int b = 0; b < c.bars; ++b)
    {
        bool allowed = false;
        int startStep = c.S - rollTicks / kStepTicks;
        if (c.p.rollPlacement == 0)
            allowed = true;
        else if (c.p.rollPlacement == 2)
            allowed = (b % 4 == 3) || b == c.bars - 1;
        else
        {
            allowed = true;
            const int beatsInBar = c.S / bsteps;
            startStep = rng.range (0, std::max (0, beatsInBar - 1)) * bsteps + (rollTicks <= bsteps * kStepTicks ? rng.range (0, 1) * (bsteps / 2) : 0);
            startStep = std::min (startStep, c.S - rollTicks / kStepTicks);
        }
        if (! allowed || startStep < 0)
            continue;
        const double prob = c.p.roll >= 0.999f ? 1.0 : c.p.roll * (c.p.rollPlacement == 1 ? 0.7 : 1.0);
        if (! rng.chance (prob))
            continue;
        const int t0 = c.stepTick (b, startStep), t1 = std::min (c.total(), t0 + rollTicks);
        const bool trip = rng.chance (c.p.tripletProb);
        const int spacing = trip ? kStepTicks * 2 / 3 : kStepTicks / 2;
        addRoll (lane, t0, t1, spacing, c.p.rollShape, 55, 112);
    }
}

void genPerc (const Ctx& c, Pattern& pat, DrumLane& lane, Rng& rng, int which)
{
    lane.events.clear();
    if (! c.p.percussion || c.p.percDensity <= 0.001f)
        return;
    const auto& f = c.feel;
    std::vector<int> other;
    if (which == 2 && pat.lanes.size() > L_PERC1)
        for (const auto& e : pat.lanes[L_PERC1].events)
            other.push_back (e.tick);
    auto makeBar = [&] ()
    {
        std::vector<int> steps;
        for (int s = 0; s < c.S; ++s)
        {
            float w = f.perc[s] * c.p.percDensity * (which == 1 ? 1.0f : 0.75f);
            if (s % 2 == 1)
                w *= 0.5f + c.p.syncopation;
            if (rng.chance (std::min (0.85f, w)))
                steps.push_back (s);
        }
        return steps;
    };
    const auto a = makeBar();
    const auto b2 = makeBar();
    for (int b = 0; b < c.bars; ++b)
    {
        const auto& steps = (b % 4 == 3) ? b2 : a;
        for (int s : steps)
        {
            const int t = c.stepTick (b, s);
            if (which == 2 && std::find (other.begin(), other.end(), t) != other.end())
                continue; // call and response: perc 2 answers into the gaps of perc 1
            DrumEvent e = makeEv (t, which == 1 ? 82 : 74, 100, 90);
            humanizeEvent (e, c, rng, 0.8f);
            lane.events.push_back (e);
        }
    }
}

void genRim (const Ctx& c, Pattern&, DrumLane& lane, Rng& rng)
{
    lane.events.clear();
    if (! c.p.percussion)
        return;
    for (int b = 0; b < c.bars; ++b)
        for (int s = 0; s < c.S; ++s)
        {
            const float w = c.feel.rim[s];
            if (w <= 0.f)
                continue;
            if (rng.chance (w * (0.3f + c.p.percDensity * 1.6f)))
            {
                DrumEvent e = makeEv (c.stepTick (b, s), 88 + rng.range (-6, 6), 100);
                humanizeEvent (e, c, rng, 0.7f);
                lane.events.push_back (e);
            }
        }
}

void genCrash (const Ctx& c, Pattern&, DrumLane& lane, Rng& rng)
{
    lane.events.clear();
    if (! c.feel.crash)
        return;
    for (int b = 0; b < c.bars; b += 4)
        if (b == 0 || rng.chance (0.5 + 0.4 * c.p.density))
            lane.events.push_back (makeEv (c.stepTick (b, 0), 105 + rng.range (-5, 5), 480));
}

void genRide (const Ctx& c, Pattern&, DrumLane& lane, Rng& rng)
{
    lane.events.clear();
    if (! c.feel.ride)
        return;
    for (int b = 0; b < c.bars; ++b)
        for (int s = 0; s < c.S; s += 2)
            if (rng.chance (0.55 + 0.4 * c.p.density))
            {
                DrumEvent e = makeEv (c.stepTick (b, s), (s % 4 == 0 ? 84 : 66), 120);
                humanizeEvent (e, c, rng, 0.7f);
                lane.events.push_back (e);
            }
}

void genTom (const Ctx& c, Pattern&, DrumLane& lane, Rng&)
{
    lane.events.clear(); // toms only appear in fills
    (void) c;
}

void genCustom (const Ctx& c, Pattern&, DrumLane& lane, Rng& rng)
{
    lane.events.clear();
    for (int b = 0; b < c.bars; ++b)
        for (int s = 0; s < c.S; ++s)
        {
            float w = c.feel.perc[s] * c.p.percDensity * 0.9f;
            if (rng.chance (std::min (0.8f, w)))
            {
                DrumEvent e = makeEv (c.stepTick (b, s), 76 + rng.range (-6, 6), 100, 90);
                humanizeEvent (e, c, rng, 0.8f);
                lane.events.push_back (e);
            }
        }
}

// ---------------------------------------------------------------------------------
// fills modify the lanes they use (inside the fill regions only)
void applyFillToLane (const Ctx& c, DrumLane& lane, int laneIndex, Rng& rng)
{
    if (c.fills.empty())
        return;
    const float inten = clamp01 (0.35f + c.p.fill * 0.65f);
    const int style = c.p.fillStyle;
    for (const auto& r : c.fills)
    {
        const int t0 = r.startStep * kStepTicks;
        const int t1 = std::min (c.total(), r.endStep * kStepTicks);
        if (t1 <= t0)
            continue;
        const int steps = (t1 - t0) / kStepTicks;
        auto grid = [&] (int stepSize) { return stepSize; };
        (void) grid;
        switch (style)
        {
            case 0: // snare roll
                if (laneIndex == L_SNARE)
                    addRoll (lane, t0, t1, steps >= 6 && inten > 0.6f && rng.chance (0.5) ? kStepTicks / 2 : kStepTicks, 1, 60, 120);
                else if (laneIndex == L_CHAT || laneIndex == L_OHAT || laneIndex == L_PERC1 || laneIndex == L_PERC2)
                    eraseRange (lane, t0, t1);
                break;
            case 1: // tom fill
                if (laneIndex == L_TOM)
                {
                    eraseRange (lane, t0, t1);
                    const int spacing = steps >= 8 ? kStepTicks : kStepTicks;
                    const int n = (t1 - t0) / spacing;
                    for (int i = 0; i < n; ++i)
                        if (i == 0 || rng.chance (0.45 + 0.5 * inten))
                            lane.events.push_back (makeEv (t0 + i * spacing, 96 + rng.range (-6, 10) - i * 2, 160));
                }
                else if (laneIndex == L_SNARE)
                    eraseRange (lane, t0 + kStepTicks, t1);
                else if (laneIndex == L_CHAT || laneIndex == L_OHAT)
                    eraseRange (lane, t0, t1);
                break;
            case 2: // hi-hat roll
                if (laneIndex == L_CHAT)
                    addRoll (lane, t0, t1, rng.chance (c.p.tripletProb) ? kStepTicks * 2 / 3 : kStepTicks / 2, 1, 50, 118);
                else if (laneIndex == L_OHAT)
                    eraseRange (lane, t0, t1);
                break;
            case 3: // percussion fill
                if (laneIndex == L_PERC1 || laneIndex == L_PERC2 || laneIndex == L_RIM)
                {
                    eraseRange (lane, t0, t1);
                    for (int t = t0; t < t1; t += kStepTicks)
                        if (rng.chance (0.35 + 0.55 * inten))
                            lane.events.push_back (makeEv (t, 80 + rng.range (-8, 12), 100, 100));
                }
                break;
            default: // transition
                if (laneIndex == L_SNARE)
                    addRoll (lane, std::max (t0, t1 - 4 * kStepTicks), t1, kStepTicks, 1, 56, 118);
                else if (laneIndex == L_KICK)
                {
                    eraseRange (lane, std::max (t0, t1 - 2 * kStepTicks), t1);
                    if (inten > 0.5f)
                        lane.events.push_back (makeEv (t1 - kStepTicks, 112, 120));
                }
                else if (laneIndex == L_CHAT)
                    eraseRange (lane, std::max (t0, t1 - 4 * kStepTicks), t1);
                else if (laneIndex == L_CRASH && t1 < c.total() && ! hasTick (lane, t1))
                    lane.events.push_back (makeEv (t1, 108, 480));
                break;
        }
    }
}

Ctx makeCtx (const DrumParams& in, int bars, uint32_t salt)
{
    Ctx c;
    c.p = in;
    sanitizeDrumParams (c.p);
    c.bars = bars;
    c.sig = c.p.sig;
    const auto info = timeSigInfo ((TimeSig) c.sig);
    c.S = info.stepsPerBar;
    c.ticksPerBar = info.ticksPerBar;
    c.feel = feelDef (c.p.feel);
    adjustForSig (c);
    c.fills = planFills (c.p, bars);
    c.salt = salt;
    return c;
}

void genLane (const Ctx& c, Pattern& pat, int laneIndex)
{
    auto& lane = pat.lanes[(size_t) laneIndex];
    Rng rng (c.p.seed, (uint64_t) (laneIndex + 1) * 7919u + c.salt * 104729u);
    Rng fillRng (c.p.seed, (uint64_t) (laneIndex + 1) * 6151u + 99u + c.salt * 15485863u);
    switch (laneIndex)
    {
        case L_KICK:  genKick (c, pat, lane, rng); break;
        case L_SNARE: genSnare (c, pat, lane, rng, false); break;
        case L_CLAP:  genSnare (c, pat, lane, rng, true); break;
        case L_CHAT:  genHat (c, pat, lane, rng); break;
        case L_OHAT:  genOpenHat (c, pat, lane, rng); break;
        case L_PERC1: genPerc (c, pat, lane, rng, 1); break;
        case L_PERC2: genPerc (c, pat, lane, rng, 2); break;
        case L_RIM:   genRim (c, pat, lane, rng); break;
        case L_TOM:   genTom (c, pat, lane, rng); break;
        case L_CRASH: genCrash (c, pat, lane, rng); break;
        case L_RIDE:  genRide (c, pat, lane, rng); break;
        default:      genCustom (c, pat, lane, rng); break;
    }
    applyFillToLane (c, lane, laneIndex, fillRng);
}

void ensureLanes (Pattern& pat, int mapping)
{
    if (pat.lanes.empty())
        pat.lanes = makeDefaultLanes (mapping);
}
} // namespace

// ---------------------------------------------------------------------------------
void sanitizeDrumParams (DrumParams& p)
{
    static const int validBars[] = { 1, 2, 4, 8, 16 };
    int best = 4, bd = 1000;
    for (int b : validBars)
        if (std::abs (b - p.bars) < bd)
        {
            bd = std::abs (b - p.bars);
            best = b;
        }
    p.bars = best;
    p.sig = std::max (0, std::min (2, p.sig));
    p.feel = std::max (0, std::min (9, p.feel));
    p.hatDiv = std::max (0, std::min (2, p.hatDiv));
    p.rollLength = std::max (0, std::min (2, p.rollLength));
    p.rollPlacement = std::max (0, std::min (2, p.rollPlacement));
    p.rollShape = std::max (0, std::min (2, p.rollShape));
    p.fillPosition = std::max (0, std::min (4, p.fillPosition));
    p.fillStyle = std::max (0, std::min (4, p.fillStyle));
    p.fillUserStep = std::max (0, std::min (15, p.fillUserStep));
    for (float* v : { &p.density, &p.swing, &p.humanize, &p.velVar, &p.ghost, &p.syncopation, &p.hatComplexity, &p.roll, &p.fill, &p.openHat,
                      &p.kickVar, &p.snareVar, &p.percDensity, &p.tripletProb, &p.accent })
        *v = clamp01 (*v);
}

std::vector<FillRegion> planFills (const DrumParams& in, int bars)
{
    DrumParams p = in;
    sanitizeDrumParams (p);
    const int S = timeSigInfo ((TimeSig) p.sig).stepsPerBar;
    const int bsteps = p.sig == (int) TimeSig::SixEight ? 6 : 4;
    std::vector<FillRegion> out;
    if (p.fill <= 0.001f)
        return out;
    Rng rng (p.seed, 4242);
    auto take = [&] () { return p.fill >= 0.999f || rng.chance (p.fill); };
    switch (p.fillPosition)
    {
        case 0: // end of every bar (last eighth) -- the very last bar uses a full beat
            for (int b = 0; b < bars; ++b)
                if (take())
                    out.push_back ({ b * S + S - 2, (b + 1) * S });
            break;
        case 1: // end of each four-bar phrase
        {
            const int phrase = std::min (4, bars);
            for (int b = phrase - 1; b < bars; b += phrase)
                if (take())
                    out.push_back ({ b * S + S - bsteps, (b + 1) * S });
            break;
        }
        case 2: // final beat of the pattern
            if (take())
                out.push_back ({ bars * S - bsteps, bars * S });
            break;
        case 3: // final half bar of the pattern
            if (take())
                out.push_back ({ bars * S - S / 2, bars * S });
            break;
        default: // user selected position in the last bar of each phrase
        {
            const int phrase = std::min (4, bars);
            for (int b = phrase - 1; b < bars; b += phrase)
                if (take())
                {
                    const int st = std::min (S - 1, p.fillUserStep);
                    out.push_back ({ b * S + st, (b + 1) * S });
                }
            break;
        }
    }
    return out;
}

void sanitizeDrums (Pattern& pat)
{
    const int total = pat.totalTicks();
    for (auto& l : pat.lanes)
    {
        l.note = std::max (0, std::min (127, l.note));
        for (auto& e : l.events)
        {
            e.tick = std::max (0, std::min (total - 1, e.tick));
            e.vel = clampVel (e.vel);
            e.prob = std::max (1, std::min (100, e.prob));
            e.length = std::max (1, e.length);
            e.offset = std::max (-120, std::min (120, e.offset));
        }
        std::stable_sort (l.events.begin(), l.events.end(), [] (const DrumEvent& a, const DrumEvent& b) { return a.tick < b.tick; });
        // one event per tick: keep the loudest
        std::vector<DrumEvent> out;
        for (const auto& e : l.events)
        {
            if (! out.empty() && out.back().tick == e.tick)
            {
                if (e.vel > out.back().vel)
                    out.back() = e;
            }
            else
                out.push_back (e);
        }
        l.events = out;
        for (auto& e : l.events)
            e.length = std::max (1, std::min (e.length, total - e.tick));
    }
}

void generateDrumLane (const DrumParams& in, Pattern& pat, int laneIndex, uint32_t salt)
{
    if (laneIndex < 0)
        return;
    ensureLanes (pat, 0);
    if (laneIndex >= (int) pat.lanes.size())
        return;
    DrumParams p = in;
    sanitizeDrumParams (p);
    pat.bars = p.bars;
    pat.sig = (TimeSig) p.sig;
    pat.drumSwing = p.swing;
    const Ctx c = makeCtx (p, p.bars, salt);
    genLane (c, pat, laneIndex);
    sanitizeDrums (pat);
}

void generateDrums (const DrumParams& in, Pattern& pat)
{
    ensureLanes (pat, 0);
    DrumParams p = in;
    sanitizeDrumParams (p);
    pat.bars = p.bars;
    pat.sig = (TimeSig) p.sig;
    pat.drumSwing = p.swing;
    const Ctx c = makeCtx (p, p.bars, 0);
    // order matters: lanes read earlier lanes (kick avoids snare, hats avoid open hats, perc 2 answers perc 1)
    static const int order[] = { L_SNARE, L_CLAP, L_KICK, L_OHAT, L_CHAT, L_PERC1, L_PERC2, L_RIM, L_TOM, L_CRASH, L_RIDE };
    for (int idx : order)
        if (idx < (int) pat.lanes.size() && ! pat.lanes[(size_t) idx].locked)
            genLane (c, pat, idx);
    for (int idx = L_NUM_DEFAULT; idx < (int) pat.lanes.size(); ++idx)
        if (! pat.lanes[(size_t) idx].locked)
            genLane (c, pat, idx);
    sanitizeDrums (pat);
}

void randomizeDrumLane (const DrumParams& in, Pattern& pat, int lane, uint32_t seed)
{
    Rng rng (seed, 31337);
    DrumParams p = in;
    p.density = clamp01 (p.density + (float) rng.between (-0.25, 0.25));
    p.syncopation = clamp01 (p.syncopation + (float) rng.between (-0.3, 0.3));
    p.hatComplexity = clamp01 (p.hatComplexity + (float) rng.between (-0.3, 0.3));
    p.percDensity = clamp01 (p.percDensity + (float) rng.between (-0.2, 0.3));
    p.seed = (uint32_t) (rng.next() & 0xffffffffu);
    generateDrumLane (p, pat, lane, 1);
}

void varyDrums (Pattern& pat, const DrumParams& in, float strength, uint32_t seed)
{
    DrumParams p = in;
    sanitizeDrumParams (p);
    strength = clamp01 (strength);
    Rng rng (seed, 555);
    const int total = pat.totalTicks();
    for (size_t li = 0; li < pat.lanes.size(); ++li)
    {
        auto& lane = pat.lanes[li];
        if (lane.locked)
            continue;
        std::vector<DrumEvent> out;
        for (const auto& e : lane.events)
        {
            DrumEvent n = e;
            const bool anchor = (li == L_KICK && e.tick % pat.ticksPerBar() == 0) || (li == L_SNARE && e.vel >= 100) || (li == L_CLAP && e.vel >= 95);
            if (! anchor && rng.chance (strength * 0.35))
            {
                const int kind = rng.range (0, 2);
                if (kind == 0)
                    continue; // drop
                if (kind == 1)
                {
                    const int nt = e.tick + (rng.chance (0.5) ? 1 : -1) * kStepTicks;
                    if (nt >= 0 && nt < total && ! hasTick (lane, nt))
                        n.tick = nt;
                }
                else
                    n.vel = clampVel (n.vel + rng.range (-18, 18));
            }
            out.push_back (n);
        }
        // a few new hits on quiet lanes (hats, percussion)
        if (li == L_CHAT || li == L_PERC1 || li == L_PERC2 || li == L_RIM)
        {
            const int steps = pat.totalSteps();
            for (int s = 0; s < steps; ++s)
                if (rng.chance (strength * 0.06))
                {
                    const int t = s * kStepTicks;
                    if (std::none_of (out.begin(), out.end(), [&] (const DrumEvent& e) { return e.tick == t; }))
                        out.push_back (makeEv (t, 60 + rng.range (0, 20), 80, 90));
                }
        }
        lane.events = out;
    }
    sanitizeDrums (pat);
}

CoordHints makeCoordHints (const Pattern& pat, float amount)
{
    CoordHints h;
    h.amount = amount;
    const int steps = pat.totalSteps();
    h.accent.assign ((size_t) steps, 0.f);
    h.leaveGap.assign ((size_t) steps, 0);
    for (size_t li = 0; li < pat.lanes.size(); ++li)
    {
        const float w = li == L_KICK ? 1.f : (li == L_SNARE || li == L_CLAP) ? 0.6f : 0.f;
        if (w <= 0.f)
            continue;
        for (const auto& e : pat.lanes[li].events)
        {
            const int s = e.tick / kStepTicks;
            if (s >= 0 && s < steps && e.vel >= 70)
                h.accent[(size_t) s] = std::max (h.accent[(size_t) s], w);
        }
    }
    // fills: many snare/tom hits in the last beat of a bar
    const int S = pat.stepsPerBar();
    for (int b = 0; b < pat.bars; ++b)
    {
        int count = 0;
        for (size_t li : { (size_t) L_SNARE, (size_t) L_TOM })
            if (li < pat.lanes.size())
                for (const auto& e : pat.lanes[li].events)
                    if (e.tick >= (b * S + S - 4) * kStepTicks && e.tick < (b + 1) * S * kStepTicks)
                        ++count;
        if (count >= 3)
            for (int s = S - 4; s < S; ++s)
                h.leaveGap[(size_t) (b * S + s)] = 1;
    }
    return h;
}

void addDrumEvent (DrumLane& lane, const DrumEvent& e)
{
    for (auto& x : lane.events)
        if (x.tick == e.tick)
        {
            x = e;
            return;
        }
    lane.events.push_back (e);
    std::sort (lane.events.begin(), lane.events.end(), [] (const DrumEvent& a, const DrumEvent& b) { return a.tick < b.tick; });
}

bool removeDrumEventAt (DrumLane& lane, int tick)
{
    const auto before = lane.events.size();
    lane.events.erase (std::remove_if (lane.events.begin(), lane.events.end(), [&] (const DrumEvent& e) { return e.tick == tick; }), lane.events.end());
    return lane.events.size() != before;
}
} // namespace mdf
