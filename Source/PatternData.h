#pragma once
// Plain data model shared by the generators, the playback engine, MIDI export and the UI.
// No JUCE dependency, so everything here can be unit-tested on any platform.
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace mdf
{
constexpr int kPPQ = 960;          // ticks per quarter note
constexpr int kStepTicks = 240;    // one sixteenth note
constexpr int kMaxBars = 16;
constexpr int kMaxLanes = 16;
constexpr int kMaxPlayEvents = 16384;

enum class TimeSig { FourFour = 0, ThreeFour = 1, SixEight = 2 };

struct TimeSigInfo
{
    int numerator, denominator, ticksPerBar, stepsPerBar;
};

inline TimeSigInfo timeSigInfo (TimeSig t)
{
    switch (t)
    {
        case TimeSig::ThreeFour: return { 3, 4, 3 * kPPQ, 12 };
        case TimeSig::SixEight:  return { 6, 8, 6 * (kPPQ / 2), 12 };
        default:                 return { 4, 4, 4 * kPPQ, 16 };
    }
}

// ---------------------------------------------------------------------------------
struct MelodyNote
{
    int tick = 0;     // start inside the pattern (0 .. totalTicks-1), before swing
    int length = 240; // ticks
    int pitch = 60;   // 0..127
    int vel = 100;    // 1..127
    bool operator== (const MelodyNote& o) const { return tick == o.tick && length == o.length && pitch == o.pitch && vel == o.vel; }
};

struct DrumEvent
{
    int tick = 0;    // grid position (any tick: sixteenths, 32nds, triplets...), before swing
    int offset = 0;  // humanize micro-timing, ticks (can be negative)
    int length = 120;
    int vel = 100;   // 1..127
    int prob = 100;  // 1..100 percent
    bool operator== (const DrumEvent& o) const { return tick == o.tick && offset == o.offset && length == o.length && vel == o.vel && prob == o.prob; }
};

struct DrumLane
{
    std::string name;
    int note = 36;
    bool enabled = true, mute = false, solo = false, locked = false, custom = false;
    std::vector<DrumEvent> events; // kept sorted by tick, at most one event per tick
};

enum LaneId { L_KICK = 0, L_SNARE, L_CLAP, L_CHAT, L_OHAT, L_PERC1, L_PERC2, L_RIM, L_TOM, L_CRASH, L_RIDE, L_NUM_DEFAULT };

struct Pattern
{
    int bars = 4;
    TimeSig sig = TimeSig::FourFour;
    float melodySwing = 0.f, drumSwing = 0.f; // 0..1, applied when playing / exporting
    std::vector<MelodyNote> melody;
    std::vector<DrumLane> lanes;
    bool melodyLocked = false, drumsLocked = false;

    int ticksPerBar() const { return timeSigInfo (sig).ticksPerBar; }
    int stepsPerBar() const { return timeSigInfo (sig).stepsPerBar; }
    int totalTicks() const { return bars * ticksPerBar(); }
    int totalSteps() const { return bars * stepsPerBar(); }
};

// ---------------------------------------------------------------------------------
// Settings that belong to the user, not to a musical idea
struct Settings
{
    int melodyChannel = 1, drumChannel = 10; // 1..16
    int drumMapping = 0;                     // index into mappingPresets()
    int noteNaming = 0;                      // 0: C5 = MIDI 60 (FL Studio), 1: C4 = MIDI 60
    int defaultBars = 4;
    float uiScale = 1.f;
    std::string exportDir;
    int tempoFallback = 120;
};

struct MelodyParams
{
    int key = 0;       // 0..11 (C..B)
    int scale = 1;     // see scaleDefs()
    bool useFlats = false;
    int bars = 4;      // 1,2,4,8,16
    int sig = 0;       // TimeSig
    int baseOctave = 4; // MIDI octave where C4 = 60 (internal convention)
    int minPitch = 48, maxPitch = 84;
    float density = 0.5f, variation = 0.3f, swing = 0.f, noteLength = 0.7f;
    float velocity = 0.78f, velVar = 0.2f, repetition = 0.6f, movement = 0.65f;
    float leap = 0.15f, chromatic = 0.f, rest = 0.2f;
    int style = 0;     // see styleNames()
    bool chordAware = false;
    int progression = 0;
    float chordPref = 0.6f;
    std::string customProgression; // roman numerals, used when progression == 6
    uint32_t seed = 1;
};

struct DrumParams
{
    int bars = 4;
    int sig = 0;
    int feel = 0;                  // see feelNames()
    float density = 0.5f, swing = 0.f, humanize = 0.2f, velVar = 0.2f, ghost = 0.2f, syncopation = 0.4f;
    float hatComplexity = 0.5f, roll = 0.2f, fill = 0.3f, openHat = 0.25f;
    float kickVar = 0.35f, snareVar = 0.2f, percDensity = 0.3f;
    int hatDiv = 1;                // 0: 8th, 1: 16th, 2: 32nd
    float tripletProb = 0.f, accent = 0.5f;
    int rollLength = 1;            // 0: half beat, 1: one beat, 2: two beats
    int rollPlacement = 0;         // 0: end of bar, 1: random, 2: end of phrase
    int rollShape = 1;             // 0 flat, 1 crescendo, 2 decrescendo
    int fillPosition = 0;          // 0 end of bar, 1 end of phrase, 2 final beat, 3 final half bar, 4 user step
    int fillStyle = 0;             // 0 snare roll, 1 tom fill, 2 hi-hat roll, 3 percussion, 4 transition
    int fillUserStep = 12;         // used when fillPosition == 4
    bool backbeatLock = false;     // never move/remove the backbeat
    bool clapWithSnare = true;
    bool percussion = true;
    uint32_t seed = 1;
};

enum class ChordQuality { Major, Minor };
struct Chord
{
    int root; // semitones above the key
    ChordQuality quality;
};

struct Project
{
    int version = 1;
    int mode = 2;          // 0 melody, 1 drums, 2 combined (main view)
    int genre = 0;
    uint32_t globalSeed = 1;
    bool useGlobalSeed = false;
    float coordination = 0.5f;
    float variationStrength = 0.35f;
    MelodyParams mel;
    DrumParams drum;
    Settings settings;
    Pattern pattern;
};

// ---------------------------------------------------------------------------------
// Events flattened for the audio thread
struct PlayEvent
{
    int tick = 0;      // absolute inside the pattern, swing + humanize applied
    int length = 120;
    uint8_t channel = 0; // 0..15
    uint8_t note = 60;
    uint8_t vel = 100;
    uint8_t prob = 100;
    uint32_t key = 0;  // stable id for deterministic probability
};

struct PlayPattern
{
    int totalTicks = 0;
    uint32_t seed = 1;
    int count = 0;
    bool overflow = false;
    std::vector<PlayEvent> events; // sorted by tick
};
} // namespace mdf
