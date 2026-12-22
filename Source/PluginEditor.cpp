#include "PluginEditor.h"

#include "MidiExporter.h"
#include "PresetManager.h"
#include "Theme.h"

namespace
{
juce::StringArray fromList (const char* const* names, int count)
{
    juce::StringArray a;
    for (int i = 0; i < count; ++i) a.add (names[i]);
    return a;
}
juce::StringArray noteNames()
{
    juce::StringArray a;
    for (int i = 0; i < 12; ++i) a.add (juce::String (mdf::pitchClassName (i, false)));
    return a;
}
const int kBarChoices[] = { 1, 2, 4, 8, 16 };
int barsToIndex (int b) { for (int i = 0; i < 5; ++i) if (kBarChoices[i] == b) return i; return 2; }
} // namespace

// ------------------------------------------------------------------------------------------------
class ForgeEditor::StringList : public juce::ListBoxModel
{
public:
    juce::StringArray items;
    std::function<void (int)> onDouble;
    int getNumRows() override { return items.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (selected) g.fillAll (theme::accent.withAlpha (0.3f));
        g.setColour (theme::text);
        g.setFont (14.f);
        if (row < items.size()) g.drawText (items[row], 8, 0, w - 8, h, juce::Justification::centredLeft);
    }
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { if (onDouble) onDouble (row); }
};

class ForgeEditor::DragHandle : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit DragHandle (ForgeEditor& e) : owner (e) { setTooltip ("Drag this onto a track in your DAW (or a folder) to drop the MIDI file"); }
    void paint (juce::Graphics& g) override
    {
        g.setColour (theme::accent.withAlpha (0.2f));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.f);
        g.setColour (theme::accent);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 4.f, 1.f);
        g.setColour (theme::text);
        g.setFont (13.f);
        g.drawText ("Drag MIDI", getLocalBounds(), juce::Justification::centred);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.getDistanceFromDragStart() < 8 || dragging)
            return;
        const auto kind = owner.currentScope() == Scope::Melody ? 0 : owner.currentScope() == Scope::Drums ? 1 : 2;
        const auto f = owner.makeTempMidi (kind);
        if (f == juce::File())
            return;
        dragging = true;
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this, [this] { dragging = false; });
    }
    void mouseUp (const juce::MouseEvent&) override { dragging = false; }

private:
    ForgeEditor& owner;
    bool dragging = false;
};

// ------------------------------------------------------------------------------------------------
ForgeEditor::ForgeEditor (ForgeProcessor& p)
    : juce::AudioProcessorEditor (&p), proc (p), melodyView (p), drumGrid (p)
{
    setResizable (true, true);
    setResizeLimits (960, 640, 1900, 1200);
    setSize (1120, 760);

    title.setText ("Melody and Drum Forge", juce::dontSendNotification);
    title.setFont (juce::Font (juce::FontOptions (20.f, juce::Font::bold)));
    title.setColour (juce::Label::textColourId, theme::text);
    addAndMakeVisible (title);
    status.setColour (juce::Label::textColourId, theme::textDim);
    status.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (status);

    const char* tabNames[] = { "Melody", "Drums", "Combined", "Presets", "Settings" };
    for (int i = 0; i < NumTabs; ++i)
    {
        tabBtn[i].setButtonText (tabNames[i]);
        tabBtn[i].setClickingTogglesState (false);
        tabBtn[i].onClick = [this, i] { setTab (i); };
        addAndMakeVisible (tabBtn[i]);
    }
    for (auto* b : { &generateBtn, &sameSeedBtn, &varBtn, &undoBtn, &redoBtn, &lockMel, &lockDrums, &exportBtn })
        addAndMakeVisible (*b);
    dragHandle = std::make_unique<DragHandle> (*this);
    addAndMakeVisible (*dragHandle);

    generateBtn.setTooltip ("New random seed, then generate (respects the locks)");
    sameSeedBtn.setTooltip ("Generate again with the same seed (use after changing a setting)");
    varBtn.setTooltip ("Change part of the pattern but keep it recognisable");
    lockMel.setTooltip ("Locked melody is never replaced by Generate");
    lockDrums.setTooltip ("Locked drums are never replaced by Generate");
    generateBtn.onClick = [this] { generate (true); };
    sameSeedBtn.onClick = [this] { generate (false); };
    varBtn.onClick = [this] { variation(); };
    undoBtn.onClick = [this] { proc.undo(); };
    redoBtn.onClick = [this] { proc.redo(); };
    lockMel.onClick = [this] { proc.edit ([] (mdf::Project& q) { q.pattern.melodyLocked = ! q.pattern.melodyLocked; }, false); };
    lockDrums.onClick = [this] { proc.edit ([] (mdf::Project& q) { q.pattern.drumsLocked = ! q.pattern.drumsLocked; }, false); };
    exportBtn.onClick = [this]
    {
        juce::PopupMenu m;
        m.addItem (1, "Melody only");
        m.addItem (2, "Drums only");
        m.addItem (3, "Melody + drums (2 tracks)");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&exportBtn), [this] (int r) { if (r > 0) exportMidi (r == 1 ? 0 : r == 2 ? 1 : 2); });
    };

    addAndMakeVisible (melodyView);
    addAndMakeVisible (drumGrid);
    buildMelodyControls();
    buildDrumControls();
    buildCombinedControls();
    buildSettingsControls();
    buildPresetsTab();

    setTab (proc.snapshot().mode == 0 ? TabMelody : proc.snapshot().mode == 1 ? TabDrums : TabCombined);
    refreshAll();
    startTimerHz (30);
}

