#include "ProjectState.h"

#include <cstdlib>
#include <map>
#include <sstream>

#include "DrumGenerator.h"
#include "MelodyGenerator.h"

namespace mdf
{
namespace
{
std::string esc (const std::string& s)
{
    static const char* hex = "0123456789ABCDEF";
    std::string o;
    for (unsigned char c : s)
    {
        if (c == '%' || c == '\n' || c == '\r' || c == '=' || c == ';' || c == ':' || c < 32)
        {
            o += '%';
            o += hex[c >> 4];
            o += hex[c & 15];
        }
        else
            o += (char) c;
    }
    return o;
}

std::string unesc (const std::string& s)
{
    std::string o;
    for (size_t i = 0; i < s.size(); ++i)
    {
        if (s[i] == '%' && i + 2 < s.size())
        {
            o += (char) std::strtol (s.substr (i + 1, 2).c_str(), nullptr, 16);
            i += 2;
        }
        else
            o += s[i];
    }
    return o;
}

struct Out
{
    std::ostringstream ss;
    void kv (const std::string& k, const std::string& v) { ss << k << '=' << v << '\n'; }
    void kv (const std::string& k, int v) { ss << k << '=' << v << '\n'; }
    void kv (const std::string& k, uint32_t v) { ss << k << '=' << v << '\n'; }
    void kv (const std::string& k, bool v) { ss << k << '=' << (v ? 1 : 0) << '\n'; }
    void kv (const std::string& k, float v) { ss << k << '=' << v << '\n'; }
};

struct In
{
    std::map<std::string, std::string> m;
    int i (const std::string& k, int d) const { auto it = m.find (k); return it == m.end() ? d : (int) std::strtol (it->second.c_str(), nullptr, 10); }
    uint32_t u (const std::string& k, uint32_t d) const { auto it = m.find (k); return it == m.end() ? d : (uint32_t) std::strtoul (it->second.c_str(), nullptr, 10); }
    float f (const std::string& k, float d) const { auto it = m.find (k); return it == m.end() ? d : (float) std::strtod (it->second.c_str(), nullptr); }
    bool b (const std::string& k, bool d) const { auto it = m.find (k); return it == m.end() ? d : it->second == "1"; }
    std::string s (const std::string& k, const std::string& d) const { auto it = m.find (k); return it == m.end() ? d : unesc (it->second); }
};

std::vector<std::string> split (const std::string& s, char sep)
{
    std::vector<std::string> r;
    std::string cur;
    for (char c : s)
    {
        if (c == sep)
        {
            r.push_back (cur);
            cur.clear();
        }
        else
            cur += c;
    }
    if (! cur.empty())
        r.push_back (cur);
    return r;
}

void writeMel (Out& o, const MelodyParams& p)
{
    o.kv ("mel.key", p.key); o.kv ("mel.scale", p.scale); o.kv ("mel.flats", p.useFlats); o.kv ("mel.bars", p.bars); o.kv ("mel.sig", p.sig);
    o.kv ("mel.octave", p.baseOctave); o.kv ("mel.min", p.minPitch); o.kv ("mel.max", p.maxPitch);
    o.kv ("mel.density", p.density); o.kv ("mel.variation", p.variation); o.kv ("mel.swing", p.swing); o.kv ("mel.length", p.noteLength);
    o.kv ("mel.velocity", p.velocity); o.kv ("mel.velvar", p.velVar); o.kv ("mel.repetition", p.repetition); o.kv ("mel.movement", p.movement);
    o.kv ("mel.leap", p.leap); o.kv ("mel.chromatic", p.chromatic); o.kv ("mel.rest", p.rest); o.kv ("mel.style", p.style);
    o.kv ("mel.chord", p.chordAware); o.kv ("mel.prog", p.progression); o.kv ("mel.chordpref", p.chordPref);
    o.kv ("mel.customprog", esc (p.customProgression)); o.kv ("mel.seed", p.seed);
}

void readMel (const In& in, MelodyParams& p)
{
    p.key = in.i ("mel.key", p.key); p.scale = in.i ("mel.scale", p.scale); p.useFlats = in.b ("mel.flats", p.useFlats);
    p.bars = in.i ("mel.bars", p.bars); p.sig = in.i ("mel.sig", p.sig); p.baseOctave = in.i ("mel.octave", p.baseOctave);
    p.minPitch = in.i ("mel.min", p.minPitch); p.maxPitch = in.i ("mel.max", p.maxPitch);
    p.density = in.f ("mel.density", p.density); p.variation = in.f ("mel.variation", p.variation); p.swing = in.f ("mel.swing", p.swing);
    p.noteLength = in.f ("mel.length", p.noteLength); p.velocity = in.f ("mel.velocity", p.velocity); p.velVar = in.f ("mel.velvar", p.velVar);
    p.repetition = in.f ("mel.repetition", p.repetition); p.movement = in.f ("mel.movement", p.movement); p.leap = in.f ("mel.leap", p.leap);
    p.chromatic = in.f ("mel.chromatic", p.chromatic); p.rest = in.f ("mel.rest", p.rest); p.style = in.i ("mel.style", p.style);
    p.chordAware = in.b ("mel.chord", p.chordAware); p.progression = in.i ("mel.prog", p.progression); p.chordPref = in.f ("mel.chordpref", p.chordPref);
    p.customProgression = in.s ("mel.customprog", p.customProgression); p.seed = in.u ("mel.seed", p.seed);
}

void writeDrum (Out& o, const DrumParams& p)
{
    o.kv ("drum.bars", p.bars); o.kv ("drum.sig", p.sig); o.kv ("drum.feel", p.feel); o.kv ("drum.density", p.density); o.kv ("drum.swing", p.swing);
    o.kv ("drum.humanize", p.humanize); o.kv ("drum.velvar", p.velVar); o.kv ("drum.ghost", p.ghost); o.kv ("drum.sync", p.syncopation);
    o.kv ("drum.hatcomplex", p.hatComplexity); o.kv ("drum.roll", p.roll); o.kv ("drum.fill", p.fill); o.kv ("drum.open", p.openHat);
    o.kv ("drum.kickvar", p.kickVar); o.kv ("drum.snarevar", p.snareVar); o.kv ("drum.perc", p.percDensity); o.kv ("drum.hatdiv", p.hatDiv);
    o.kv ("drum.triplet", p.tripletProb); o.kv ("drum.accent", p.accent); o.kv ("drum.rolllen", p.rollLength); o.kv ("drum.rollplace", p.rollPlacement);
    o.kv ("drum.rollshape", p.rollShape); o.kv ("drum.fillpos", p.fillPosition); o.kv ("drum.fillstyle", p.fillStyle); o.kv ("drum.filluser", p.fillUserStep);
    o.kv ("drum.backbeatlock", p.backbeatLock); o.kv ("drum.clapwithsnare", p.clapWithSnare); o.kv ("drum.percussion", p.percussion); o.kv ("drum.seed", p.seed);
}

void readDrum (const In& in, DrumParams& p)
{
    p.bars = in.i ("drum.bars", p.bars); p.sig = in.i ("drum.sig", p.sig); p.feel = in.i ("drum.feel", p.feel); p.density = in.f ("drum.density", p.density);
    p.swing = in.f ("drum.swing", p.swing); p.humanize = in.f ("drum.humanize", p.humanize); p.velVar = in.f ("drum.velvar", p.velVar);
    p.ghost = in.f ("drum.ghost", p.ghost); p.syncopation = in.f ("drum.sync", p.syncopation); p.hatComplexity = in.f ("drum.hatcomplex", p.hatComplexity);
    p.roll = in.f ("drum.roll", p.roll); p.fill = in.f ("drum.fill", p.fill); p.openHat = in.f ("drum.open", p.openHat); p.kickVar = in.f ("drum.kickvar", p.kickVar);
    p.snareVar = in.f ("drum.snarevar", p.snareVar); p.percDensity = in.f ("drum.perc", p.percDensity); p.hatDiv = in.i ("drum.hatdiv", p.hatDiv);
    p.tripletProb = in.f ("drum.triplet", p.tripletProb); p.accent = in.f ("drum.accent", p.accent); p.rollLength = in.i ("drum.rolllen", p.rollLength);
    p.rollPlacement = in.i ("drum.rollplace", p.rollPlacement); p.rollShape = in.i ("drum.rollshape", p.rollShape); p.fillPosition = in.i ("drum.fillpos", p.fillPosition);
    p.fillStyle = in.i ("drum.fillstyle", p.fillStyle); p.fillUserStep = in.i ("drum.filluser", p.fillUserStep); p.backbeatLock = in.b ("drum.backbeatlock", p.backbeatLock);
    p.clapWithSnare = in.b ("drum.clapwithsnare", p.clapWithSnare); p.percussion = in.b ("drum.percussion", p.percussion); p.seed = in.u ("drum.seed", p.seed);
}
} // namespace

std::string serializeProject (const Project& p)
{
    Out o;
    o.ss << "MDF_STATE " << kStateVersion << '\n';
    o.kv ("mode", p.mode); o.kv ("genre", p.genre); o.kv ("gseed", p.globalSeed); o.kv ("useg", p.useGlobalSeed);
    o.kv ("coord", p.coordination); o.kv ("varstrength", p.variationStrength);
    writeMel (o, p.mel);
    writeDrum (o, p.drum);
    const auto& s = p.settings;
    o.kv ("set.melch", s.melodyChannel); o.kv ("set.drumch", s.drumChannel); o.kv ("set.mapping", s.drumMapping); o.kv ("set.naming", s.noteNaming);
    o.kv ("set.bars", s.defaultBars); o.kv ("set.scale", s.uiScale); o.kv ("set.exportdir", esc (s.exportDir)); o.kv ("set.tempo", s.tempoFallback);

    const auto& pat = p.pattern;
    o.kv ("pat.bars", pat.bars); o.kv ("pat.sig", (int) pat.sig); o.kv ("pat.mswing", pat.melodySwing); o.kv ("pat.dswing", pat.drumSwing);
    o.kv ("pat.mlock", pat.melodyLocked); o.kv ("pat.dlock", pat.drumsLocked);
    {
        std::ostringstream n;
        for (const auto& m : pat.melody)
            n << m.tick << ':' << m.length << ':' << m.pitch << ':' << m.vel << ';';
        o.kv ("pat.melody", n.str());
    }
    o.kv ("pat.lanes", (int) pat.lanes.size());
    for (size_t i = 0; i < pat.lanes.size(); ++i)
    {
        const auto& l = pat.lanes[i];
        const std::string k = "lane." + std::to_string (i) + ".";
        o.kv (k + "name", esc (l.name)); o.kv (k + "note", l.note); o.kv (k + "enabled", l.enabled); o.kv (k + "mute", l.mute);
        o.kv (k + "solo", l.solo); o.kv (k + "locked", l.locked); o.kv (k + "custom", l.custom);
        std::ostringstream e;
        for (const auto& ev : l.events)
            e << ev.tick << ':' << ev.offset << ':' << ev.length << ':' << ev.vel << ':' << ev.prob << ';';
        o.kv (k + "events", e.str());
    }
    return o.ss.str();
}

bool deserializeProject (const std::string& text, Project& out, std::string& error)
{
    std::istringstream ss (text);
    std::string line;
    if (! std::getline (ss, line) || line.rfind ("MDF_STATE", 0) != 0)
    {
        error = "not a Melody and Drum Forge state";
        return false;
    }
    In in;
    while (std::getline (ss, line))
    {
        if (! line.empty() && line.back() == '\r')
            line.pop_back();
        const auto eq = line.find ('=');
        if (eq != std::string::npos)
            in.m[line.substr (0, eq)] = line.substr (eq + 1);
    }
    Project p; // defaults for anything missing
    p.version = kStateVersion;
    p.mode = in.i ("mode", p.mode);
    p.genre = in.i ("genre", p.genre);
    p.globalSeed = in.u ("gseed", p.globalSeed);
    p.useGlobalSeed = in.b ("useg", p.useGlobalSeed);
    p.coordination = in.f ("coord", p.coordination);
    p.variationStrength = in.f ("varstrength", p.variationStrength);
    readMel (in, p.mel);
    readDrum (in, p.drum);
    auto& s = p.settings;
    s.melodyChannel = in.i ("set.melch", s.melodyChannel); s.drumChannel = in.i ("set.drumch", s.drumChannel); s.drumMapping = in.i ("set.mapping", s.drumMapping);
    s.noteNaming = in.i ("set.naming", s.noteNaming); s.defaultBars = in.i ("set.bars", s.defaultBars); s.uiScale = in.f ("set.scale", s.uiScale);
    s.exportDir = in.s ("set.exportdir", s.exportDir); s.tempoFallback = in.i ("set.tempo", s.tempoFallback);
    s.melodyChannel = std::max (1, std::min (16, s.melodyChannel));
    s.drumChannel = std::max (1, std::min (16, s.drumChannel));

    auto& pat = p.pattern;
    pat.bars = in.i ("pat.bars", p.mel.bars);
    pat.sig = (TimeSig) std::max (0, std::min (2, in.i ("pat.sig", p.mel.sig)));
    pat.melodySwing = in.f ("pat.mswing", 0.f);
    pat.drumSwing = in.f ("pat.dswing", 0.f);
    pat.melodyLocked = in.b ("pat.mlock", false);
    pat.drumsLocked = in.b ("pat.dlock", false);
    for (const auto& tok : split (in.m.count ("pat.melody") ? in.m["pat.melody"] : "", ';'))
    {
        const auto f = split (tok, ':');
        if (f.size() == 4)
            pat.melody.push_back ({ std::atoi (f[0].c_str()), std::atoi (f[1].c_str()), std::atoi (f[2].c_str()), std::atoi (f[3].c_str()) });
    }
    const int nl = std::max (0, std::min (kMaxLanes, in.i ("pat.lanes", 0)));
    for (int i = 0; i < nl; ++i)
    {
        const std::string k = "lane." + std::to_string (i) + ".";
        DrumLane l;
        l.name = in.s (k + "name", "Lane");
        l.note = in.i (k + "note", 36);
        l.enabled = in.b (k + "enabled", true); l.mute = in.b (k + "mute", false); l.solo = in.b (k + "solo", false);
        l.locked = in.b (k + "locked", false); l.custom = in.b (k + "custom", false);
        for (const auto& tok : split (in.m.count (k + "events") ? in.m[k + "events"] : "", ';'))
        {
            const auto f = split (tok, ':');
            if (f.size() == 5)
            {
                DrumEvent e;
                e.tick = std::atoi (f[0].c_str()); e.offset = std::atoi (f[1].c_str()); e.length = std::atoi (f[2].c_str());
                e.vel = std::atoi (f[3].c_str()); e.prob = std::atoi (f[4].c_str());
                l.events.push_back (e);
            }
        }
        pat.lanes.push_back (l);
    }
    if (pat.lanes.empty())
        pat.lanes = makeDefaultLanes (s.drumMapping);
    sanitizeMelody (pat);
    sanitizeDrums (pat);
    out = p;
    return true;
}

std::string serializeMapping (const Pattern& pat)
{
    std::ostringstream o;
    o << "MDF_MAP 1\n";
    for (const auto& l : pat.lanes)
        o << esc (l.name) << '=' << l.note << '\n';
    return o.str();
}

bool applyMapping (const std::string& text, Pattern& pat)
{
    std::istringstream ss (text);
    std::string line;
    if (! std::getline (ss, line) || line.rfind ("MDF_MAP", 0) != 0)
        return false;
    size_t idx = 0;
    while (std::getline (ss, line) && idx < pat.lanes.size())
    {
        const auto eq = line.find ('=');
        if (eq == std::string::npos)
            continue;
        pat.lanes[idx++].note = std::max (0, std::min (127, std::atoi (line.substr (eq + 1).c_str())));
    }
    return true;
}
} // namespace mdf
