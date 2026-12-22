#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"

// Piano roll. Click empty space: add a note (drag to set its length). Drag a note: move it.
// Drag the right edge: resize. Right click or double click: delete. Mouse wheel over a note: velocity.
// Hold Ctrl for a finer grid.
class MelodyView : public juce::Component
{
public:
    explicit MelodyView (ForgeProcessor& p) : proc (p) { setWantsKeyboardFocus (true); }

    void setData (const mdf::Project& p);
    void setPlayTick (int tick); // -1: hidden

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    enum class Drag { None, Move, Resize };
    int total() const { return juce::jmax (1, pat.totalTicks()); }
    float tickToX (int tick) const;
    int xToTick (float x) const;
    int yToPitch (float y) const;
    float pitchToY (int pitch) const;
    int hitNote (juce::Point<float> pos, bool& nearRightEdge) const;
    int snap (const juce::MouseEvent& e) const { return e.mods.isCommandDown() ? 60 : mdf::kStepTicks; }
    void deleteNote (int idx);

    ForgeProcessor& proc;
    mdf::Pattern pat;
    int lo = 48, hi = 84, key = 0, scale = 1, naming = 0, playTick = -1;
    bool flats = false;
    int selected = -1;
    Drag drag = Drag::None;
    int grabTickOffset = 0, grabPitch = 0;
    bool dirty = false;
    static constexpr int keysW = 46, rulerH = 16;
};