ForgeEditor::~ForgeEditor() { stopTimer(); }

ParamControl* ForgeEditor::add (std::vector<std::unique_ptr<ParamControl>>& v, std::unique_ptr<ParamControl> c)
{
    addChildComponent (*c);
    v.push_back (std::move (c));
    return v.back().get();
}

#define SL(vec, name, expr, lo, hi, step, pct)                                                                                   \
    add (vec, std::make_unique<ParamControl> (proc, ParamControl::Kind::Slider, name, [] (const mdf::Project& p) { return (double) (expr); }, \
                                              [] (mdf::Project& p, double v) { expr = (decltype (expr)) v; }))->range (lo, hi, step, pct)
#define CB(vec, name, getexpr, setstmt, itemsArr, undo)                                                                          \
    add (vec, std::make_unique<ParamControl> (proc, ParamControl::Kind::Combo, name, [] (const mdf::Project& p) { return (double) (getexpr); }, \
                                              [] (mdf::Project& p, double v) { const int i = (int) std::lround (v); setstmt; }, undo))->items (itemsArr)
#define TG(vec, name, expr)                                                                                                       \
    add (vec, std::make_unique<ParamControl> (proc, ParamControl::Kind::Toggle, name, [] (const mdf::Project& p) { return (double) (expr); }, \
                                              [] (mdf::Project& p, double v) { expr = v > 0.5; }))

void ForgeEditor::buildMelodyControls()
{
    int n = 0;
    const auto scales = [] { juce::StringArray a; for (auto& s : mdf::scaleDefs()) a.add (s.name); return a; }();
    CB (melCtl, "Key", p.mel.key, p.mel.key = i, noteNames(), false);
    CB (melCtl, "Scale", p.mel.scale, p.mel.scale = i, scales, false);
    { int c; auto s = mdf::styleNames (c); CB (melCtl, "Style", p.mel.style, p.mel.style = i, fromList (s, c), false); }
    CB (melCtl, "Length (bars)", barsToIndex (p.pattern.bars), mdf::setLength (p, kBarChoices[juce::jlimit (0, 4, i)]), juce::StringArray ("1", "2", "4", "8", "16"), true)->tip ("Changes melody and drums together");
    CB (melCtl, "Time signature", (int) p.pattern.sig, mdf::setTimeSig (p, i), juce::StringArray ("4/4", "3/4", "6/8"), true)->tip ("Changes melody and drums together");
    SL (melCtl, "Lowest note", p.mel.minPitch, 0, 120, 1, false);
    SL (melCtl, "Highest note", p.mel.maxPitch, 12, 127, 1, false);
    SL (melCtl, "Density", p.mel.density, 0.0, 1.0, 0.01, true);
    SL (melCtl, "Rests", p.mel.rest, 0.0, 1.0, 0.01, true);
    SL (melCtl, "Repetition", p.mel.repetition, 0.0, 1.0, 0.01, true);
    SL (melCtl, "Motif variation", p.mel.variation, 0.0, 1.0, 0.01, true);
    SL (melCtl, "Stepwise movement", p.mel.movement, 0.0, 1.0, 0.01, true);
    SL (melCtl, "Leaps", p.mel.leap, 0.0, 1.0, 0.01, true);
    SL (melCtl, "Chromatic notes", p.mel.chromatic, 0.0, 1.0, 0.01, true);
    SL (melCtl, "Note length", p.mel.noteLength, 0.0, 1.0, 0.01, true);
    SL (melCtl, "Velocity", p.mel.velocity, 0.0, 1.0, 0.01, true);
    SL (melCtl, "Velocity variation", p.mel.velVar, 0.0, 1.0, 0.01, true);
    add (melCtl, std::make_unique<ParamControl> (proc, ParamControl::Kind::Slider, "Swing", [] (const mdf::Project& p) { return (double) p.mel.swing; },
                                                 [] (mdf::Project& p, double v) { p.mel.swing = (float) v; p.pattern.melodySwing = (float) v; }))->range (0, 1, 0.01, true);
    TG (melCtl, "Follow chords", p.mel.chordAware);
    { int c; auto s = mdf::progressionNames (c); CB (melCtl, "Progression", p.mel.progression, p.mel.progression = i, fromList (s, c), false); }
    SL (melCtl, "Chord tone preference", p.mel.chordPref, 0.0, 1.0, 0.01, true);
    TG (melCtl, "Use flat note names", p.mel.useFlats);
    (void) n;

    customProgLabel.setText ("Custom progression (when Progression = Custom), e.g.  i VI III VII", juce::dontSendNotification);
    customProgLabel.setColour (juce::Label::textColourId, theme::textDim);
    addChildComponent (customProgLabel);
    customProg.setTextToShowWhenEmpty ("i VI III VII", theme::textDim);
    customProg.onTextChange = [this]
    {
        const auto t = customProg.getText().toStdString();
        proc.edit ([t] (mdf::Project& q) { q.mel.customProgression = t; }, false);
    };
    addChildComponent (customProg);
}

