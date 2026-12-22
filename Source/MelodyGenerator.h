#pragma once
#include <vector>

#include "PatternData.h"
#include "Theory.h"

namespace mdf
{
// Optional information from the drum pattern, used by combined generation.
struct CoordHints
{
    std::vector<float> accent;  // per step across the pattern, 0..1: how strongly drums hit here
    std::vector<char> leaveGap; // per step: 1 = a drum fill happens here, melody should rest
    float amount = 0.f;         // coordination control 0..1
};

// Makes parameters safe (valid ranges, valid pitch range, valid length)
void sanitizeMelodyParams (MelodyParams& p);

// All scale pitches inside [lo, hi]
std::vector<int> scalePitches (int key, int scale, int lo, int hi);

// Fills pattern.melody (and bars / sig / melodySwing). Deterministic for the same params.
void generateMelody (const MelodyParams& params, Pattern& pattern, const CoordHints* hints = nullptr);

// Changes a portion of the existing melody. strength 0..1
void varyMelody (Pattern& pattern, const MelodyParams& params, float strength, uint32_t seed);

// Sorts, clamps, removes duplicates and same-pitch overlaps, keeps notes inside the pattern
void sanitizeMelody (Pattern& pattern);

// chord tones as pitch classes (0..11) for the bar, restricted to the scale
std::vector<int> chordPitchClasses (const MelodyParams& p, const std::vector<Chord>& prog, int bar);
std::vector<Chord> progressionFor (const MelodyParams& p);
} // namespace mdf
