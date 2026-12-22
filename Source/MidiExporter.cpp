#include "MidiExporter.h"

#include <algorithm>
#include <cmath>

#include "PlaybackEngine.h"

namespace mdf
{
namespace
{
void put32 (std::vector<uint8_t>& v, uint32_t x)
{
    v.push_back ((uint8_t) (x >> 24));
    v.push_back ((uint8_t) (x >> 16));
    v.push_back ((uint8_t) (x >> 8));
    v.push_back ((uint8_t) x);
}
void put16 (std::vector<uint8_t>& v, uint32_t x)
{
    v.push_back ((uint8_t) (x >> 8));
    v.push_back ((uint8_t) x);
}
void putVlq (std::vector<uint8_t>& v, uint32_t x)
{
    uint8_t buf[5];
    int n = 0;
    buf[n++] = x & 0x7f;
    while ((x >>= 7) != 0)
        buf[n++] = (uint8_t) ((x & 0x7f) | 0x80);
    while (n > 0)
        v.push_back (buf[--n]);
}

void addTrack (std::vector<uint8_t>& file, const std::vector<uint8_t>& body)
{
    file.push_back ('M'); file.push_back ('T'); file.push_back ('r'); file.push_back ('k');
    put32 (file, (uint32_t) body.size());
    file.insert (file.end(), body.begin(), body.end());
}

void metaText (std::vector<uint8_t>& t, uint8_t type, const std::string& s)
{
    putVlq (t, 0);
    t.push_back (0xFF);
    t.push_back (type);
    putVlq (t, (uint32_t) s.size());
    t.insert (t.end(), s.begin(), s.end());
}

std::vector<uint8_t> noteTrack (const PlayPattern& pp, const std::string& name, int totalTicks)
{
    struct Ev { uint32_t tick; int order; uint8_t status, d1, d2; };
    std::vector<Ev> evs;
    for (const auto& e : pp.events)
    {
        if (! eventPlays (pp.seed, e.key, e.tick, 0, e.prob))
            continue;
        evs.push_back ({ (uint32_t) e.tick, 1, (uint8_t) (0x90 | e.channel), e.note, e.vel });
        evs.push_back ({ (uint32_t) (e.tick + e.length), 0, (uint8_t) (0x80 | e.channel), e.note, 0 });
    }
    std::stable_sort (evs.begin(), evs.end(), [] (const Ev& a, const Ev& b) { return a.tick != b.tick ? a.tick < b.tick : a.order < b.order; });
    std::vector<uint8_t> t;
    metaText (t, 0x03, name);
    uint32_t last = 0;
    for (const auto& e : evs)
    {
        putVlq (t, e.tick - last);
        last = e.tick;
        t.push_back (e.status);
        t.push_back (e.d1);
        t.push_back (e.d2);
    }
    const uint32_t end = std::max<uint32_t> (last, (uint32_t) totalTicks);
    putVlq (t, end - last);
    t.push_back (0xFF); t.push_back (0x2F); t.push_back (0x00);
    return t;
}
} // namespace

std::vector<uint8_t> buildMidiFile (const Project& project, ExportKind kind, double bpm)
{
    const Pattern& pat = project.pattern;
    const auto ts = timeSigInfo (pat.sig);
    const int total = pat.totalTicks();
    bpm = std::max (20.0, std::min (400.0, bpm));

    // tempo / signature track
    std::vector<uint8_t> t0;
    metaText (t0, 0x03, "Tempo");
    putVlq (t0, 0);
    t0.push_back (0xFF); t0.push_back (0x51); t0.push_back (0x03);
    const uint32_t micros = (uint32_t) std::lround (60000000.0 / bpm);
    t0.push_back ((uint8_t) (micros >> 16)); t0.push_back ((uint8_t) (micros >> 8)); t0.push_back ((uint8_t) micros);
    putVlq (t0, 0);
    t0.push_back (0xFF); t0.push_back (0x58); t0.push_back (0x04);
    t0.push_back ((uint8_t) ts.numerator);
    t0.push_back ((uint8_t) (ts.denominator == 8 ? 3 : 2));
    t0.push_back ((uint8_t) (ts.denominator == 8 ? 36 : 24));
    t0.push_back (8);
    putVlq (t0, (uint32_t) total);
    t0.push_back (0xFF); t0.push_back (0x2F); t0.push_back (0x00);

    std::vector<std::vector<uint8_t>> tracks;
    tracks.push_back (t0);
    if (kind != ExportKind::Drums)
        tracks.push_back (noteTrack (flattenPattern (pat, project.settings, project.drum.seed, FlattenWhat::MelodyOnly), "Melody", total));
    if (kind != ExportKind::Melody)
        tracks.push_back (noteTrack (flattenPattern (pat, project.settings, project.drum.seed, FlattenWhat::DrumsOnly), "Drums", total));

    std::vector<uint8_t> file;
    file.push_back ('M'); file.push_back ('T'); file.push_back ('h'); file.push_back ('d');
    put32 (file, 6);
    put16 (file, 1);
    put16 (file, (uint32_t) tracks.size());
    put16 (file, (uint32_t) kPPQ);
    for (const auto& t : tracks)
        addTrack (file, t);
    return file;
}

// ---------------------------------------------------------------------------------
bool parseMidiFile (const std::vector<uint8_t>& d, ParsedMidi& out, std::string& err)
{
    out = {};
    size_t pos = 0;
    auto need = [&] (size_t n) { return pos + n <= d.size(); };
    auto r32 = [&] () { uint32_t v = ((uint32_t) d[pos] << 24) | ((uint32_t) d[pos + 1] << 16) | ((uint32_t) d[pos + 2] << 8) | d[pos + 3]; pos += 4; return v; };
    auto r16 = [&] () { uint32_t v = ((uint32_t) d[pos] << 8) | d[pos + 1]; pos += 2; return v; };
    if (! need (14) || d[0] != 'M' || d[1] != 'T' || d[2] != 'h' || d[3] != 'd')
    {
        err = "missing MThd";
        return false;
    }
    pos = 4;
    const uint32_t hl = r32();
    out.format = (int) r16();
    out.numTracks = (int) r16();
    out.ppq = (int) r16();
    pos = 8 + hl;
    for (int tr = 0; tr < out.numTracks; ++tr)
    {
        if (! need (8) || d[pos] != 'M' || d[pos + 1] != 'T' || d[pos + 2] != 'r' || d[pos + 3] != 'k')
        {
            err = "missing MTrk";
            return false;
        }
        pos += 4;
        const uint32_t len = r32();
        const size_t end = pos + len;
        if (end > d.size())
        {
            err = "track overruns file";
            return false;
        }
        uint32_t tick = 0;
        uint8_t running = 0;
        std::string name;
        bool sawEnd = false;
        while (pos < end)
        {
            uint32_t delta = 0;
            for (int i = 0; i < 4; ++i)
            {
                if (pos >= end) { err = "truncated vlq"; return false; }
                const uint8_t b = d[pos++];
                delta = (delta << 7) | (b & 0x7f);
                if (! (b & 0x80))
                    break;
            }
            tick += delta;
            if (pos >= end) { err = "truncated event"; return false; }
            uint8_t status = d[pos];
            if (status == 0xFF)
            {
                ++pos;
                if (pos + 1 > end) { err = "truncated meta"; return false; }
                const uint8_t type = d[pos++];
                uint32_t ml = 0;
                for (int i = 0; i < 4; ++i)
                {
                    const uint8_t b = d[pos++];
                    ml = (ml << 7) | (b & 0x7f);
                    if (! (b & 0x80))
                        break;
                }
                if (pos + ml > end) { err = "meta overruns"; return false; }
                if (type == 0x03)
                    name.assign ((const char*) &d[pos], ml);
                else if (type == 0x51 && ml == 3)
                    out.tempoMicros = ((uint32_t) d[pos] << 16) | ((uint32_t) d[pos + 1] << 8) | d[pos + 2];
                else if (type == 0x58 && ml >= 2)
                {
                    out.tsNum = d[pos];
                    out.tsDen = 1 << d[pos + 1];
                }
                else if (type == 0x2F)
                {
                    sawEnd = true;
                    if ((int) out.endTick.size() <= tr)
                        out.endTick.resize ((size_t) tr + 1, 0);
                    out.endTick[(size_t) tr] = tick;
                }
                pos += ml;
                continue;
            }
            if (status & 0x80)
            {
                running = status;
                ++pos;
            }
            else
                status = running;
            const int kind = status & 0xF0;
            if (kind == 0x90 || kind == 0x80 || kind == 0xA0 || kind == 0xB0 || kind == 0xE0)
            {
                if (pos + 2 > end) { err = "truncated channel event"; return false; }
                const uint8_t a = d[pos++], b = d[pos++];
                if (kind == 0x90 || kind == 0x80)
                {
                    ParsedNote n;
                    n.track = tr;
                    n.tick = tick;
                    n.on = (kind == 0x90 && b > 0);
                    n.channel = status & 0x0F;
                    n.note = a;
                    n.vel = b;
                    out.notes.push_back (n);
                }
            }
            else if (kind == 0xC0 || kind == 0xD0)
                ++pos;
            else
            {
                err = "unsupported event";
                return false;
            }
        }
        if (! sawEnd)
        {
            err = "missing end of track";
            return false;
        }
        out.trackNames.push_back (name);
        pos = end;
    }
    return true;
}
} // namespace mdf