void ForgeEditor::buildDrumControls()
{
    { int c; auto s = mdf::feelNames (c); CB (drumCtl, "Feel", p.drum.feel, p.drum.feel = i, fromList (s, c), false); }
    CB (drumCtl, "Hi-hat grid", p.drum.hatDiv, p.drum.hatDiv = i, juce::StringArray ("8th", "16th", "32nd"), false);
    SL (drumCtl, "Density", p.drum.density, 0.0, 1.0, 0.01, true);
    add (drumCtl, std::make_unique<ParamControl> (proc, ParamControl::Kind::Slider, "Swing", [] (const mdf::Project& p) { return (double) p.drum.swing; },
                                                  [] (mdf::Project& p, double v) { p.drum.swing = (float) v; p.pattern.drumSwing = (float) v; }))->range (0, 1, 0.01, true);
    SL (drumCtl, "Humanize", p.drum.humanize, 0.0, 1.0, 0.01, true);
    SL (drumCtl, "Velocity variation", p.drum.velVar, 0.0, 1.0, 0.01, true);
    SL (drumCtl, "Ghost notes", p.drum.ghost, 0.0, 1.0, 0.01, true);
    SL (drumCtl, "Syncopation", p.drum.syncopation, 0.0, 1.0, 0.01, true);
    SL (drumCtl, "Hi-hat complexity", p.drum.hatComplexity, 0.0, 1.0, 0.01, true);
    SL (drumCtl, "Open hats", p.drum.openHat, 0.0, 1.0, 0.01, true);
    SL (drumCtl, "Kick variation", p.drum.kickVar, 0.0, 1.0, 0.01, true);
    SL (drumCtl, "Snare variation", p.drum.snareVar, 0.0, 1.0, 0.01, true);
    SL (drumCtl, "Percussion", p.drum.percDensity, 0.0, 1.0, 0.01, true);
    SL (drumCtl, "Triplets", p.drum.tripletProb, 0.0, 1.0, 0.01, true);
    SL (drumCtl, "Accent", p.drum.accent, 0.0, 1.0, 0.01, true);
    SL (drumCtl, "Rolls", p.drum.roll, 0.0, 1.0, 0.01, true);
    CB (drumCtl, "Roll length", p.drum.rollLength, p.drum.rollLength = i, juce::StringArray ("Half beat", "One beat", "Two beats"), false);
    CB (drumCtl, "Roll placement", p.drum.rollPlacement, p.drum.rollPlacement = i, juce::StringArray ("End of bar", "Random", "End of phrase"), false);
    CB (drumCtl, "Roll shape", p.drum.rollShape, p.drum.rollShape = i, juce::StringArray ("Flat", "Crescendo", "Decrescendo"), false);
    SL (drumCtl, "Fills", p.drum.fill, 0.0, 1.0, 0.01, true);
    CB (drumCtl, "Fill position", p.drum.fillPosition, p.drum.fillPosition = i, juce::StringArray ("End of bar", "End of phrase", "Final beat", "Final half bar", "Chosen step"), false);
    CB (drumCtl, "Fill style", p.drum.fillStyle, p.drum.fillStyle = i, juce::StringArray ("Snare roll", "Tom fill", "Hi-hat roll", "Percussion", "Transition"), false);
    SL (drumCtl, "Fill step", p.drum.fillUserStep, 1, 16, 1, false);
    TG (drumCtl, "Lock the backbeat", p.drum.backbeatLock);
    TG (drumCtl, "Clap with snare", p.drum.clapWithSnare);
    TG (drumCtl, "Percussion lanes", p.drum.percussion);
}

