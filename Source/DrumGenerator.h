#pragma once
#include <vector>

#include "MelodyGenerator.h"
#include "PatternData.h"

namespace mdf
{
void sanitizeDrumParams (DrumParams& p);

// One bar-aligned region that a fill occupies
struct FillRegion
{
    int startStep, endStep; // absolute steps, endStep exclusive
};
std::vector<FillRegion> planFills (const DrumParams& p, int bars);

// Regenerates every lane that is not locked. Sets bars / sig / drumSwing.
void generateDrums (const DrumParams& p, Pattern& pat);
// Regenerates one lane (ignores the lane lock; callers decide). salt changes the result.
void generateDrumLane (const DrumParams& p, Pattern& pat, int lane, uint32_t salt = 0);
// Regenerates one lane with randomly perturbed settings
void randomizeDrumLane (const DrumParams& p, Pattern& pat, int lane, uint32_t seed);
// Modifies part of every unlocked lane while keeping the groove recognisable
void varyDrums (Pattern& pat, const DrumParams& p, float strength, uint32_t seed);
// sort events, clamp, remove duplicate ticks
void sanitizeDrums (Pattern& pat);
// accents / fill gaps derived from the drum pattern for melody coordination
CoordHints makeCoordHints (const Pattern& pat, float amount);

// helpers for editing
void addDrumEvent (DrumLane& lane, const DrumEvent& e); // replaces an event at the same tick
bool removeDrumEventAt (DrumLane& lane, int tick);
} // namespace mdf
