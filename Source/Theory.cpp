#include "Theory.h"

#include <cctype>

namespace mdf
{
const std::vector<ScaleDef>& scaleDefs()
{
    static const std::vector<ScaleDef> s = {
        { "Major", { 0, 2, 4, 5, 7, 9, 11 } },
        { "Natural minor", { 0, 2, 3, 5, 7, 8, 10 } },
        { "Harmonic minor", { 0, 2, 3, 5, 7, 8, 11 } },
        { "Melodic minor", { 0, 2, 3, 5, 7, 9, 11 } },
        { "Major pentatonic", { 0, 2, 4, 7, 9 } },
        { "Minor pentatonic", { 0, 3, 5, 7, 10 } },
        { "Dorian", { 0, 2, 3, 5, 7, 9, 10 } },
        { "Phrygian", { 0, 1, 3, 5, 7, 8, 10 } },
        { "Lydian", { 0, 2, 4, 6, 7, 9, 11 } },
        { "Mixolydian", { 0, 2, 4, 5, 7, 9, 10 } },
        { "Locrian", { 0, 1, 3, 5, 6, 8, 10 } },
        { "Blues", { 0, 3, 5, 6, 7, 10 } },
        { "Double harmonic major", { 0, 1, 4, 5, 7, 8, 11 } },
    };
    return s;
}

const char* const* styleNames (int& count)
{
    static const char* n[] = { "Balanced", "Flowing", "Simple", "Emotional", "Dark", "Dreamy", "Aggressive", "Atmospheric", "Bouncy", "Fast", "Arpeggiated", "Minimal" };
    count = 12;
    return n;
}

const char* const* feelNames (int& count)
{
    static const char* n[] = { "Backbeat", "Half-time", "Four on the floor", "Breakbeat (DnB)", "Dembow", "Afro groove", "Shuffle", "Jersey club", "Drill", "Sparse / ambient" };
    count = 10;
    return n;
}

const char* const* progressionNames (int& count)
{
    static const char* n[] = { "I-V-vi-IV", "vi-IV-I-V", "I-IV-V-I", "i-VI-III-VII", "i-iv-v-i", "i-VII-VI-VII" };
    count = 6;
    return n;
}

const std::vector<Chord>& presetProgression (int index)
{
    using Q = ChordQuality;
    static const std::vector<std::vector<Chord>> p = {
        { { 0, Q::Major }, { 7, Q::Major }, { 9, Q::Minor }, { 5, Q::Major } },
        { { 9, Q::Minor }, { 5, Q::Major }, { 0, Q::Major }, { 7, Q::Major } },
        { { 0, Q::Major }, { 5, Q::Major }, { 7, Q::Major }, { 0, Q::Major } },
        { { 0, Q::Minor }, { 8, Q::Major }, { 3, Q::Major }, { 10, Q::Major } },
        { { 0, Q::Minor }, { 5, Q::Minor }, { 7, Q::Minor }, { 0, Q::Minor } },
        { { 0, Q::Minor }, { 10, Q::Major }, { 8, Q::Major }, { 10, Q::Major } },
    };
    return p[(size_t) std::max (0, std::min ((int) p.size() - 1, index))];
}

bool parseProgression (const std::string& text, int scaleIndex, std::vector<Chord>& out)
{
    out.clear();
    const auto& sc = scaleDefs()[(size_t) std::max (0, std::min ((int) scaleDefs().size() - 1, scaleIndex))].intervals;
    // for pentatonic/blues scales, borrow the matching 7-note scale for the roman numerals
    std::vector<int> base = sc;
    if (sc.size() != 7)
        base = (sc.size() > 2 && sc[2] == 4) || (sc.size() > 1 && sc[1] == 2 && sc[2] == 4) ? scaleDefs()[0].intervals : scaleDefs()[1].intervals;

    std::string tok;
    auto flush = [&]() -> bool
    {
        if (tok.empty())
            return true;
        size_t i = 0;
        int accidental = 0;
        while (i < tok.size() && (tok[i] == 'b' || tok[i] == '#'))
            accidental += (tok[i++] == 'b') ? -1 : 1;
        std::string roman;
        while (i < tok.size() && std::isalpha ((unsigned char) tok[i]))
            roman += tok[i++];
        if (roman.empty())
            return false;
        const bool minor = std::islower ((unsigned char) roman[0]) != 0;
        std::string up;
        for (char c : roman)
            up += (char) std::toupper ((unsigned char) c);
        static const char* names[] = { "I", "II", "III", "IV", "V", "VI", "VII" };
        int deg = -1;
        for (int d = 0; d < 7; ++d)
            if (up == names[d])
                deg = d;
        if (deg < 0)
            return false;
        out.push_back ({ ((base[(size_t) deg] + accidental) % 12 + 12) % 12, minor ? ChordQuality::Minor : ChordQuality::Major });
        tok.clear();
        return true;
    };
    for (char c : text)
    {
        if (c == ' ' || c == '-' || c == ',' || c == '\t')
        {
            if (! flush())
                return false;
        }
        else
            tok += c;
    }
    if (! flush())
        return false;
    if (out.empty() || out.size() > 16)
    {
        out.clear();
        return false;
    }
    return true;
}

bool inScale (int pitch, int key, int scaleIndex)
{
    const auto& iv = scaleDefs()[(size_t) std::max (0, std::min ((int) scaleDefs().size() - 1, scaleIndex))].intervals;
    const int pc = (((pitch - key) % 12) + 12) % 12;
    return std::find (iv.begin(), iv.end(), pc) != iv.end();
}

std::string pitchClassName (int pc, bool useFlats)
{
    static const char* sharp[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static const char* flat[] = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
    pc = ((pc % 12) + 12) % 12;
    return useFlats ? flat[pc] : sharp[pc];
}

std::string noteName (int midiNote, bool useFlats, int naming)
{
    const int octave = midiNote / 12 - 1 + (naming == 0 ? 1 : 0);
    return pitchClassName (midiNote % 12, useFlats) + std::to_string (octave);
}

std::string noteLabel (int midiNote, bool useFlats, int naming)
{
    return std::to_string (midiNote) + " (" + noteName (midiNote, useFlats, naming) + ")";
}

const std::vector<MappingPreset>& mappingPresets()
{
    static const std::vector<MappingPreset> m = {
        { "General MIDI", { 36, 38, 39, 42, 46, 56, 54, 37, 45, 49, 51 } },
        { "Chromatic from 36", { 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46 } },
        { "Chromatic from 60", { 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70 } },
    };
    return m;
}

const char* defaultLaneName (int lane)
{
    static const char* n[] = { "Kick", "Snare", "Clap", "Closed Hat", "Open Hat", "Perc 1", "Perc 2", "Rimshot", "Tom", "Crash", "Ride" };
    return lane >= 0 && lane < L_NUM_DEFAULT ? n[lane] : "Custom";
}

std::vector<DrumLane> makeDefaultLanes (int mappingPreset)
{
    const auto& mp = mappingPresets();
    const auto& m = mp[(size_t) std::max (0, std::min ((int) mp.size() - 1, mappingPreset))];
    std::vector<DrumLane> lanes;
    for (int i = 0; i < L_NUM_DEFAULT; ++i)
    {
        DrumLane l;
        l.name = defaultLaneName (i);
        l.note = m.notes[i];
        lanes.push_back (l);
    }
    return lanes;
}

// ---------------------------------------------------------------------------------
const std::vector<GenrePreset>& genrePresets()
{
    // feel: 0 backbeat, 1 half-time, 2 four on floor, 3 breakbeat, 4 dembow, 5 afro, 6 shuffle, 7 jersey, 8 drill, 9 sparse
    // style: 0 balanced 1 flowing 2 simple 3 emotional 4 dark 5 dreamy 6 aggressive 7 atmospheric 8 bouncy 9 fast 10 arpeggiated 11 minimal
    // scale: 0 major 1 minor 2 harm.minor 5 min.pent 6 dorian 7 phrygian 9 mixolydian 11 blues
    static const std::vector<GenrePreset> g = {
        //  name            bpm key sc sty fl hd  lo  hi  chd prg  pref | mDen  mRst  mRep  mMov  mLeap mLen  mSwg  mVV | dDen dSwg dHum dVV  dGh  dSyn dHat dRol dFil dOpn dKck dSnr dPrc dTrp
        { "Trap",            140, 0, 1, 0,  1, 1, 55, 84, true, 3, .55f, .50f, .22f, .60f, .60f, .12f, .55f, .00f, .20f, .50f, .00f, .15f, .08f, .15f, .30f, .50f, .55f, .30f, .20f, .35f, .25f, .30f, .10f },
        { "Dark Trap",       140, 5, 7, 4,  1, 1, 48, 77, true, 5, .60f, .42f, .30f, .70f, .55f, .10f, .70f, .00f, .15f, .45f, .00f, .12f, .05f, .12f, .25f, .45f, .55f, .25f, .15f, .30f, .20f, .25f, .08f },
        { "Melodic Trap",    142, 6, 1, 3,  1, 1, 57, 86, true, 3, .70f, .55f, .20f, .55f, .65f, .20f, .65f, .00f, .20f, .45f, .00f, .15f, .08f, .15f, .30f, .45f, .60f, .20f, .20f, .30f, .20f, .30f, .10f },
        { "Drill",           143, 11, 1, 4, 8, 1, 50, 79, true, 5, .55f, .40f, .35f, .55f, .60f, .20f, .60f, .00f, .15f, .50f, .00f, .15f, .06f, .35f, .35f, .45f, .65f, .22f, .15f, .40f, .20f, .30f, .12f },
        { "UK Drill",        140, 1, 7, 4,  8, 1, 50, 80, true, 5, .60f, .38f, .35f, .55f, .60f, .22f, .60f, .00f, .15f, .50f, .00f, .15f, .05f, .30f, .40f, .55f, .70f, .22f, .12f, .45f, .20f, .30f, .35f },
        { "Rage",            150, 1, 1, 6,  1, 1, 58, 88, false, 3, .40f, .65f, .20f, .60f, .55f, .30f, .90f, .00f, .20f, .55f, .00f, .12f, .05f, .30f, .50f, .55f, .30f, .30f, .25f, .40f, .30f, .20f, .10f },
        { "Boom Bap",         90, 9, 6, 0,  0, 1, 52, 79, true, 4, .55f, .45f, .25f, .65f, .70f, .12f, .60f, .12f, .25f, .50f, .55f, .25f, .22f, .15f, .18f, .20f, .12f, .20f, .35f, .25f, .25f, .22f, .00f },
        { "Lo-fi Hip-Hop",    78, 0, 6, 1,  0, 0, 55, 81, true, 0, .60f, .35f, .35f, .45f, .75f, .10f, .85f, .20f, .12f, .35f, .45f, .35f, .14f, .12f, .10f, .15f, .06f, .15f, .30f, .20f, .15f, .15f, .00f },
        { "R&B",              72, 3, 1, 3,  1, 0, 55, 82, true, 3, .65f, .45f, .22f, .55f, .70f, .18f, .70f, .08f, .15f, .35f, .35f, .15f, .15f, .10f, .20f, .20f, .10f, .15f, .30f, .20f, .15f, .15f, .08f },
        { "Pop",             110, 0, 0, 0,  0, 0, 60, 84, true, 0, .60f, .55f, .20f, .60f, .60f, .20f, .75f, .00f, .15f, .50f, .00f, .10f, .08f, .20f, .20f, .30f, .10f, .15f, .25f, .20f, .20f, .20f, .00f },
        { "House",           124, 9, 5, 8,  2, 1, 55, 81, true, 4, .60f, .45f, .22f, .60f, .75f, .20f, .60f, .00f, .12f, .50f, .00f, .10f, .08f, .12f, .20f, .25f, .10f, .55f, .15f, .15f, .20f, .30f, .00f },
        { "Deep House",      122, 2, 6, 5,  2, 1, 53, 79, true, 4, .60f, .40f, .30f, .55f, .70f, .15f, .65f, .00f, .10f, .45f, .05f, .10f, .12f, .12f, .15f, .22f, .08f, .60f, .10f, .15f, .20f, .30f, .00f },
        { "Tech House",      126, 7, 5, 8,  2, 1, 48, 76, true, 4, .60f, .40f, .30f, .55f, .70f, .12f, .75f, .00f, .10f, .55f, .00f, .10f, .08f, .28f, .20f, .30f, .08f, .50f, .15f, .15f, .30f, .40f, .00f },
        { "Techno",          132, 9, 7, 11, 2, 1, 43, 72, false, 4, .55f, .60f, .30f, .70f, .55f, .10f, .90f, .00f, .10f, .55f, .00f, .06f, .10f, .15f, .22f, .30f, .10f, .55f, .10f, .15f, .15f, .35f, .00f },
        { "Afrobeat",        104, 7, 6, 8,  5, 1, 55, 82, true, 1, .60f, .50f, .25f, .65f, .55f, .20f, .60f, .10f, .15f, .50f, .15f, .25f, .20f, .20f, .18f, .20f, .15f, .15f, .35f, .30f, .20f, .50f, .15f },
        { "Amapiano",        112, 4, 6, 1,  6, 1, 53, 79, true, 3, .55f, .45f, .22f, .55f, .70f, .20f, .75f, .28f, .12f, .55f, .30f, .20f, .18f, .12f, .15f, .22f, .08f, .35f, .30f, .25f, .20f, .30f, .20f },
        { "Reggaeton",        95, 9, 1, 8,  4, 1, 55, 81, true, 3, .65f, .50f, .22f, .55f, .55f, .22f, .55f, .00f, .15f, .55f, .00f, .15f, .10f, .20f, .20f, .25f, .10f, .20f, .30f, .20f, .20f, .30f, .00f },
        { "Jersey Club",     140, 1, 1, 8,  7, 1, 55, 84, true, 3, .60f, .45f, .30f, .60f, .55f, .25f, .50f, .00f, .15f, .50f, .00f, .12f, .10f, .20f, .30f, .40f, .20f, .40f, .20f, .45f, .25f, .25f, .00f },
        { "Drum & Bass",     174, 0, 1, 9,  3, 1, 50, 84, true, 3, .50f, .55f, .22f, .60f, .60f, .20f, .50f, .00f, .15f, .35f, .00f, .12f, .10f, .15f, .35f, .50f, .15f, .30f, .20f, .30f, .30f, .20f, .00f },
        { "Ambient",          70, 2, 8, 7,  9, 0, 55, 88, true, 0, .55f, .30f, .62f, .30f, .85f, .10f, .90f, .00f, .15f, .15f, .00f, .20f, .05f, .05f, .10f, .05f, .00f, .00f, .10f, .05f, .10f, .05f, .00f },
    };
    return g;
}

void applyGenre (Project& p, int gi, bool keepKeyAndScale)
{
    const auto& all = genrePresets();
    gi = std::max (0, std::min ((int) all.size() - 1, gi));
    const auto& g = all[(size_t) gi];
    p.genre = gi;
    auto& m = p.mel;
    auto& d = p.drum;
    if (! keepKeyAndScale)
    {
        m.key = g.key;
        m.scale = g.scale;
    }
    m.style = g.style;
    m.minPitch = g.minPitch;
    m.maxPitch = g.maxPitch;
    m.chordAware = g.chordAware;
    m.progression = g.progression;
    m.chordPref = g.chordPref;
    m.density = g.mDensity;
    m.rest = g.mRest;
    m.repetition = g.mRep;
    m.movement = g.mMove;
    m.leap = g.mLeap;
    m.noteLength = g.mLen;
    m.swing = g.mSwing;
    m.velVar = g.mVelVar;
    m.chromatic = 0.f;

    d.feel = g.feel;
    d.hatDiv = g.hatDiv;
    d.density = g.dDensity;
    d.swing = g.dSwing;
    d.humanize = g.dHuman;
    d.velVar = g.dVelVar;
    d.ghost = g.dGhost;
    d.syncopation = g.dSync;
    d.hatComplexity = g.dHat;
    d.roll = g.dRoll;
    d.fill = g.dFill;
    d.openHat = g.dOpen;
    d.kickVar = g.dKick;
    d.snareVar = g.dSnare;
    d.percDensity = g.dPerc;
    d.tripletProb = g.dTriplet;
    p.pattern.melodySwing = m.swing;
    p.pattern.drumSwing = d.swing;
}
} // namespace mdf