void ForgeEditor::buildCombinedControls()
{
    juce::StringArray genres;
    for (auto& g : mdf::genrePresets()) genres.add (g.name);
    add (combCtl, std::make_unique<ParamControl> (proc, ParamControl::Kind::Combo, "Genre", [] (const mdf::Project& p) { return (double) p.genre; },
                                                  [this] (mdf::Project& p, double v) { mdf::setGenre (p, (int) std::lround (v), keepKeyScale); }, true))
        ->items (genres)
        ->tip ("Sets tempo hint, key, scale, style and groove. Press Generate afterwards.");
    CB (combCtl, "Key", p.mel.key, p.mel.key = i, noteNames(), false);
    CB (combCtl, "Scale", p.mel.scale, p.mel.scale = i, [] { juce::StringArray a; for (auto& s : mdf::scaleDefs()) a.add (s.name); return a; }(), false);
    { int c; auto s = mdf::styleNames (c); CB (combCtl, "Melody style", p.mel.style, p.mel.style = i, fromList (s, c), false); }
    { int c; auto s = mdf::feelNames (c); CB (combCtl, "Drum feel", p.drum.feel, p.drum.feel = i, fromList (s, c), false); }
    CB (combCtl, "Length (bars)", barsToIndex (p.pattern.bars), mdf::setLength (p, kBarChoices[juce::jlimit (0, 4, i)]), juce::StringArray ("1", "2", "4", "8", "16"), true);
    CB (combCtl, "Time signature", (int) p.pattern.sig, mdf::setTimeSig (p, i), juce::StringArray ("4/4", "3/4", "6/8"), true);
    SL (combCtl, "Drums guide melody", p.coordination, 0.0, 1.0, 0.01, true);
    SL (combCtl, "Variation strength", p.variationStrength, 0.0, 1.0, 0.01, true);
    SL (combCtl, "Melody density", p.mel.density, 0.0, 1.0, 0.01, true);
    SL (combCtl, "Drum density", p.drum.density, 0.0, 1.0, 0.01, true);
    TG (combCtl, "Use one seed for everything", p.useGlobalSeed);

    globalSeedLabel.setText ("Seed", juce::dontSendNotification);
    globalSeedLabel.setColour (juce::Label::textColourId, theme::textDim);
    addChildComponent (globalSeedLabel);
    globalSeedBox.setInputRestrictions (10, "0123456789");
    globalSeedBox.onReturnKey = globalSeedBox.onFocusLost = [this]
    {
        const auto v = (uint32_t) juce::jlimit<juce::int64> (0, 4294967295LL, globalSeedBox.getText().getLargeIntValue());
        proc.edit ([v] (mdf::Project& q) { q.globalSeed = v; }, false);
    };
    addChildComponent (globalSeedBox);
}

