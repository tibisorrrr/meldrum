#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>

#include <memory>
#include <vector>

#include "DrumGrid.h"
#include "MelodyView.h"
#include "ParamControl.h"
#include "PluginProcessor.h"

class ForgeEditor : public juce::AudioProcessorEditor,
                    public juce::DragAndDropContainer,
                    private juce::Timer
{
public:
    explicit ForgeEditor (ForgeProcessor&);
    ~ForgeEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    enum Tab { TabMelody = 0, TabDrums, TabCombined, TabPresets, TabSettings, NumTabs };
    class DragHandle;
    class StringList;

    void timerCallback() override;
    void refreshAll();
    void setTab (int t);
    void layoutGrid (std::vector<std::unique_ptr<ParamControl>>& v, juce::Rectangle<int> area, int cols);
    ParamControl* add (std::vector<std::unique_ptr<ParamControl>>& v, std::unique_ptr<ParamControl> c);
    void buildMelodyControls();
    void buildDrumControls();
    void buildCombinedControls();
    void buildSettingsControls();
    void buildPresetsTab();

    enum class Scope { Melody, Drums, All };
    Scope currentScope() const;
    void generate (bool newSeed);
    void variation();
    void exportMidi (int kind);
    void showError (const juce::String& title, const juce::String& message);
    void saveUserPreset();
    void loadUserPreset();
    void refreshUserPresets();
    juce::File makeTempMidi (int kind);

    ForgeProcessor& proc;
    int tab = TabCombined;
    int lastRevision = -1;
    bool keepKeyScale = false;

    juce::TextButton tabBtn[NumTabs];
    juce::TextButton generateBtn { "Generate" }, sameSeedBtn { "Same seed" }, varBtn { "Variation" }, undoBtn { "Undo" },
        redoBtn { "Redo" }, lockMel { "Lock melody" }, lockDrums { "Lock drums" }, exportBtn { "Export MIDI" };
    std::unique_ptr<DragHandle> dragHandle;
    juce::Label title, status;
    juce::TooltipWindow tooltips { this, 600 };

    MelodyView melodyView;
    DrumGrid drumGrid;

    std::vector<std::unique_ptr<ParamControl>> melCtl, drumCtl, combCtl, setCtl;
    juce::TextEditor customProg, globalSeedBox, exportDirBox, presetName;
    juce::Label customProgLabel, globalSeedLabel, exportDirLabel, helpLabel, genreHelp;
    juce::ToggleButton keepKeyToggle { "Keep my key and scale when applying a genre" };
    juce::TextButton exportDirBtn { "Choose..." }, mapExportBtn { "Save drum map" }, mapImportBtn { "Load drum map" },
        resetBtn { "Reset project" }, applyGenreBtn { "Apply genre" }, applyGenGenreBtn { "Apply genre + Generate" },
        savePresetBtn { "Save preset" }, loadPresetBtn { "Load preset" }, delPresetBtn { "Delete preset" },
        openFolderBtn { "Open preset folder" };
    std::unique_ptr<StringList> genreModel, userModel;
    juce::ListBox genreList, userList;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> contentArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ForgeEditor)
};
