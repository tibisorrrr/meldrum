#pragma once
#include <string>

#include "PatternData.h"

namespace mdf
{
constexpr int kStateVersion = 1;

// Text based, versioned state ("MDF_STATE <version>" followed by key=value lines).
// Unknown keys are ignored and missing keys keep their defaults, so older and newer files load safely.
std::string serializeProject (const Project& p);
bool deserializeProject (const std::string& text, Project& out, std::string& error);

// drum note mapping files ("MDF_MAP 1", then lane=note lines)
std::string serializeMapping (const Pattern& pat);
bool applyMapping (const std::string& text, Pattern& pat);
} // namespace mdf