void ForgeEditor::buildSettingsControls()
{
    SL (setCtl, "Melody MIDI channel", p.settings.melodyChannel, 1, 16, 1, false);
    SL (setCtl, "Drum MIDI channel", p.settings.drumChannel, 1, 16, 1, false);
    CB (setCtl, "Drum note map", p.settings.drumMapping, mdf::setDrumMapping (p, i), [] { juce::StringArray a; for (auto& m : mdf::mappingPresets()) a.add (m.name); return a; }(), false);
    CB (setCtl, "Note names", p.settings.noteNaming, p.settings.noteNaming = i, juce::StringArray ("C5 = MIDI 60 (FL Studio)", "C4 = MIDI 60"), false);
    CB (setCtl, "Default length", barsToIndex (p.settings.defaultBars), p.settings.defaultBars = kBarChoices[juce::jlimit (0, 4, i)], juce::StringArray ("1 bar", "2 bars", "4 bars", "8 bars", "16 bars"), false);
    SL (setCtl, "Tempo if host has none", p.settings.tempoFallback, 40, 240, 1, false);
    add (setCtl, std::make_unique<ParamControl> (proc, ParamControl::Kind::Combo, "Window size", [] (const mdf::Project& p) { return p.settings.uiScale < 0.9f ? 0.0 : p.settings.uiScale < 1.1f ? 1.0 : p.settings.uiScale < 1.4f ? 2.0 : 3.0; },
                                                 [] (mdf::Project& p, double v) { const float s[] = { 0.8f, 1.f, 1.25f, 1.5f }; p.settings.uiScale = s[juce::jlimit (0, 3, (int) std::lround (v))]; }))
        ->items (juce::StringArray ("80%", "100%", "125%", "150%"))
        ->onChanged = [this]
    {
        juce::Component::SafePointer<ForgeEditor> safe (this);
        juce::MessageManager::callAsync ([safe]
        {
            if (safe != nullptr)
                safe->setScaleFactor (safe->proc.snapshot().settings.uiScale);
        });
    };

    exportDirLabel.setText ("Default export folder", juce::dontSendNotification);
    exportDirLabel.setColour (juce::Label::textColourId, theme::textDim);
    addChildComponent (exportDirLabel);
    exportDirBox.onReturnKey = exportDirBox.onFocusLost = [this]
    {
        const auto t = exportDirBox.getText().toStdString();
        proc.edit ([t] (mdf::Project& q) { q.settings.exportDir = t; }, false);
    };
    addChildComponent (exportDirBox);
    exportDirBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose the default export folder", juce::File (exportDirBox.getText()));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f != juce::File())
            {
                const auto path = f.getFullPathName().toStdString();
                proc.edit ([path] (mdf::Project& q) { q.settings.exportDir = path; }, false);
            }
        });
    };
    addChildComponent (exportDirBtn);

    mapExportBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Save drum note map", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("drum map.mdfmap"), "*.mdfmap");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [this] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f == juce::File()) return;
            const auto text = mdf::serializeMapping (proc.snapshot().pattern);
            if (! f.replaceWithText (juce::String (text)))
                showError ("Could not save", "The drum map could not be written to " + f.getFullPathName());
        });
    };
    mapImportBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Load drum note map", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.mdfmap");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f == juce::File()) return;
            const auto text = f.loadFileAsString().toStdString();
            bool ok = false;
            proc.edit ([&] (mdf::Project& q) { ok = mdf::applyMapping (text, q.pattern); }, true);
            if (! ok) showError ("Could not load", "This is not a valid drum map file.");
        });
    };
    resetBtn.onClick = [this]
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon).withTitle ("Reset project")
                                          .withMessage ("Throw away the current melody and drums and start again? (You can undo this.)")
                                          .withButton ("Reset").withButton ("Cancel"),
                                      [this] (int r) { if (r == 1) proc.edit ([] (mdf::Project& q) { mdf::resetProject (q); mdf::generateAll (q); }, true); });
    };
    for (auto* b : { &mapExportBtn, &mapImportBtn, &resetBtn }) addChildComponent (*b);

    helpLabel.setText ("Using it in FL Studio:\n"
                       "1. Add this plugin to a channel rack slot, then open its plugin settings (gear icon) > Settings tab, and set the MIDI output port to a number, for example 1.\n"
                       "2. Add your synth, open its Settings tab and set its MIDI input port to the same number.\n"
                       "3. Press play in FL Studio. The plugin sends its notes to the synth. Use Export MIDI or Drag MIDI to keep a pattern as a normal piano roll clip.\n"
                       "Melody uses MIDI channel 1 and drums use channel 10 by default. Change them above if your instruments listen on other channels.",
                       juce::dontSendNotification);
    helpLabel.setColour (juce::Label::textColourId, theme::textDim);
    helpLabel.setJustificationType (juce::Justification::topLeft);
    addChildComponent (helpLabel);
}

void ForgeEditor::buildPresetsTab()
{
    genreModel = std::make_unique<StringList>();
    for (auto& g : mdf::genrePresets())
        genreModel->items.add (juce::String (g.name) + "   (" + juce::String (g.bpm) + " BPM)");
    genreList.setModel (genreModel.get());
    genreList.setColour (juce::ListBox::backgroundColourId, theme::panel);
    genreModel->onDouble = [this] (int row)
    {
        proc.edit ([row, k = keepKeyScale] (mdf::Project& q) { mdf::setGenre (q, row, k); mdf::generateAll (q); }, true);
    };
    userModel = std::make_unique<StringList>();
    userList.setModel (userModel.get());
    userList.setColour (juce::ListBox::backgroundColourId, theme::panel);
    userModel->onDouble = [this] (int) { loadUserPreset(); };
    refreshUserPresets();
    for (auto* c : { (juce::Component*) &genreList, (juce::Component*) &userList, (juce::Component*) &keepKeyToggle, (juce::Component*) &applyGenreBtn,
                     (juce::Component*) &applyGenGenreBtn, (juce::Component*) &savePresetBtn, (juce::Component*) &loadPresetBtn,
                     (juce::Component*) &delPresetBtn, (juce::Component*) &openFolderBtn, (juce::Component*) &presetName, (juce::Component*) &genreHelp })
        addChildComponent (*c);
    genreHelp.setText ("Genres (double-click to apply and generate).   Your presets are on the right.", juce::dontSendNotification);
    genreHelp.setColour (juce::Label::textColourId, theme::textDim);
    keepKeyToggle.setColour (juce::ToggleButton::textColourId, theme::text);
    keepKeyToggle.onClick = [this] { keepKeyScale = keepKeyToggle.getToggleState(); };
    applyGenreBtn.onClick = [this]
    {
        const int row = genreList.getSelectedRow();
        if (row >= 0) proc.edit ([row, k = keepKeyScale] (mdf::Project& q) { mdf::setGenre (q, row, k); }, true);
    };
    applyGenGenreBtn.onClick = [this]
    {
        const int row = genreList.getSelectedRow();
        if (row >= 0) proc.edit ([row, k = keepKeyScale] (mdf::Project& q) { mdf::setGenre (q, row, k); mdf::generateAll (q); }, true);
    };
    presetName.setTextToShowWhenEmpty ("Preset name", theme::textDim);
    savePresetBtn.onClick = [this] { saveUserPreset(); };
    loadPresetBtn.onClick = [this] { loadUserPreset(); };
    delPresetBtn.onClick = [this]
    {
        const int row = userList.getSelectedRow();
        if (row >= 0 && row < userModel->items.size())
        {
            PresetManager::remove (userModel->items[row]);
            refreshUserPresets();
        }
    };
    openFolderBtn.onClick = [] { PresetManager::folder().createDirectory(); PresetManager::folder().revealToUser(); };
}

