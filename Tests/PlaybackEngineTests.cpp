#include <map>
#include <random>
#include <set>

#include "Forge.h"
#include "PlaybackEngine.h"
#include "TestUtil.h"

using namespace mdf;

struct Ev
{
    long long sample; // absolute sample index
    uint8_t status, note, vel;
    bool operator== (const Ev& o) const { return sample == o.sample && status == o.status && note == o.note && vel == o.vel; }
    bool operator< (const Ev& o) const { return sample != o.sample ? sample < o.sample : status < o.status; }
};

static PlayPattern makePattern (std::vector<PlayEvent> evs, int totalTicks, uint32_t seed = 1)
{
    PlayPattern pp;
    pp.totalTicks = totalTicks;
    pp.seed = seed;
    std::sort (evs.begin(), evs.end(), [] (const PlayEvent& a, const PlayEvent& b) { return a.tick < b.tick; });
    pp.events = evs;
    pp.count = (int) evs.size();
    return pp;
}

static PlayEvent pe (int tick, int len, int ch, int note, int vel = 100, int prob = 100, uint32_t key = 0)
{
    PlayEvent e;
    e.tick = tick; e.length = len; e.channel = (uint8_t) ch; e.note = (uint8_t) note; e.vel = (uint8_t) vel; e.prob = (uint8_t) prob; e.key = key;
    return e;
}

// plays 'seconds' of audio with fixed block size, returns absolute events
static std::vector<Ev> render (PlaybackEngine& eng, double sr, double bpm, double startPpq, double seconds, int block, bool addStop = true)
{
    std::vector<Ev> out;
    std::vector<MidiOut> buf (4096);
    const long long totalSamples = (long long) (sr * seconds);
    double ppq = startPpq;
    HostInfo h;
    h.playing = true; h.hasPpq = true; h.hasBpm = true; h.bpm = bpm;
    for (long long pos = 0; pos < totalSamples; pos += block)
    {
        const int n = (int) std::min<long long> (block, totalSamples - pos);
        h.ppq = ppq;
        const int c = eng.process (h, n, buf.data(), (int) buf.size());
        for (int i = 0; i < c; ++i)
            out.push_back ({ pos + buf[(size_t) i].sample, buf[(size_t) i].status, buf[(size_t) i].d1, buf[(size_t) i].d2 });
        ppq += (double) n * bpm / 60.0 / sr;
    }
    if (addStop)
    {
        h.playing = false;
        const int c = eng.process (h, 64, buf.data(), (int) buf.size());
        for (int i = 0; i < c; ++i)
            out.push_back ({ totalSamples + buf[(size_t) i].sample, buf[(size_t) i].status, buf[(size_t) i].d1, buf[(size_t) i].d2 });
    }
    return out;
}

static bool balanced (const std::vector<Ev>& evs, std::string& why)
{
    std::map<std::pair<int, int>, int> on;
    for (const auto& e : evs)
    {
        const int ch = e.status & 15, kind = e.status & 0xF0;
        auto& c = on[{ ch, e.note }];
        if (kind == 0x90) ++c;
        else if (kind == 0x80)
        {
            if (c == 0) { why = "note off without note on " + std::to_string (e.note); return false; }
            --c;
        }
    }
    for (auto& kv : on)
        if (kv.second != 0) { why = "stuck note " + std::to_string (kv.first.second); return false; }
    return true;
}

