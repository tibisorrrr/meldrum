#pragma once
#include <juce_core/juce_core.h>

#include "PatternData.h"

// User presets: one small text file per preset in the user's application data folder.
class PresetManager
{
public:
    static juce::File folder();
    static juce::StringArray list();                                           // preset names, sorted
    static juce::String cleanName (const juce::String& name);                  // only letters, digits, space, _ and -
    static juce::String save (const juce::String& name, const mdf::Project& p); // returns error text, empty on success
    static juce::String load (const juce::String& name, mdf::Project& out);    // returns error text, empty on success
    static bool remove (const juce::String& name);
};