void ForgeEditor::refreshUserPresets()
{
    userModel->items = PresetManager::list();
    userList.updateContent();
    userList.repaint();
}

void ForgeEditor::saveUserPreset()
{
    const auto err = PresetManager::save (presetName.getText(), proc.snapshot());
    if (err.isNotEmpty()) showError ("Could not save the preset", err);
    else refreshUserPresets();
}

void ForgeEditor::loadUserPreset()
{
    const int row = userList.getSelectedRow();
    if (row < 0 || row >= userModel->items.size()) return;
    mdf::Project p;
    const auto err = PresetManager::load (userModel->items[row], p);
    if (err.isNotEmpty()) { showError ("Could not load the preset", err); return; }
    proc.edit ([&] (mdf::Project& q) { const auto keep = q.settings; q = p; q.settings = keep; }, true);
}

// ------------------------------------------------------------------------------------------------
ForgeEditor::Scope ForgeEditor::currentScope() const
{
    return tab == TabMelody ? Scope::Melody : tab == TabDrums ? Scope::Drums : Scope::All;
}

void ForgeEditor::generate (bool freshSeed)
{
    const auto scope = currentScope();
    const auto e = ForgeProcessor::newEntropy();
    proc.edit ([=] (mdf::Project& p)
    {
        if (freshSeed)
        {
            if (p.useGlobalSeed) p.globalSeed = e;
            if (scope != Scope::Drums) p.mel.seed = e | 1u;
            if (scope != Scope::Melody) p.drum.seed = (e * 2654435761u + 12345u) | 1u;
        }
        if (scope == Scope::Melody) mdf::regenerateMelody (p);
        else if (scope == Scope::Drums) mdf::regenerateDrums (p);
        else mdf::generateAll (p);
    }, true);
}

void ForgeEditor::variation()
{
    const auto scope = currentScope();
    const auto e = ForgeProcessor::newEntropy();
    proc.edit ([=] (mdf::Project& p)
    {
        if (scope == Scope::All) { mdf::makeVariation (p, e); return; }
        auto copy = p;
        mdf::makeVariation (copy, e);
        if (scope == Scope::Melody && ! p.pattern.melodyLocked) p.pattern.melody = copy.pattern.melody;
        if (scope == Scope::Drums && ! p.pattern.drumsLocked)
            for (size_t i = 0; i < p.pattern.lanes.size() && i < copy.pattern.lanes.size(); ++i)
                if (! p.pattern.lanes[i].locked) p.pattern.lanes[i].events = copy.pattern.lanes[i].events;
    }, true);
}

void ForgeEditor::showError (const juce::String& t, const juce::String& m)
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, t, m);
}

juce::File ForgeEditor::makeTempMidi (int kind)
{
    const char* names[] = { "Melody", "Drums", "Melody and Drums" };
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("MelodyDrumForge");
    const auto f = dir.getChildFile (juce::String ("Forge ") + names[kind] + " " + juce::String (juce::Time::getCurrentTime().toMilliseconds() % 100000) + ".mid");
    const auto err = proc.exportToFile (f, kind);
    if (err.isNotEmpty()) { showError ("Could not export", err); return {}; }
    return f;
}

void ForgeEditor::exportMidi (int kind)
{
    const char* names[] = { "Forge Melody.mid", "Forge Drums.mid", "Forge Melody and Drums.mid" };
    const auto dirText = proc.snapshot().settings.exportDir;
    juce::File dir { juce::String (dirText) };
    if (dirText.empty() || ! dir.isDirectory())
        dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    chooser = std::make_unique<juce::FileChooser> ("Export MIDI file", dir.getChildFile (names[kind]), "*.mid");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [this, kind] (const juce::FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f == juce::File()) return;
        if (! f.hasFileExtension ("mid")) f = f.withFileExtension ("mid");
        const auto err = proc.exportToFile (f, kind);
        if (err.isNotEmpty()) { showError ("Could not export", err); return; }
        const auto folder = f.getParentDirectory().getFullPathName().toStdString();
        proc.edit ([folder] (mdf::Project& q) { q.settings.exportDir = folder; }, false);
    });
}