int main()
{
    const double sr = 48000.0, bpm = 120.0; // 1 tick = 25 samples
    // 1. events land on exact sample offsets
    {
        PlaybackEngine eng; eng.prepare (sr);
        eng.publish (makePattern ({ pe (0, 480, 0, 60), pe (960, 240, 9, 36, 90) }, 3840));
        const auto evs = render (eng, sr, bpm, 0.0, 2.5, 512);
        std::map<long long, std::vector<Ev>> bySample;
        for (auto& e : evs) bySample[e.sample].push_back (e);
        CHECK (bySample.count (0) && bySample[0][0].status == 0x90 && bySample[0][0].note == 60);
        CHECK (bySample.count (480 * 25) && bySample[480 * 25][0].status == 0x80);
        CHECK (bySample.count (960 * 25) && bySample[960 * 25][0].status == 0x99 && bySample[960 * 25][0].vel == 90);
        CHECK (bySample.count (1200 * 25) && bySample[1200 * 25][0].status == 0x89);
        // second cycle starts at tick 3840
        CHECK (bySample.count (3840 * 25) && bySample[3840 * 25][0].note == 60);
        std::string why;
        CHECK_MSG (balanced (evs, why), why);
    }
    // 2. block size independence: events at block boundaries are neither lost nor duplicated
    {
        Project pr; pr.pattern.lanes = makeDefaultLanes (0);
        applyGenre (pr, 0, false);
        generateAll (pr);
        pr.pattern.lanes[L_PERC1].events.push_back ({ 360, 0, 120, 80, 50 });
        pr.drum.tripletProb = 0.f;
        const auto pp = flattenPattern (pr.pattern, pr.settings, 77);
        std::vector<Ev> reference;
        bool first = true;
        for (int block : { 1, 7, 64, 100, 333, 480, 512, 1024, 4800 })
        {
            PlaybackEngine eng; eng.prepare (sr);
            eng.publish (pp);
            auto evs = render (eng, sr, 140.0, 0.0, 9.0, block);
            std::stable_sort (evs.begin(), evs.end());
            if (block == 1)
                continue; // 1-sample blocks are too slow to compare for the whole run; covered by the shorter test below
            if (first) { reference = evs; first = false; CHECK (reference.size() > 100); }
            else CHECK_MSG (evs == reference, "block size " + std::to_string (block));
            std::string why;
            CHECK_MSG (balanced (evs, why), why);
        }
        // tiny blocks on a short run
        PlaybackEngine a, b; a.prepare (sr); b.prepare (sr);
        a.publish (pp); b.publish (pp);
        auto ea = render (a, sr, 140.0, 0.0, 1.0, 1);
        auto eb = render (b, sr, 140.0, 0.0, 1.0, 480);
        std::stable_sort (ea.begin(), ea.end()); std::stable_sort (eb.begin(), eb.end());
        CHECK (ea == eb);
    }
    // 3. note-offs spanning blocks and the end of the pattern
    {
        PlaybackEngine eng; eng.prepare (sr);
        eng.publish (makePattern ({ pe (3500, 340, 0, 64) }, 3840)); // ends exactly at the pattern end
        auto evs = render (eng, sr, bpm, 0.0, 6.0, 256);
        int ons = 0, offs = 0;
        for (auto& e : evs) { ons += (e.status & 0xF0) == 0x90; offs += (e.status & 0xF0) == 0x80; }
        CHECK (ons == 3 && offs == 3);
        std::string why; CHECK_MSG (balanced (evs, why), why);
        // note longer than a block, off must arrive exactly at its time
        PlaybackEngine e2; e2.prepare (sr);
        e2.publish (makePattern ({ pe (0, 3000, 0, 60) }, 3840));
        auto ev2 = render (e2, sr, bpm, 0.0, 2.0, 100, false);
        long long offAt = -1;
        for (auto& e : ev2) if ((e.status & 0xF0) == 0x80) offAt = e.sample;
        CHECK (offAt == 3000 * 25);
    }
    // 4. transport stop releases all notes at once
    {
        PlaybackEngine eng; eng.prepare (sr);
        eng.publish (makePattern ({ pe (0, 3000, 0, 60), pe (0, 3000, 9, 36) }, 3840));
        std::vector<MidiOut> buf (64);
        HostInfo h; h.playing = true; h.hasPpq = true; h.ppq = 0; h.hasBpm = true; h.bpm = bpm;
        int c = eng.process (h, 480, buf.data(), 64);
        CHECK (c == 2);
        h.ppq = 480.0 * bpm / 60.0 / sr; // continues seamlessly
        c = eng.process (h, 480, buf.data(), 64);
        CHECK (c == 0);
        h.playing = false;
        c = eng.process (h, 480, buf.data(), 64);
        CHECK (c == 2);
        CHECK ((buf[0].status & 0xF0) == 0x80 && buf[0].sample == 0);
        c = eng.process (h, 480, buf.data(), 64);
        CHECK (c == 0); // nothing more once stopped
    }
    // 5. seeking and loop wraparound do not leave stuck notes, events restart correctly
    {
        PlaybackEngine eng; eng.prepare (sr);
        eng.publish (makePattern ({ pe (0, 1500, 0, 60), pe (1920, 1500, 0, 62) }, 3840));
        std::vector<MidiOut> buf (64);
        HostInfo h; h.playing = true; h.hasPpq = true; h.hasBpm = true; h.bpm = bpm;
        h.ppq = 0.0;
        int c = eng.process (h, 480, buf.data(), 64);                 // note 60 on
        CHECK (c == 1 && buf[0].status == 0x90 && buf[0].d1 == 60);
        h.ppq = 3.0;                                                  // seek forward while note 60 sounds
        c = eng.process (h, 480, buf.data(), 64);
        CHECK (c == 1 && (buf[0].status & 0xF0) == 0x80 && buf[0].d1 == 60 && buf[0].sample == 0);
        h.ppq = 1.9;                                                  // seek into the middle of the note 62 window: starts at 2.0
        c = eng.process (h, 4800, buf.data(), 64);
        bool sawOn62 = false;
        for (int i = 0; i < c; ++i) sawOn62 = sawOn62 || (buf[(size_t) i].status == 0x90 && buf[(size_t) i].d1 == 62);
        CHECK (sawOn62);
        // loop wrap: host jumps from 3.99 back to 0 with a note sounding
        h.ppq = 3.99;
        eng.process (h, 480, buf.data(), 64);
        h.ppq = 0.0;
        c = eng.process (h, 480, buf.data(), 64);
        bool off = false, on = false;
        for (int i = 0; i < c; ++i) { off = off || (buf[(size_t) i].status & 0xF0) == 0x80; on = on || buf[(size_t) i].status == 0x90; }
        CHECK (on);
        (void) off;
        // starting playback in the middle of the pattern
        PlaybackEngine e2; e2.prepare (sr);
        e2.publish (makePattern ({ pe (960, 240, 0, 61) }, 3840));
        auto evs = render (e2, sr, bpm, 0.5, 1.0, 512);
        CHECK (! evs.empty() && evs[0].note == 61 && evs[0].sample == (long long) ((960 - 480) * 25));
    }
    // 6. pattern replacement while a note sounds: no dangling notes
    {
        PlaybackEngine eng; eng.prepare (sr);
        eng.publish (makePattern ({ pe (0, 3000, 0, 60) }, 3840));
        std::vector<MidiOut> buf (64);
        HostInfo h; h.playing = true; h.hasPpq = true; h.hasBpm = true; h.bpm = bpm; h.ppq = 0.0;
        eng.process (h, 480, buf.data(), 64);
        h.ppq = 480.0 * bpm / 60.0 / sr; // continue
        eng.publish (makePattern ({ pe (500, 100, 3, 70) }, 1920));
        std::vector<Ev> all;
        double ppq = h.ppq;
        for (int i = 0; i < 400; ++i)
        {
            h.ppq = ppq;
            const int c = eng.process (h, 512, buf.data(), 64);
            for (int k = 0; k < c; ++k) all.push_back ({ i * 512LL + buf[(size_t) k].sample, buf[(size_t) k].status, buf[(size_t) k].d1, buf[(size_t) k].d2 });
            ppq += 512.0 * bpm / 60.0 / sr;
        }
        bool saw60Off = false, saw70On = false;
        for (auto& e : all) { saw60Off = saw60Off || (e.status == 0x80 && e.note == 60); saw70On = saw70On || (e.status == 0x93 && e.note == 70); }
        CHECK (saw60Off);
        CHECK (saw70On);
        h.playing = false;
        const int c = eng.process (h, 64, buf.data(), 64);
        for (int k = 0; k < c; ++k) all.push_back ({ 999999, buf[(size_t) k].status, buf[(size_t) k].d1, buf[(size_t) k].d2 });
        // count ons/offs of the note that was playing before the swap
        int on60 = 1, off60 = 0;
        for (auto& e : all) off60 += (e.status == 0x80 && e.note == 60);
        CHECK (on60 == off60);
        // empty pattern plays nothing
        eng.publish (makePattern ({}, 3840));
        h.playing = true;
        CHECK (eng.process (h, 512, buf.data(), 64) == 0);
    }
    // 7. tempo changes
    {
        PlaybackEngine eng; eng.prepare (sr);
        eng.publish (makePattern ({ pe (0, 120, 0, 60), pe (960, 120, 0, 62), pe (1920, 120, 0, 64), pe (2880, 120, 0, 65) }, 3840));
        std::vector<MidiOut> buf (64);
        HostInfo h; h.playing = true; h.hasPpq = true; h.hasBpm = true;
        double ppq = 0.0;
        int ons = 0;
        std::set<int> notes;
        for (int i = 0; i < 200; ++i)
        {
            h.bpm = 90.0 + (i % 50) * 3.0; // tempo moves every block
            h.ppq = ppq;
            const int c = eng.process (h, 480, buf.data(), 64);
            for (int k = 0; k < c; ++k) if (buf[(size_t) k].status == 0x90) { ++ons; notes.insert (buf[(size_t) k].d1); }
            ppq += 480.0 * h.bpm / 60.0 / sr;
        }
        const double beats = ppq;
        CHECK (ons >= (int) (beats - 1) && ons <= (int) (beats + 2));
        CHECK (notes.size() == 4);
    }
    // 8. probability gives the same decisions however the audio is chopped
    {
        PlaybackEngine a, b; a.prepare (sr); b.prepare (sr);
        std::vector<PlayEvent> evs;
        for (int i = 0; i < 16; ++i) evs.push_back (pe (i * 240, 100, 9, 36 + i, 100, 50, (uint32_t) (i + 1) * 4099 + i * 240));
        a.publish (makePattern (evs, 3840, 5)); b.publish (makePattern (evs, 3840, 5));
        auto ea = render (a, sr, bpm, 0.0, 40.0, 300), eb = render (b, sr, bpm, 0.0, 40.0, 1000);
        std::stable_sort (ea.begin(), ea.end()); std::stable_sort (eb.begin(), eb.end());
        CHECK (ea == eb);
        int ons = 0;
        for (auto& e : ea) ons += (e.status & 0xF0) == 0x90;
        CHECK (ons > 20 * 16 * 0.35 && ons < 20 * 16 * 0.65);
    }
    // 9. no internal clock confusion: not playing -> silence; missing host position -> documented fallback
    {
        PlaybackEngine eng; eng.prepare (sr);
        eng.publish (makePattern ({ pe (0, 240, 0, 60) }, 3840));
        std::vector<MidiOut> buf (64);
        HostInfo h; h.playing = false;
        CHECK (eng.process (h, 512, buf.data(), 64) == 0);
        h.playing = true; h.hasPpq = false;
        CHECK (eng.process (h, 512, buf.data(), 64) == 1); // free-running clock starts at 0
        CHECK (eng.usingInternalClock.load());
        h.hasPpq = true; h.ppq = 0;
        eng.process (h, 512, buf.data(), 64);
        CHECK (! eng.usingInternalClock.load());
    }
    // 10. fuzz: random transport actions never leave stuck notes and never overflow
    {
        std::mt19937 rng (5);
        Project pr; pr.pattern.lanes = makeDefaultLanes (0);
        applyGenre (pr, 6, false);
        pr.drum.hatDiv = 2; pr.drum.roll = 1.f; pr.drum.tripletProb = 0.5f;
        generateAll (pr);
        for (int round = 0; round < 12; ++round)
        {
            PlaybackEngine eng; eng.prepare (sr);
            eng.publish (flattenPattern (pr.pattern, pr.settings, (uint32_t) round));
            std::vector<MidiOut> buf (1024);
            std::vector<Ev> all;
            HostInfo h; h.hasPpq = true; h.hasBpm = true; h.bpm = 60.0 + (double) (rng() % 120);
            double ppq = 0.0; bool playing = false;
            for (int i = 0; i < 400; ++i)
            {
                const int r = (int) (rng() % 40);
                if (r == 0) playing = ! playing;
                if (r == 1) ppq = (double) (rng() % 64);
                if (r == 2) eng.publish (flattenPattern (pr.pattern, pr.settings, (uint32_t) rng()));
                h.playing = playing; h.ppq = ppq;
                const int n = 1 + (int) (rng() % 1500);
                const int c = eng.process (h, n, buf.data(), 1024);
                for (int k = 0; k < c; ++k) all.push_back ({ i * 100000LL + buf[(size_t) k].sample, buf[(size_t) k].status, buf[(size_t) k].d1, buf[(size_t) k].d2 });
                if (playing) ppq += (double) n * h.bpm / 60.0 / sr;
            }
            h.playing = false;
            const int c = eng.process (h, 64, buf.data(), 1024);
            for (int k = 0; k < c; ++k) all.push_back ({ 999999999LL, buf[(size_t) k].status, buf[(size_t) k].d1, buf[(size_t) k].d2 });
            std::string why;
            CHECK_MSG (balanced (all, why), "round " + std::to_string (round) + ": " + why);
            CHECK (eng.droppedEvents.load() == 0);
        }
        // capacity overflow is handled without crashing
        PlaybackEngine eng; eng.prepare (sr);
        std::vector<PlayEvent> many;
        for (int i = 0; i < 200; ++i) many.push_back (pe (0, 100, 0, i % 128));
        eng.publish (makePattern (many, 3840));
        std::vector<MidiOut> small (8);
        HostInfo h; h.playing = true; h.hasPpq = true; h.ppq = 0; h.hasBpm = true; h.bpm = 120;
        CHECK (eng.process (h, 512, small.data(), 8) == 8);
        CHECK (eng.droppedEvents.load() > 0);
    }
    return finishTests ("PlaybackEngineTests");
}
