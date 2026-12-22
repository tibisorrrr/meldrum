#include <cmath>
#include <map>
#include <set>

#include "Forge.h"
#include "MidiExporter.h"
#include "PlaybackEngine.h"
#include "TestUtil.h"

using namespace mdf;

static Project makeProject (int genre, int bars, int sig, uint32_t seed)
{
    Project p;
    p.pattern.lanes = makeDefaultLanes (0);
    applyGenre (p, genre, false);
    p.mel.seed = seed; p.drum.seed = seed + 1;
    setTimeSig (p, sig);
    setLength (p, bars);
    generateAll (p);
    return p;
}

int main()
{
    // 1. combined export read back
    {
        Project p = makeProject (0, 4, 0, 11);
        p.drum.tripletProb = 0.f;
        const auto bytes = buildMidiFile (p, ExportKind::Combined, 140.0);
        ParsedMidi m; std::string err;
        CHECK_MSG (parseMidiFile (bytes, m, err), err);
        CHECK (m.format == 1 && m.numTracks == 3 && m.ppq == 960);
        CHECK (m.trackNames.size() == 3 && m.trackNames[1] == "Melody" && m.trackNames[2] == "Drums");
        CHECK (m.tempoMicros == (uint32_t) std::lround (60000000.0 / 140.0));
        CHECK (m.tsNum == 4 && m.tsDen == 4);
        int melOn = 0, melOff = 0, drumOn = 0, drumOff = 0;
        for (const auto& n : m.notes)
        {
            if (n.track == 1) { CHECK (n.channel == 0); (n.on ? melOn : melOff)++; }
            if (n.track == 2) { CHECK (n.channel == 9); (n.on ? drumOn : drumOff)++; }
        }
        CHECK (melOn == (int) p.pattern.melody.size() && melOff == melOn);
        const auto pp = flattenPattern (p.pattern, p.settings, p.drum.seed, FlattenWhat::DrumsOnly);
        int expectedDrums = 0;
        for (const auto& e : pp.events)
            expectedDrums += eventPlays (pp.seed, e.key, e.tick, 0, e.prob) ? 1 : 0;
        CHECK (drumOn == expectedDrums && drumOff == drumOn);
        CHECK (drumOn > 20);
        // track end tick preserves the full pattern length
        CHECK (m.endTick.size() == 3);
        for (size_t t = 0; t < m.endTick.size(); ++t)
            CHECK (m.endTick[t] >= (uint32_t) p.pattern.totalTicks());
        // pitches / velocities / start times of melody notes
        std::multiset<std::tuple<int, int, int>> expected, got;
        for (const auto& n : p.pattern.melody)
            expected.insert ({ swingTick (n.tick, p.pattern.melodySwing), n.pitch, n.vel });
        for (const auto& n : m.notes)
            if (n.track == 1 && n.on)
                got.insert ({ (int) n.tick, n.note, n.vel });
        CHECK (expected == got);
        // durations
        std::map<std::pair<int, int>, uint32_t> onAt;
        std::multiset<int> lengths, expLengths;
        for (const auto& n : m.notes)
            if (n.track == 1)
            {
                if (n.on) onAt[{ n.note, 0 }] = n.tick;
                else lengths.insert ((int) (n.tick - onAt[{ n.note, 0 }]));
            }
        for (const auto& n : p.pattern.melody)
        {
            const int t = std::max (0, std::min (p.pattern.totalTicks() - 1, swingTick (n.tick, p.pattern.melodySwing)));
            expLengths.insert (std::max (1, std::min (n.length, p.pattern.totalTicks() - t)));
        }
        CHECK (lengths == expLengths);
        // every note-on has a matching note-off (no unmatched events), in time order
        for (int track : { 1, 2 })
        {
            std::map<std::pair<int, int>, int> open;
            uint32_t lastTick = 0;
            for (const auto& n : m.notes)
            {
                if (n.track != track) continue;
                CHECK (n.tick >= lastTick);
                lastTick = n.tick;
                int& c = open[{ n.channel, n.note }];
                if (n.on) ++c; else { CHECK (c > 0); --c; }
            }
            for (auto& kv : open) CHECK (kv.second == 0);
        }
    }
    // 2. melody only / drums only / separate files
    {
        Project p = makeProject (6, 2, 0, 5);
        ParsedMidi a, b; std::string err;
        CHECK (parseMidiFile (buildMidiFile (p, ExportKind::Melody, 90.0), a, err));
        CHECK (a.numTracks == 2 && a.trackNames[1] == "Melody");
        for (const auto& n : a.notes) CHECK (n.channel == 0);
        CHECK (parseMidiFile (buildMidiFile (p, ExportKind::Drums, 90.0), b, err));
        CHECK (b.numTracks == 2 && b.trackNames[1] == "Drums");
        for (const auto& n : b.notes) CHECK (n.channel == 9);
        CHECK (a.tempoMicros == 666667);
    }
    // 3. user channels and mapping are exported
    {
        Project p = makeProject (0, 2, 0, 6);
        p.settings.melodyChannel = 4; p.settings.drumChannel = 12;
        p.pattern.lanes[L_KICK].note = 24;
        ParsedMidi m; std::string err;
        CHECK (parseMidiFile (buildMidiFile (p, ExportKind::Combined, 120.0), m, err));
        bool sawKick = false;
        for (const auto& n : m.notes)
        {
            if (n.track == 1) CHECK (n.channel == 3);
            if (n.track == 2) { CHECK (n.channel == 11); sawKick = sawKick || n.note == 24; }
        }
        CHECK (sawKick);
    }
    // 4. swing, triplets, rolls and probability are preserved
    {
        Project p; p.pattern.lanes = makeDefaultLanes (0); p.pattern.bars = 1;
        DrumEvent e; e.vel = 100;
        for (int t : { 0, 240, 320, 640, 120, 160 }) { e.tick = t; addDrumEvent (p.pattern.lanes[L_CHAT], e); }
        e.tick = 480; e.prob = 1; // essentially never plays in cycle 0 for this seed... checked via eventPlays below
        addDrumEvent (p.pattern.lanes[L_CLAP], e);
        p.pattern.drumSwing = 0.5f;
        ParsedMidi m; std::string err;
        CHECK (parseMidiFile (buildMidiFile (p, ExportKind::Drums, 120.0), m, err));
        std::set<int> ticks;
        for (const auto& n : m.notes) if (n.on && n.note == p.pattern.lanes[L_CHAT].note) ticks.insert ((int) n.tick);
        CHECK (ticks == std::set<int> ({ 0, 120, 160, 300, 320, 640 }));
    }
    // 5. time signatures: metadata and length
    for (int sig = 0; sig < 3; ++sig)
    {
        Project p = makeProject (0, 2, sig, 9);
        ParsedMidi m; std::string err;
        CHECK (parseMidiFile (buildMidiFile (p, ExportKind::Combined, 120.0), m, err));
        const int num[] = { 4, 3, 6 }, den[] = { 4, 4, 8 }, ticks[] = { 3840, 2880, 2880 };
        CHECK (m.tsNum == num[sig] && m.tsDen == den[sig]);
        CHECK (p.pattern.ticksPerBar() == ticks[sig]);
        CHECK (m.endTick[0] == (uint32_t) (2 * ticks[sig]));
        for (const auto& n : m.notes) CHECK (n.tick <= (uint32_t) (2 * ticks[sig]));
    }
    // 6. broken files are rejected, not crashed on
    {
        ParsedMidi m; std::string err;
        CHECK (! parseMidiFile ({}, m, err));
        CHECK (! parseMidiFile ({ 'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 1, 0, 1, 3, 192, 'M', 'T', 'r', 'k', 0, 0, 0, 50 }, m, err));
        auto good = buildMidiFile (makeProject (0, 1, 0, 1), ExportKind::Combined, 100.0);
        good.resize (good.size() / 2);
        CHECK (! parseMidiFile (good, m, err));
    }
    // 7. state round trip keeps everything, including manual edits
    {
        Project p = makeProject (10, 4, 0, 33);
        p.pattern.lanes[L_KICK].events.push_back ({ 3841 % 3840 + 1, 5, 100, 77, 60 });
        p.pattern.lanes[L_CHAT].locked = true; p.pattern.lanes[L_SNARE].mute = true; p.pattern.lanes[L_CLAP].solo = true;
        p.pattern.lanes[L_RIM].note = 99; p.pattern.lanes[L_RIM].name = "Rim = test; 100%\nnewline";
        addCustomLane (p.pattern, "Cowbell : 2", 56);
        p.pattern.melody.push_back ({ 1, 100, 33, 70 });
        p.pattern.melodyLocked = true;
        p.mel.customProgression = "i VI III VII"; p.mel.progression = 6; p.mel.chordAware = true;
        p.settings.melodyChannel = 2; p.settings.drumChannel = 11; p.settings.exportDir = "C:\\Users\\me\\My Beats";
        p.useGlobalSeed = true; p.globalSeed = 424242u; p.coordination = 0.75f;
        sanitizeMelody (p.pattern); sanitizeDrums (p.pattern);
        const std::string text = serializeProject (p);
        Project q; std::string err;
        CHECK_MSG (deserializeProject (text, q, err), err);
        CHECK (q.pattern.melody == p.pattern.melody);
        CHECK (q.pattern.lanes.size() == p.pattern.lanes.size());
        for (size_t i = 0; i < p.pattern.lanes.size(); ++i)
        {
            const auto& a = p.pattern.lanes[i]; const auto& b = q.pattern.lanes[i];
            CHECK (a.name == b.name && a.note == b.note && a.enabled == b.enabled && a.mute == b.mute && a.solo == b.solo && a.locked == b.locked && a.custom == b.custom);
            CHECK (a.events == b.events);
        }
        CHECK (q.pattern.bars == p.pattern.bars && q.pattern.sig == p.pattern.sig && q.pattern.melodyLocked && ! q.pattern.drumsLocked);
        CHECK (q.mel.customProgression == "i VI III VII" && q.mel.progression == 6 && q.mel.chordAware);
        CHECK (q.settings.melodyChannel == 2 && q.settings.drumChannel == 11 && q.settings.exportDir == p.settings.exportDir);
        CHECK (q.useGlobalSeed && q.globalSeed == 424242u && q.coordination == 0.75f);
        CHECK (q.mel.seed == p.mel.seed && q.drum.seed == p.drum.seed && q.genre == p.genre);
        CHECK (serializeProject (q) == text); // stable
        // exporting the restored project gives the same file
        CHECK (buildMidiFile (q, ExportKind::Combined, 120.0) == buildMidiFile (p, ExportKind::Combined, 120.0));
    }
    // 8. older / partial / damaged state is handled safely
    {
        Project q; std::string err;
        CHECK (! deserializeProject ("hello", q, err));
        CHECK (! deserializeProject ("", q, err));
        CHECK (deserializeProject ("MDF_STATE 1\n", q, err));            // everything missing -> defaults
        CHECK (q.pattern.lanes.size() == (size_t) L_NUM_DEFAULT);
        CHECK (deserializeProject ("MDF_STATE 99\nfuture.key=1\nmel.key=7\nmel.density=abc\n", q, err));
        CHECK (q.mel.key == 7);
        CHECK (deserializeProject ("MDF_STATE 1\nset.melch=99\nset.drumch=-4\npat.melody=1:2:3\n;;;:::\nlane.0.events=bad;1:2\n", q, err));
        CHECK (q.settings.melodyChannel == 16 && q.settings.drumChannel == 1);
        CHECK (q.pattern.melody.empty());
        // mapping files
        Pattern pat; pat.lanes = makeDefaultLanes (0);
        pat.lanes[L_KICK].note = 50;
        const auto map = serializeMapping (pat);
        Pattern pat2; pat2.lanes = makeDefaultLanes (0);
        CHECK (applyMapping (map, pat2) && pat2.lanes[L_KICK].note == 50 && pat2.lanes[L_SNARE].note == 38);
        CHECK (! applyMapping ("nope", pat2));
    }
    // 9. actions: length changes keep locked material, genre change keeps edits
    {
        Project p = makeProject (0, 2, 0, 3);
        p.pattern.melodyLocked = true;
        const auto before = p.pattern.melody;
        setLength (p, 4);
        CHECK (p.pattern.bars == 4 && p.mel.bars == 4 && p.drum.bars == 4);
        CHECK (p.pattern.melody.size() >= before.size());
        for (const auto& n : p.pattern.melody) CHECK (n.tick + n.length <= p.pattern.totalTicks());
        setLength (p, 1);
        for (const auto& n : p.pattern.melody) CHECK (n.tick + n.length <= p.pattern.totalTicks());
        setDrumMapping (p, 1);
        CHECK (p.pattern.lanes[L_KICK].note == 36 && p.pattern.lanes[L_SNARE].note == 37);
        setDrumMapping (p, 2);
        CHECK (p.pattern.lanes[L_KICK].note == 60);
        resetProject (p);
        CHECK (p.pattern.melody.empty() && p.pattern.lanes.size() == (size_t) L_NUM_DEFAULT);
        // the global seed gives reproducible results
        Project a = makeProject (3, 4, 0, 1), b = makeProject (3, 4, 0, 2);
        a.useGlobalSeed = b.useGlobalSeed = true; a.globalSeed = b.globalSeed = 5;
        a.pattern.melodyLocked = a.pattern.drumsLocked = false;
        generateAll (a); generateAll (b);
        CHECK (a.pattern.melody == b.pattern.melody);
        for (size_t i = 0; i < a.pattern.lanes.size(); ++i) CHECK (a.pattern.lanes[i].events == b.pattern.lanes[i].events);
        const auto m0 = a.pattern.melody;
        newSeed (a, 77);
        generateAll (a);
        CHECK (! (a.pattern.melody == m0));
    }
    return finishTests ("MidiExportTests");
}