// ------------------------------------------------------------------------------------------------
void ForgeEditor::setTab (int t)
{
    tab = t;
    if (t <= TabCombined)
    {
        const int mode = t == TabMelody ? 0 : t == TabDrums ? 1 : 2;
        proc.edit ([mode] (mdf::Project& q) { q.mode = mode; }, false);
    }
    const bool mel = t == TabMelody, dr = t == TabDrums, comb = t == TabCombined, pre = t == TabPresets, set = t == TabSettings;
    melodyView.setVisible (mel || comb);
    drumGrid.setVisible (dr || comb);
    for (auto& c : melCtl) c->setVisible (mel);
    for (auto& c : drumCtl) c->setVisible (dr);
    for (auto& c : combCtl) c->setVisible (comb);
    for (auto& c : setCtl) c->setVisible (set);
    customProg.setVisible (mel);
    customProgLabel.setVisible (mel);
    globalSeedBox.setVisible (comb);
    globalSeedLabel.setVisible (comb);
    for (auto* c : { (juce::Component*) &exportDirLabel, (juce::Component*) &exportDirBox, (juce::Component*) &exportDirBtn, (juce::Component*) &mapExportBtn,
                     (juce::Component*) &mapImportBtn, (juce::Component*) &resetBtn, (juce::Component*) &helpLabel })
        c->setVisible (set);
    for (auto* c : { (juce::Component*) &genreList, (juce::Component*) &userList, (juce::Component*) &keepKeyToggle, (juce::Component*) &applyGenreBtn,
                     (juce::Component*) &applyGenGenreBtn, (juce::Component*) &savePresetBtn, (juce::Component*) &loadPresetBtn,
                     (juce::Component*) &delPresetBtn, (juce::Component*) &openFolderBtn, (juce::Component*) &presetName, (juce::Component*) &genreHelp })
        c->setVisible (pre);
    for (int i = 0; i < NumTabs; ++i)
        tabBtn[i].setColour (juce::TextButton::buttonColourId, i == t ? theme::accent.darker (0.4f) : theme::panelHi);
    const bool musicTab = t <= TabCombined;
    for (auto* b : { &generateBtn, &sameSeedBtn, &varBtn })
        b->setEnabled (musicTab);
    resized();
    repaint();
}

void ForgeEditor::layoutGrid (std::vector<std::unique_ptr<ParamControl>>& v, juce::Rectangle<int> area, int cols)
{
    if (v.empty()) return;
    const int rows = ((int) v.size() + cols - 1) / cols;
    const int cw = area.getWidth() / cols;
    const int rh = juce::jlimit (22, 30, area.getHeight() / juce::jmax (1, rows));
    for (size_t i = 0; i < v.size(); ++i)
        v[i]->setBounds (area.getX() + ((int) i / rows) * cw + 4, area.getY() + ((int) i % rows) * rh, cw - 12, rh - 2);
}

void ForgeEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::bg);
    g.setColour (theme::panel);
    g.fillRect (contentArea);
}

