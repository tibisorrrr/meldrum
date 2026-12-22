#pragma once
// High level actions used by the UI buttons. They respect locks and keep one shared timeline.
#include "DrumGenerator.h"
#include "MelodyGenerator.h"
#include "PatternData.h"
#include "ProjectState.h"
#include "Theory.h"

namespace mdf
{
void resetProject (Project& p);
// melody and drums always share one length and one time signature
void setLength (Project& p, int bars);
void setTimeSig (Project& p, int sig);
void setDrumMapping (Project& p, int mappingPreset);
void setGenre (Project& p, int genre, bool keepKeyAndScale);

uint32_t effectiveMelodySeed (const Project& p);
uint32_t effectiveDrumSeed (const Project& p);

void generateAll (Project& p);        // honours both locks
void regenerateMelody (Project& p);   // honours the melody lock
void regenerateDrums (Project& p);    // honours drum lock and lane locks
void regenerateLane (Project& p, int lane);
void randomizeLane (Project& p, int lane, uint32_t entropy);
void makeVariation (Project& p, uint32_t entropy); // melody + drums, locked parts untouched
void newSeed (Project& p, uint32_t entropy);       // new random seeds (does not regenerate)

// lane editing helpers
void clearLane (Pattern& pat, int lane);
void clearAllDrums (Pattern& pat);
void shiftLane (Pattern& pat, int lane, int steps); // wraps around the pattern
void duplicateBar (Pattern& pat, int bar);          // copies the bar onto the next bar (drums + melody)
void copyBarToAll (Pattern& pat, int bar);
bool addCustomLane (Pattern& pat, const std::string& name, int note);
bool removeLane (Pattern& pat, int lane);           // only custom lanes can be removed
} // namespace mdf
