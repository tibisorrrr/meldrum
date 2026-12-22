#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "PatternData.h"

namespace mdf
{
enum class ExportKind { Melody, Drums, Combined };

// Standard MIDI File, format 1, 960 ticks per quarter note.
// Track 0: tempo + time signature. Then one named track per part (Melody / Drums).
// Swing, humanize offsets, triplets, rolls, mute/solo and channels are exactly what playback uses.
// Events with a probability below 100 % are evaluated for the first playback cycle (deterministic).
std::vector<uint8_t> buildMidiFile (const Project& project, ExportKind kind, double bpm);

// Minimal reader used by the tests (and handy for diagnostics)
struct ParsedNote
{
    int track = 0;
    uint32_t tick = 0;
    bool on = false;
    int channel = 0, note = 0, vel = 0;
};
struct ParsedMidi
{
    int format = -1, numTracks = 0, ppq = 0;
    uint32_t tempoMicros = 0;
    int tsNum = 0, tsDen = 0;
    std::vector<std::string> trackNames;
    std::vector<uint32_t> endTick; // per track, tick of end-of-track
    std::vector<ParsedNote> notes;
};
bool parseMidiFile (const std::vector<uint8_t>& data, ParsedMidi& out, std::string& error);
} // namespace mdf