void ForgeEditor::resized()
{
    auto r = getLocalBounds().reduced (8);
    auto top = r.removeFromTop (34);
    title.setBounds (top.removeFromLeft (250));
    for (int i = 0; i < NumTabs; ++i)
        tabBtn[i].setBounds (top.removeFromLeft (92).reduced (2));
    status.setBounds (top);
    r.removeFromTop (4);
    auto bar = r.removeFromTop (30);
    int x = bar.getX();
    auto put = [&] (juce::Component& c, int w) { c.setBounds (x, bar.getY(), w, bar.getHeight()); x += w + 6; };
    put (generateBtn, 90); put (sameSeedBtn, 90); put (varBtn, 90); put (undoBtn, 60); put (redoBtn, 60);
    put (lockMel, 100); put (lockDrums, 100); put (exportBtn, 100); put (*dragHandle, 100);
    r.removeFromTop (6);
    contentArea = r;
    auto c = r.reduced (6);

    if (tab == TabMelody)
    {
        auto left = c.removeFromLeft (juce::jmin (380, c.getWidth() / 3));
        auto lower = left.removeFromBottom (50);
        layoutGrid (melCtl, left, 1);
        customProgLabel.setBounds (lower.removeFromTop (20));
        customProg.setBounds (lower.removeFromTop (24));
        melodyView.setBounds (c.withTrimmedLeft (6));
    }
    else if (tab == TabDrums)
    {
        const int paramH = juce::jmin (230, c.getHeight() / 3);
        auto params = c.removeFromBottom (paramH);
        drumGrid.setBounds (c.withTrimmedBottom (6));
        layoutGrid (drumCtl, params, 4);
    }
    else if (tab == TabCombined)
    {
        auto left = c.removeFromLeft (juce::jmin (330, c.getWidth() / 3));
        auto lower = left.removeFromBottom (30);
        layoutGrid (combCtl, left, 1);
        globalSeedLabel.setBounds (lower.removeFromLeft (50));
        globalSeedBox.setBounds (lower.reduced (0, 3));
        auto right = c.withTrimmedLeft (6);
        melodyView.setBounds (right.removeFromTop (right.getHeight() * 42 / 100));
        right.removeFromTop (6);
        drumGrid.setBounds (right);
    }
    else if (tab == TabPresets)
    {
        auto top = c.removeFromTop (24);
        genreHelp.setBounds (top);
        auto leftHalf = c.removeFromLeft (c.getWidth() / 2 - 4);
        auto btns = leftHalf.removeFromBottom (68);
        genreList.setBounds (leftHalf);
        keepKeyToggle.setBounds (btns.removeFromTop (26));
        applyGenreBtn.setBounds (btns.removeFromLeft (130).reduced (2));
        applyGenGenreBtn.setBounds (btns.removeFromLeft (180).reduced (2));
        c.removeFromLeft (8);
        auto rbtn = c.removeFromBottom (68);
        userList.setBounds (c);
        presetName.setBounds (rbtn.removeFromTop (28).reduced (0, 2));
        savePresetBtn.setBounds (rbtn.removeFromLeft (110).reduced (2));
        loadPresetBtn.setBounds (rbtn.removeFromLeft (110).reduced (2));
        delPresetBtn.setBounds (rbtn.removeFromLeft (110).reduced (2));
        openFolderBtn.setBounds (rbtn.removeFromLeft (150).reduced (2));
    }
    else
    {
        auto grid = c.removeFromTop (juce::jmin (c.getHeight() / 2, 240));
        layoutGrid (setCtl, grid, 2);
        auto row = c.removeFromTop (28);
        exportDirLabel.setBounds (row.removeFromLeft (140));
        exportDirBtn.setBounds (row.removeFromRight (90).reduced (2));
        exportDirBox.setBounds (row.reduced (0, 2));
        auto row2 = c.removeFromTop (34);
        mapExportBtn.setBounds (row2.removeFromLeft (130).reduced (2));
        mapImportBtn.setBounds (row2.removeFromLeft (130).reduced (2));
        resetBtn.setBounds (row2.removeFromLeft (130).reduced (2));
        helpLabel.setBounds (c.reduced (4));
    }
}

void ForgeEditor::refreshAll()
{
    const auto p = proc.snapshot();
    for (auto* v : { &melCtl, &drumCtl, &combCtl, &setCtl })
        for (auto& c : *v)
            c->refresh (p);
    melodyView.setData (p);
    drumGrid.setData (p);
    if (! customProg.hasKeyboardFocus (true)) customProg.setText (juce::String (p.mel.customProgression), false);
    if (! globalSeedBox.hasKeyboardFocus (true)) globalSeedBox.setText (juce::String ((juce::int64) p.globalSeed), false);
    if (! exportDirBox.hasKeyboardFocus (true)) exportDirBox.setText (juce::String (p.settings.exportDir), false);
    keepKeyToggle.setToggleState (keepKeyScale, juce::dontSendNotification);
    lockMel.setColour (juce::TextButton::buttonColourId, p.pattern.melodyLocked ? theme::accent.darker (0.3f) : theme::panelHi);
    lockDrums.setColour (juce::TextButton::buttonColourId, p.pattern.drumsLocked ? theme::accent.darker (0.3f) : theme::panelHi);
    undoBtn.setEnabled (proc.canUndo());
    redoBtn.setEnabled (proc.canRedo());
}

void ForgeEditor::timerCallback()
{
    const int rev = proc.revision.load();
    if (rev != lastRevision)
    {
        lastRevision = rev;
        refreshAll();
    }
    const bool playing = proc.engine.transportPlaying.load();
    const int total = juce::jmax (1, proc.snapshot().pattern.totalTicks());
    int tick = -1;
    if (playing)
    {
        const double t = std::fmod (proc.engine.lastPpq.load() * mdf::kPPQ, (double) total);
        tick = (int) (t < 0 ? t + total : t);
    }
    melodyView.setPlayTick (tick);
    drumGrid.setPlayTick (tick);

    juce::String s;
    s << (playing ? "Playing" : "Stopped") << "   " << juce::String (proc.currentBpm(), 1) << " BPM";
    if (playing && proc.engine.usingInternalClock.load())
        s << "   (host gave no position: using internal clock)";
    if (proc.engine.droppedEvents.load() > 0)
        s << "   Warning: " << proc.engine.droppedEvents.load() << " notes dropped (pattern too dense)";
    status.setText (s, juce::dontSendNotification);
}
