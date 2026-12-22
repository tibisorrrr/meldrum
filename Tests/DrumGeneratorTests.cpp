#include <set>

#include "PlaybackEngine.h"
#include "Forge.h"
#include "TestUtil.h"

using namespace mdf;

static Pattern freshPattern()
{
    Pattern p;
    p.lanes = makeDefaultLanes (0);
    return p;
}

static bool validGrid (int tick)
{
    // sixteenths/32nds are multiples of 120, triplets are multiples of 160
    return tick % 120 == 0 || tick % 160 == 0;
}

int main()
{
    // 1. mappings
    for (const auto& mp : mappingPresets())
        for (int n : mp.notes)
            CHECK (n >= 0 && n <= 127);
    {
        const auto gm = makeDefaultLanes (0);
        CHECK (gm[L_KICK].note == 36 && gm[L_SNARE].note == 38 && gm[L_CLAP].note == 39 && gm[L_CHAT].note == 42);
        CHECK (gm[L_OHAT].note == 46 && gm[L_RIM].note == 37 && gm[L_CRASH].note == 49 && gm[L_RIDE].note == 51);
        CHECK (gm.size() == (size_t) L_NUM_DEFAULT);
    }
    // 2. every genre x length x signature: valid positions, lengths and no duplicates
    for (int g = 0; g < (int) genrePresets().size(); ++g)
        for (int bars : { 1, 2, 4, 8, 16 })
            for (int sig = 0; sig < 3; ++sig)
            {
                Project pr; pr.pattern.lanes = makeDefaultLanes (0);
                applyGenre (pr, g, false);
                pr.drum.bars = bars; pr.drum.sig = sig; pr.drum.seed = (uint32_t) (g * 7 + bars + sig + 1);
                Pattern pat = pr.pattern;
                generateDrums (pr.drum, pat);
                CHECK (pat.bars == bars);
                CHECK ((int) pat.sig == sig);
                const int total = pat.totalTicks();
                size_t events = 0;
                for (const auto& l : pat.lanes)
                {
                    CHECK (l.note >= 0 && l.note <= 127);
                    std::set<int> ticks;
                    for (const auto& e : l.events)
                    {
                        ++events;
                        CHECK_MSG (e.tick >= 0 && e.tick < total, "tick out of range in " + l.name);
                        CHECK_MSG (validGrid (e.tick), "off-grid tick " + std::to_string (e.tick) + " in " + l.name + " genre " + std::to_string (g));
                        CHECK (e.vel >= 1 && e.vel <= 127 && e.prob >= 1 && e.prob <= 100 && e.length >= 1 && e.tick + e.length <= total);
                        CHECK_MSG (ticks.insert (e.tick).second, "duplicate event in " + l.name);
                    }
                }
                CHECK (events > 0);
                // flattened playback events are all inside the pattern, in order
                const auto pp = flattenPattern (pat, Settings(), 1);
                int last = -1;
                for (const auto& e : pp.events)
                {
                    CHECK (e.tick >= 0 && e.tick < total && e.tick >= last && e.tick + e.length <= total);
                    last = e.tick;
                }
            }
    // 3. determinism
    {
        DrumParams p; p.seed = 4321;
        Pattern a = freshPattern(), b = freshPattern(), c = freshPattern();
        generateDrums (p, a);
        generateDrums (p, b);
        p.seed = 4322;
        generateDrums (p, c);
        bool same = true, differ = false;
        for (size_t i = 0; i < a.lanes.size(); ++i)
        {
            same = same && a.lanes[i].events == b.lanes[i].events;
            differ = differ || ! (a.lanes[i].events == c.lanes[i].events);
        }
        CHECK (same);
        CHECK (differ);
    }
    // 4. lane locking, regenerating a single lane
    {
        DrumParams p; p.seed = 10;
        Pattern a = freshPattern();
        generateDrums (p, a);
        const auto kick = a.lanes[L_KICK].events, hat = a.lanes[L_CHAT].events;
        a.lanes[L_KICK].locked = true;
        p.seed = 11;
        generateDrums (p, a);
        CHECK (a.lanes[L_KICK].events == kick);
        CHECK (! (a.lanes[L_CHAT].events == hat));
        // regenerate only the hat lane: everything else stays
        Pattern b = a;
        generateDrumLane (p, b, L_CHAT, 5);
        for (size_t i = 0; i < a.lanes.size(); ++i)
            if ((int) i != L_CHAT)
                CHECK (a.lanes[i].events == b.lanes[i].events);
        // project level: lock honoured by the actions
        Project pr; pr.pattern.lanes = makeDefaultLanes (0); applyGenre (pr, 0, false);
        generateAll (pr);
        const auto snare = pr.pattern.lanes[L_SNARE].events;
        const auto melody = pr.pattern.melody;
        pr.pattern.lanes[L_SNARE].locked = true;
        pr.pattern.melodyLocked = true;
        newSeed (pr, 99);
        generateAll (pr);
        CHECK (pr.pattern.lanes[L_SNARE].events == snare);
        CHECK (pr.pattern.melody == melody);
        pr.pattern.drumsLocked = true;
        const auto kick2 = pr.pattern.lanes[L_KICK].events;
        newSeed (pr, 100);
        regenerateDrums (pr);
        regenerateLane (pr, L_KICK);
        CHECK (pr.pattern.lanes[L_KICK].events == kick2);
        const auto beforeVar = pr.pattern;
        makeVariation (pr, 5);
        CHECK (pr.pattern.melody == beforeVar.melody);
        CHECK (pr.pattern.lanes[L_KICK].events == beforeVar.lanes[L_KICK].events);
    }
    // 5. mute / solo
    {
        DrumParams p; p.seed = 3;
        Pattern a = freshPattern();
        generateDrums (p, a);
        Settings st;
        auto count = [&] (const Pattern& pat, int note)
        {
            int n = 0;
            for (const auto& e : flattenPattern (pat, st, 1, FlattenWhat::DrumsOnly).events)
                n += e.note == note ? 1 : 0;
            return n;
        };
        CHECK (count (a, a.lanes[L_KICK].note) > 0);
        a.lanes[L_KICK].mute = true;
        CHECK (count (a, a.lanes[L_KICK].note) == 0);
        CHECK (count (a, a.lanes[L_SNARE].note) > 0);
        a.lanes[L_KICK].mute = false;
        a.lanes[L_SNARE].solo = true;
        CHECK (count (a, a.lanes[L_KICK].note) == 0);
        CHECK (count (a, a.lanes[L_SNARE].note) > 0);
        a.lanes[L_SNARE].solo = false;
        a.lanes[L_KICK].enabled = false;
        CHECK (count (a, a.lanes[L_KICK].note) == 0);
    }
    // 6. step probability is deterministic and statistically right, offline == realtime
    {
        int played = 0;
        const int cycles = 2000;
        for (int c = 0; c < cycles; ++c)
        {
            const bool a = eventPlays (7, 123, 480, c, 50);
            const bool b = eventPlays (7, 123, 480, c, 50);
            CHECK (a == b);
            played += a ? 1 : 0;
        }
        CHECK (played > cycles * 0.44 && played < cycles * 0.56);
        CHECK (eventPlays (7, 1, 0, 3, 100));
        CHECK (! eventPlays (7, 1, 0, 3, 0));
    }
    // 7. feels: four on the floor, half-time backbeat, dembow
    {
        DrumParams p; p.feel = 2; p.fill = 0.f; p.seed = 21; p.bars = 4; p.density = 0.1f; p.ghost = 0.f; p.humanize = 0.f;
        Pattern a = freshPattern();
        generateDrums (p, a);
        int kicks = 0;
        for (const auto& e : a.lanes[L_KICK].events)
        {
            CHECK (e.tick % 960 == 0);
            ++kicks;
        }
        CHECK (kicks == 16);
        p.feel = 1; p.snareVar = 0.f; p.backbeatLock = true;
        generateDrums (p, a);
        int backbeat = 0;
        for (const auto& e : a.lanes[L_SNARE].events)
            if (e.vel >= 100)
            {
                CHECK (e.tick % 3840 == 1920);
                ++backbeat;
            }
        CHECK (backbeat == 4);
        p.feel = 4; p.clapWithSnare = true;
        generateDrums (p, a);
        std::set<int> steps;
        for (const auto& e : a.lanes[L_SNARE].events)
            if (e.vel >= 90)
                steps.insert ((e.tick % 3840) / 240);
        CHECK (steps == std::set<int> ({ 3, 6, 11, 14 }));
        // a half-time feel never plays the main snare on beat 2 or 4
        p.feel = 1;
        generateDrums (p, a);
        for (const auto& e : a.lanes[L_SNARE].events)
            if (e.vel >= 100)
                CHECK ((e.tick % 3840) != 960 && (e.tick % 3840) != 2880);
    }
    // 8. hi-hat divisions, triplets, rolls
    {
        DrumParams p; p.fill = 0.f; p.roll = 0.f; p.tripletProb = 0.f; p.hatDiv = 0; p.seed = 5; p.bars = 4; p.humanize = 0.f; p.hatComplexity = 0.f; p.density = 1.f;
        Pattern a = freshPattern();
        generateDrums (p, a);
        for (const auto& e : a.lanes[L_CHAT].events)
            CHECK (e.tick % 480 == 0);
        p.hatDiv = 1;
        generateDrums (p, a);
        for (const auto& e : a.lanes[L_CHAT].events)
            CHECK (e.tick % 240 == 0);
        // triplets: exact 1/3 beat spacing, not a sixteenth grid approximation
        p.tripletProb = 1.f; p.hatComplexity = 1.f;
        generateDrums (p, a);
        int tripletHits = 0;
        for (const auto& e : a.lanes[L_CHAT].events)
            if (e.tick % 240 != 0)
            {
                CHECK (e.tick % 160 == 0);
                ++tripletHits;
            }
        CHECK (tripletHits > 0);
        // rolls at the end of every bar use 32nd notes or sixteenth triplets
        p.tripletProb = 0.f; p.roll = 1.f; p.rollPlacement = 0; p.rollLength = 1; p.hatDiv = 1;
        generateDrums (p, a);
        int rollHits = 0;
        for (const auto& e : a.lanes[L_CHAT].events)
            if (e.tick % 240 == 120)
            {
                ++rollHits;
                CHECK ((e.tick % 3840) >= 2880);
            }
        CHECK (rollHits >= 4 * 4);
        // roll shape: crescendo gets louder
        p.rollShape = 1;
        generateDrums (p, a);
        std::vector<int> v;
        for (const auto& e : a.lanes[L_CHAT].events)
            if (e.tick >= 2880 && e.tick < 3840)
                v.push_back (e.vel);
        CHECK (v.size() >= 8 && v.back() > v.front());
        // every event unique per tick
        std::set<int> t;
        for (const auto& e : a.lanes[L_CHAT].events)
            CHECK (t.insert (e.tick).second);
    }
    // 9. fills: placement, preserved length, material in the fill region
    {
        DrumParams p; p.fill = 1.f; p.fillPosition = 3; p.fillStyle = 0; p.seed = 8; p.bars = 4; p.roll = 0.f;
        Pattern a = freshPattern();
        generateDrums (p, a);
        CHECK (a.totalTicks() == 4 * 3840);
        const int regionStart = 4 * 3840 - 1920;
        int snareInRegion = 0;
        for (const auto& e : a.lanes[L_SNARE].events)
            if (e.tick >= regionStart)
                ++snareInRegion;
        CHECK (snareInRegion >= 6);
        for (const auto& e : a.lanes[L_CHAT].events)
            CHECK (e.tick < regionStart);
        const auto regions = planFills (p, 4);
        CHECK (regions.size() == 1 && regions[0].startStep == 56 && regions[0].endStep == 64);
        p.fillPosition = 2;
        CHECK (planFills (p, 4)[0].startStep == 60);
        p.fillPosition = 1;
        CHECK (planFills (p, 8).size() == 2);
        p.fillPosition = 0;
        CHECK (planFills (p, 4).size() == 4);
        p.fillPosition = 4; p.fillUserStep = 10;
        CHECK (planFills (p, 4)[0].startStep == 3 * 16 + 10);
        p.fill = 0.f;
        CHECK (planFills (p, 4).empty());
        for (int style = 0; style < 5; ++style)
            for (int pos = 0; pos < 5; ++pos)
            {
                DrumParams q; q.fill = 1.f; q.fillStyle = style; q.fillPosition = pos; q.seed = 1; q.bars = 2;
                Pattern b = freshPattern();
                generateDrums (q, b);
                CHECK (b.totalTicks() == 2 * 3840);
                for (const auto& l : b.lanes)
                    for (const auto& e : l.events)
                        CHECK (e.tick >= 0 && e.tick < b.totalTicks() && e.tick + e.length <= b.totalTicks());
            }
        // tom fill puts hits on the tom lane
        DrumParams q; q.fill = 1.f; q.fillStyle = 1; q.fillPosition = 2; q.seed = 3; q.bars = 2;
        Pattern c = freshPattern();
        generateDrums (q, c);
        CHECK (! c.lanes[L_TOM].events.empty());
    }
    // 10. controls really change the output
    {
        auto count = [&] (DrumParams p, int lane)
        {
            size_t n = 0;
            for (uint32_t s = 1; s <= 10; ++s)
            {
                p.seed = s;
                Pattern a = freshPattern();
                generateDrums (p, a);
                n += a.lanes[(size_t) lane].events.size();
            }
            return n;
        };
        DrumParams base; base.fill = 0.f; base.roll = 0.f;
        DrumParams hi = base, lo = base;
        hi.density = 1.f; lo.density = 0.f;
        CHECK (count (hi, L_KICK) > count (lo, L_KICK));
        hi = base; lo = base; hi.ghost = 1.f; lo.ghost = 0.f;
        CHECK (count (hi, L_SNARE) > count (lo, L_SNARE));
        hi = base; lo = base; hi.openHat = 1.f; lo.openHat = 0.f;
        CHECK (count (hi, L_OHAT) > count (lo, L_OHAT));
        hi = base; lo = base; hi.percDensity = 1.f; lo.percDensity = 0.f;
        CHECK (count (hi, L_PERC1) > count (lo, L_PERC1));
        lo.percussion = false; hi.percussion = false;
        CHECK (count (hi, L_PERC1) == 0 && count (hi, L_PERC2) == 0);
        hi = base; lo = base; hi.hatDiv = 2; lo.hatDiv = 0; hi.hatComplexity = 1.f; lo.hatComplexity = 1.f;
        CHECK (count (hi, L_CHAT) > count (lo, L_CHAT));
        // lanes follow different rhythms
        DrumParams p; p.seed = 2;
        Pattern a = freshPattern();
        generateDrums (p, a);
        CHECK (! (a.lanes[L_KICK].events == a.lanes[L_SNARE].events));
        CHECK (a.lanes[L_KICK].events.size() < a.lanes[L_CHAT].events.size());
        // clap with snare off: clap and snare backbeats never share a bar
        DrumParams q; q.clapWithSnare = false; q.fill = 0.f; q.ghost = 0.f; q.seed = 4; q.feel = 0;
        generateDrums (q, a);
        for (const auto& s : a.lanes[L_SNARE].events)
            for (const auto& c : a.lanes[L_CLAP].events)
                CHECK (! (s.vel >= 90 && c.tick == s.tick));
    }
    // 11. swing and humanize
    {
        Pattern a = freshPattern();
        a.bars = 1;
        DrumEvent e; e.tick = 240; e.vel = 100;
        a.lanes[L_KICK].events.push_back (e);
        e.tick = 480;
        a.lanes[L_KICK].events.push_back (e);
        e.tick = 320;
        a.lanes[L_KICK].events.push_back (e);
        a.drumSwing = 0.5f;
        auto pp = flattenPattern (a, Settings(), 1);
        std::set<int> ticks;
        for (const auto& x : pp.events) ticks.insert (x.tick);
        CHECK (ticks.count (300) == 1 && ticks.count (480) == 1 && ticks.count (320) == 1 && ticks.count (240) == 0);
        a.drumSwing = 0.f;
        DrumParams p; p.humanize = 0.f; p.seed = 6;
        Pattern b = freshPattern();
        generateDrums (p, b);
        for (const auto& l : b.lanes) for (const auto& ev : l.events) CHECK (ev.offset == 0);
        p.humanize = 1.f;
        generateDrums (p, b);
        int nz = 0;
        for (const auto& l : b.lanes) for (const auto& ev : l.events) { nz += ev.offset != 0; CHECK (ev.offset >= -120 && ev.offset <= 120); }
        CHECK (nz > 0);
    }
    // 12. editing helpers
    {
        Pattern a = freshPattern();
        a.bars = 2;
        DrumEvent e; e.tick = 0; e.vel = 100;
        addDrumEvent (a.lanes[L_KICK], e);
        e.tick = 480;
        addDrumEvent (a.lanes[L_KICK], e);
        e.vel = 50;
        addDrumEvent (a.lanes[L_KICK], e);
        CHECK (a.lanes[L_KICK].events.size() == 2 && a.lanes[L_KICK].events[1].vel == 50);
        CHECK (removeDrumEventAt (a.lanes[L_KICK], 480) && ! removeDrumEventAt (a.lanes[L_KICK], 480));
        shiftLane (a, L_KICK, -1);
        CHECK (a.lanes[L_KICK].events[0].tick == 2 * 3840 - 240);
        shiftLane (a, L_KICK, 1);
        CHECK (a.lanes[L_KICK].events[0].tick == 0);
        duplicateBar (a, 0);
        CHECK (a.lanes[L_KICK].events.size() == 2 && a.lanes[L_KICK].events[1].tick == 3840);
        CHECK (addCustomLane (a, "Cowbell", 56) && a.lanes.back().custom);
        CHECK (removeLane (a, (int) a.lanes.size() - 1));
        CHECK (! removeLane (a, L_KICK));
        while (addCustomLane (a, "x", 1)) {}
        CHECK ((int) a.lanes.size() == kMaxLanes);
        clearLane (a, L_KICK);
        CHECK (a.lanes[L_KICK].events.empty());
        // custom lanes generate music too
        addCustomLane (a, "Shaker", 70);
        DrumParams p; p.seed = 3; p.percDensity = 1.f; p.bars = 2;
        generateDrums (p, a);
        CHECK (! a.lanes.back().events.empty());
    }
    // 13. variation keeps the groove recognisable
    {
        DrumParams p; p.seed = 12;
        Pattern a = freshPattern();
        generateDrums (p, a);
        Pattern b = a;
        varyDrums (b, p, 0.3f, 99);
        size_t same = 0, total = 0;
        for (size_t i = 0; i < a.lanes.size(); ++i)
            for (const auto& e : a.lanes[i].events)
            {
                ++total;
                same += std::find (b.lanes[i].events.begin(), b.lanes[i].events.end(), e) != b.lanes[i].events.end() ? 1 : 0;
            }
        CHECK ((double) same / (double) total > 0.5);
        CHECK (! (a.lanes[L_CHAT].events == b.lanes[L_CHAT].events));
        // downbeat kick survives
        CHECK (! b.lanes[L_KICK].events.empty() && b.lanes[L_KICK].events.front().tick == 0);
    }
    // 14. coordination hints
    {
        Project pr; pr.pattern.lanes = makeDefaultLanes (0);
        applyGenre (pr, 0, false);
        pr.drum.fill = 1.f; pr.drum.fillPosition = 2; pr.coordination = 1.f;
        generateAll (pr);
        const auto h = makeCoordHints (pr.pattern, 1.f);
        CHECK (h.accent.size() == (size_t) pr.pattern.totalSteps());
        CHECK (h.accent[0] > 0.9f);
        const int last = pr.pattern.totalSteps() - 1;
        CHECK (h.leaveGap[(size_t) last] == 1);
        std::string why;
        for (const auto& n : pr.pattern.melody)
            CHECK (n.tick + n.length <= pr.pattern.totalTicks());
    }
    return finishTests ("DrumGeneratorTests");
}
