#include "PlaybackEngine.h"

#include <algorithm>
#include <cmath>

#include "Rng.h"

namespace mdf
{
int swingTick (int tick, float swing)
{
    // delays the second sixteenth of every eighth (ticks 240, 720, ...); triplets and 32nds are untouched
    if (swing > 0.f && tick % (2 * kStepTicks) == kStepTicks)
        return tick + (int) std::lround (swing * 120.f);
    return tick;
}

bool eventPlays (uint32_t seed, uint32_t key, int tick, int64_t cycle, int prob)
{
    if (prob >= 100)
        return true;
    if (prob <= 0)
        return false;
    return Rng::hash01 (seed, key * 1000003ull + (uint64_t) tick, (uint64_t) cycle) * 100.0 < (double) prob;
}

PlayPattern flattenPattern (const Pattern& pat, const Settings& st, uint32_t seed, FlattenWhat what)
{
    PlayPattern pp;
    pp.totalTicks = pat.totalTicks();
    pp.seed = seed;
    pp.events.reserve (256);
    const int total = pp.totalTicks;
    auto push = [&] (PlayEvent e)
    {
        if ((int) pp.events.size() >= kMaxPlayEvents)
        {
            pp.overflow = true;
            return;
        }
        pp.events.push_back (e);
    };

    if (what != FlattenWhat::DrumsOnly)
        for (const auto& n : pat.melody)
        {
            PlayEvent e;
            e.tick = std::max (0, std::min (total - 1, swingTick (n.tick, pat.melodySwing)));
            e.length = std::max (1, std::min (n.length, total - e.tick));
            e.channel = (uint8_t) (std::max (1, std::min (16, st.melodyChannel)) - 1);
            e.note = (uint8_t) std::max (0, std::min (127, n.pitch));
            e.vel = (uint8_t) std::max (1, std::min (127, n.vel));
            e.prob = 100;
            e.key = 0;
            push (e);
        }

    if (what != FlattenWhat::MelodyOnly)
    {
        bool anySolo = false;
        for (const auto& l : pat.lanes)
            anySolo = anySolo || (l.solo && l.enabled);
        for (size_t li = 0; li < pat.lanes.size(); ++li)
        {
            const auto& l = pat.lanes[li];
            if (! l.enabled || l.mute || (anySolo && ! l.solo))
                continue;
            for (const auto& ev : l.events)
            {
                PlayEvent e;
                e.tick = std::max (0, std::min (total - 1, swingTick (ev.tick, pat.drumSwing) + ev.offset));
                e.length = std::max (1, std::min (ev.length, total - e.tick));
                e.channel = (uint8_t) (std::max (1, std::min (16, st.drumChannel)) - 1);
                e.note = (uint8_t) std::max (0, std::min (127, l.note));
                e.vel = (uint8_t) std::max (1, std::min (127, ev.vel));
                e.prob = (uint8_t) std::max (1, std::min (100, ev.prob));
                e.key = (uint32_t) (li + 1);
                // the key plus the grid tick identifies the event for deterministic probability
                e.key = e.key * 4099u + (uint32_t) ev.tick;
                push (e);
            }
        }
    }
    std::stable_sort (pp.events.begin(), pp.events.end(), [] (const PlayEvent& a, const PlayEvent& b) { return a.tick < b.tick; });
    pp.count = (int) pp.events.size();
    return pp;
}

// ---------------------------------------------------------------------------------
PlaybackEngine::PlaybackEngine()
{
    for (auto& s : slots)
        s.events.reserve ((size_t) kMaxPlayEvents);
}

void PlaybackEngine::prepare (double sampleRate)
{
    sr = sampleRate > 1000.0 ? sampleRate : 44100.0;
    for (auto& p : pending)
        p.used = false;
    for (auto& c : soundCount)
        c.fill (0);
    wasPlaying = false;
    expectedPpq = internalPpq = 0.0;
    lastEndTick = 0.0;
    sounding.store (0);
}

void PlaybackEngine::publish (const PlayPattern& pp)
{
    std::lock_guard<std::mutex> lock (publishMutex);
    slots[(size_t) writeIdx] = pp; // capacity was reserved up front, so this does not allocate for normal sizes
    writeIdx = ready.exchange (writeIdx | 4) & 3;
}

void PlaybackEngine::addPending (double offTick, uint8_t ch, uint8_t note)
{
    for (auto& p : pending)
        if (! p.used)
        {
            p = { offTick, ch, note, true };
            return;
        }
    // table full: this should never happen with sane patterns; drop the oldest entry deterministically
    pending[0] = { offTick, ch, note, true };
}

void PlaybackEngine::releaseNote (uint8_t ch, uint8_t note)
{
    int& c = soundCount[ch & 15][note & 127];
    if (c > 0)
        --c;
}

int PlaybackEngine::flushAll (MidiOut* out, int capacity)
{
    int n = 0;
    for (auto& p : pending)
        if (p.used)
        {
            if (n < capacity)
                out[n++] = { 0, (uint8_t) (0x80 | p.channel), p.note, 0 };
            releaseNote (p.channel, p.note);
            p.used = false;
        }
    sounding.store (0);
    return n;
}

int PlaybackEngine::process (const HostInfo& host, int numSamples, MidiOut* out, int capacity)
{
    if (numSamples <= 0 || capacity <= 0)
        return 0;

    // take the newest published pattern (lock free)
    if (ready.load (std::memory_order_acquire) & 4)
        readIdx = ready.exchange (readIdx) & 3;
    const PlayPattern& pp = slots[(size_t) readIdx];

    int n = 0; // number of candidates in 'cands'
    auto addCand = [&] (int sample, int order, uint8_t status, uint8_t d1, uint8_t d2)
    {
        if (n < kMaxBlockEvents)
            cands[(size_t) n++] = { sample, order, status, d1, d2 };
        else
            droppedEvents.fetch_add (1, std::memory_order_relaxed);
    };
    auto emitPendingNow = [&]()
    {
        for (auto& p : pending)
            if (p.used)
            {
                addCand (0, 0, (uint8_t) (0x80 | p.channel), p.note, 0);
                releaseNote (p.channel, p.note);
                p.used = false;
            }
    };

    transportPlaying.store (host.playing, std::memory_order_relaxed);
    double blockT0 = 0.0, blockTps = 1.0; // set below once the block timing is known
    auto emitDueOffs = [&] (double upTo, bool inclusive)
    {
        for (auto& p : pending)
            if (p.used && (inclusive ? p.offTick <= upTo : p.offTick < upTo))
            {
                int sample = (int) std::floor ((p.offTick - blockT0) / blockTps + 1e-6);
                sample = std::max (0, std::min (numSamples - 1, sample));
                addCand (sample, 0, (uint8_t) (0x80 | p.channel), p.note, 0);
                releaseNote (p.channel, p.note);
                p.used = false;
            }
    };

    if (! host.playing)
    {
        if (wasPlaying)
            emitPendingNow(); // transport stopped: no stuck notes
        wasPlaying = false;
        internalPpq = 0.0;
    }
    else
    {
        const double bpm = host.hasBpm && host.bpm > 1.0 ? host.bpm : 120.0;
        double ppq0;
        if (host.hasPpq)
        {
            ppq0 = host.ppq;
            usingInternalClock.store (false, std::memory_order_relaxed);
        }
        else
        {
            ppq0 = internalPpq; // documented fallback: free-running clock from the moment playback starts
            usingInternalClock.store (true, std::memory_order_relaxed);
        }
        lastPpq.store (ppq0, std::memory_order_relaxed);

        const double ticksPerSample = bpm / 60.0 / sr * (double) kPPQ;
        const double t0 = ppq0 * (double) kPPQ;
        blockT0 = t0;
        blockTps = ticksPerSample;
        const double t1 = t0 + ticksPerSample * numSamples - 1e-6; // tiny guard so floating point noise cannot move a boundary event

        // restart / seek / loop jump: release everything that is sounding, then start clean
        const bool discontinuity = ! wasPlaying || std::fabs (ppq0 - expectedPpq) > 0.01;
        if (discontinuity)
            emitPendingNow();
        // While playback is continuous the scan windows are chained end to end ([lastEnd, t1)), so floating point noise in
        // the host position can never drop an event or play one twice at a block boundary.
        const double winStart = discontinuity ? t0 - 1e-6 : std::min (lastEndTick, t1);

        const int total = pp.totalTicks;
        if (total > 0 && pp.count > 0 && t0 >= 0.0)
        {
            const int64_t c0 = (int64_t) std::floor (winStart / total);
            const int64_t c1 = (int64_t) std::floor ((t1 - 1e-9) / total);
            for (int64_t cyc = c0; cyc <= c1; ++cyc)
            {
                const double base = (double) cyc * (double) total;
                const double lo = winStart - base, hi = t1 - base; // window inside this cycle [lo, hi)
                auto it = std::lower_bound (pp.events.begin(), pp.events.begin() + pp.count, lo,
                                            [] (const PlayEvent& e, double v) { return (double) e.tick < v; });
                for (; it != pp.events.begin() + pp.count && (double) it->tick < hi; ++it)
                {
                    const double absTick = base + it->tick;
                    emitDueOffs (absTick, true); // anything that ends before (or exactly when) this note starts goes first
                    if (! eventPlays (pp.seed, it->key, it->tick, cyc, it->prob))
                        continue;
                    int sample = (int) std::floor ((absTick - t0) / ticksPerSample + 1e-6);
                    sample = std::max (0, std::min (numSamples - 1, sample));
                    int& cnt = soundCount[it->channel & 15][it->note & 127];
                    if (cnt > 0)
                    {
                        // same key already sounding: end the old note first so notes never stack up
                        for (auto& p : pending)
                            if (p.used && p.channel == it->channel && p.note == it->note)
                            {
                                addCand (sample, 0, (uint8_t) (0x80 | p.channel), p.note, 0);
                                releaseNote (p.channel, p.note);
                                p.used = false;
                                break;
                            }
                    }
                    addCand (sample, 1, (uint8_t) (0x90 | it->channel), it->note, it->vel);
                    ++soundCount[it->channel & 15][it->note & 127];
                    addPending (absTick + it->length, it->channel, it->note);
                }
            }
        }

        // remaining note-offs that fall inside this block
        emitDueOffs (t1, false);

        lastEndTick = t1;
        expectedPpq = ppq0 + (t1 + 1e-6 - t0) / (double) kPPQ;
        internalPpq = expectedPpq;
        wasPlaying = true;
    }

    std::stable_sort (cands.begin(), cands.begin() + n, [] (const Cand& a, const Cand& b)
                      { return a.sample != b.sample ? a.sample < b.sample : a.order < b.order; });
    int written = 0;
    for (int i = 0; i < n; ++i)
    {
        if (written >= capacity)
        {
            droppedEvents.fetch_add (1, std::memory_order_relaxed);
            continue;
        }
        out[written++] = { cands[(size_t) i].sample, cands[(size_t) i].status, cands[(size_t) i].d1, cands[(size_t) i].d2 };
    }
    int active = 0;
    for (const auto& p : pending)
        active += p.used ? 1 : 0;
    sounding.store (active, std::memory_order_relaxed);
    return written;
}
} // namespace mdf
