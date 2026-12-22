#pragma once
#include <string>
#include <vector>

#include "PatternData.h"

namespace mdf
{
struct ScaleDef
{
    const char* name;
    std::vector<int> intervals;
};

const std::vector<ScaleDef>& scaleDefs();
const char* const* styleNames (int& count);
const char* const* feelNames (int& count);
const char* const* progressionNames (int& count);
const std::vector<Chord>& presetProgression (int index);
bool parseProgression (const std::string& text, int scaleIndex, std::vector<Chord>& out);
bool inScale (int pitch, int key, int scaleIndex);
std::string pitchClassName (int pc, bool useFlats);
// naming: 0 -> C5 = 60 (FL Studio), 1 -> C4 = 60
std::string noteName (int midiNote, bool useFlats, int naming);
std::string noteLabel (int midiNote, bool useFlats, int naming); // "36 (C3)"

struct MappingPreset
{
    const char* name;
    int notes[L_NUM_DEFAULT];
};
const std::vector<MappingPreset>& mappingPresets();
const char* defaultLaneName (int lane);
std::vector<DrumLane> makeDefaultLanes (int mappingPreset);

struct GenrePreset
{
    const char* name;
    int bpm;
    int key, scale, style, feel, hatDiv;
    int minPitch, maxPitch;
    bool chordAware;
    int progression;
    float chordPref;
    // melody
    float mDensity, mRest, mRep, mMove, mLeap, mLen, mSwing, mVelVar;
    // drums
    float dDensity, dSwing, dHuman, dVelVar, dGhost, dSync, dHat, dRoll, dFill, dOpen, dKick, dSnare, dPerc, dTriplet;
};
const std::vector<GenrePreset>& genrePresets();
void applyGenre (Project& p, int genreIndex, bool keepKeyAndScale);
} // namespace mdf
