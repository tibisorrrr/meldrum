#include "PresetManager.h"

#include "ProjectState.h"

juce::File PresetManager::folder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("MelodyDrumForge").getChildFile ("Presets");
}

juce::String PresetManager::cleanName (const juce::String& name)
{
    juce::String out;
    for (auto c : name.trim())
        if (juce::CharacterFunctions::isLetterOrDigit (c) || c == ' ' || c == '_' || c == '-')
            out << juce::String::charToString (c);
    return out.trim().substring (0, 48);
}

juce::StringArray PresetManager::list()
{
    juce::StringArray names;
    for (const auto& f : folder().findChildFiles (juce::File::findFiles, false, "*.mdfpreset"))
        names.add (f.getFileNameWithoutExtension());
    names.sort (true);
    return names;
}

juce::String PresetManager::save (const juce::String& rawName, const mdf::Project& p)
{
    const auto name = cleanName (rawName);
    if (name.isEmpty())
        return "Type a preset name first (letters, numbers, spaces).";
    if (! folder().createDirectory())
        return "Could not create the preset folder.";
    const auto text = mdf::serializeProject (p);
    if (! folder().getChildFile (name + ".mdfpreset").replaceWithText (juce::String (text)))
        return "Could not write the preset file.";
    return {};
}

juce::String PresetManager::load (const juce::String& name, mdf::Project& out)
{
    const auto f = folder().getChildFile (cleanName (name) + ".mdfpreset");
    if (! f.existsAsFile())
        return "Preset not found.";
    std::string err;
    mdf::Project p;
    if (! mdf::deserializeProject (f.loadFileAsString().toStdString(), p, err))
        return "This preset file is damaged: " + juce::String (err);
    out = p;
    return {};
}

bool PresetManager::remove (const juce::String& name)
{
    return folder().getChildFile (cleanName (name) + ".mdfpreset").deleteFile();
}
