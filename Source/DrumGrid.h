#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

#include "PluginProcessor.h"

// Step grid. Click a cell: add / remove a hit. Drag a hit up or down: velocity. Shift+click a hit: probability
// (100, 75, 50, 25). Right click: clear the cell. Click the bar ruler to choose the bar for the copy buttons.
class DrumGrid : public juce::Component
{
public:
    explicit DrumGrid (ForgeProcessor& p);
    ~DrumGrid() override;

    void setData (const mdf::Project& p);
    void setPlayTick (int tick);
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    class Content;
    class Header;
    void rebuildHeaders();
    int rowH() const;

    ForgeProcessor& proc;
    mdf::Project data;
    int selectedBar = 0, playTick = -1;
    std::vector<mdf::DrumEvent> unused;
    std::vector<std::vector<mdf::DrumEvent>> clipboard; // per lane, ticks relative to the bar
    bool haveClipboard = false;

    juce::OwnedArray<Header> headers;
    std::unique_ptr<Content> content;
    juce::Viewport viewport;
    juce::TextButton copyBtn { "Copy bar" }, pasteBtn { "Paste bar" }, dupBtn { "Duplicate bar" }, allBtn { "Bar to all" },
        clearBtn { "Clear all" }, laneBtn { "+ Lane" };
    juce::Label barLabel;
    static constexpr int toolbarH = 28, rulerH = 18, headerW = 300;

    friend class Content;
    friend class Header;
};
