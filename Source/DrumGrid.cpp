#include "DrumGrid.h"

#include "Theme.h"

namespace
{
juce::Colour laneColour (int lane)
{
    static const juce::uint32 cols[] = { 0xffe8664a, 0xff4aa3ff, 0xff9b7bff, 0xff39c0a8, 0xff6fd16f, 0xffe8a33d,
                                         0xffd96bb0, 0xff8fb0c8, 0xffc88a5a, 0xfff2d04a, 0xff7fd0e0 };
    return juce::Colour (cols[lane % 11]);
}
int nextProb (int p) { return p > 75 ? 75 : p > 50 ? 50 : p > 25 ? 25 : 100; }
} // namespace

// ------------------------------------------------------------------------------------------------
class DrumGrid::Content : public juce::Component
{
public:
    explicit Content (DrumGrid& o) : owner (o) {}

    float cellW() const { return cw; }
    void setCellWidth (float w) { cw = w; }
    float tickToX (int tick) const { return (float) tick * cw / (float) mdf::kStepTicks; }

    void paint (juce::Graphics& g) override
    {
        const auto& pat = owner.data.pattern;
        const int rh = owner.rowH();
        const int steps = pat.totalSteps(), spb = pat.stepsPerBar();
        const int group = pat.sig == mdf::TimeSig::SixEight ? 6 : 4;
        g.fillAll (theme::panel);
        // ruler
        g.setColour (theme::panelHi);
        g.fillRect (0, 0, getWidth(), rulerH);
        for (int b = 0; b < pat.bars; ++b)
        {
            const float x = tickToX (b * pat.ticksPerBar());
            if (b == owner.selectedBar)
            {
                g.setColour (theme::accent.withAlpha (0.25f));
                g.fillRect (x, 0.f, tickToX (pat.ticksPerBar()), (float) rulerH);
            }
            g.setColour (theme::text);
            g.setFont (11.f);
            g.drawText (juce::String (b + 1), (int) x + 4, 0, 30, rulerH, juce::Justification::centredLeft);
        }
        for (size_t li = 0; li < pat.lanes.size(); ++li)
        {
            const auto& lane = pat.lanes[li];
            const int y = rulerH + (int) li * rh;
            const bool dim = lane.mute || ! lane.enabled;
            for (int s = 0; s < steps; ++s)
            {
                const bool alt = (s % spb) / group % 2 == 0;
                g.setColour (alt ? theme::panelHi.withAlpha (0.55f) : theme::panel);
                g.fillRect ((int) tickToX (s * mdf::kStepTicks), y, (int) std::ceil (cw), rh);
            }
            g.setColour (theme::line);
            g.drawHorizontalLine (y + rh - 1, 0.f, (float) getWidth());
            const auto col = laneColour ((int) li).withAlpha (dim ? 0.3f : 1.f);
            for (const auto& e : lane.events)
            {
                const bool onGrid = e.tick % mdf::kStepTicks == 0;
                const float x = tickToX (e.tick);
                const float w = onGrid ? cw - 2.f : juce::jmax (3.f, cw * 0.35f);
                const float h = (float) (rh - 4) * (0.25f + 0.75f * (float) e.vel / 127.f);
                juce::Rectangle<float> r (x + 1.f, (float) y + (float) rh - 2.f - h, w, h);
                g.setColour (onGrid ? col : col.interpolatedWith (theme::accent2, 0.6f));
                g.fillRoundedRectangle (r, 2.f);
                if (e.prob < 100)
                {
                    g.setColour (juce::Colours::black.withAlpha (0.55f));
                    g.fillRect (r.withTrimmedBottom (r.getHeight() * (float) e.prob / 100.f));
                    g.setColour (theme::text);
                    g.setFont (9.f);
                    g.drawText (juce::String (e.prob), r.toNearestInt().withHeight (10), juce::Justification::centred);
                }
            }
        }
        for (int s = 0; s <= steps; ++s)
        {
            const bool barLine = s % spb == 0;
            g.setColour (barLine ? theme::textDim : theme::line.withAlpha (s % group == 0 ? 0.9f : 0.3f));
            g.drawVerticalLine ((int) tickToX (s * mdf::kStepTicks), (float) rulerH, (float) getHeight());
        }
        if (owner.playTick >= 0)
        {
            g.setColour (theme::accent2);
            g.drawVerticalLine ((int) tickToX (owner.playTick), 0.f, (float) getHeight());
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragLane = -1;
        const auto& pat = owner.data.pattern;
        if (e.y < rulerH)
        {
            const int bar = juce::jlimit (0, pat.bars - 1, (int) ((float) e.x / cw) / juce::jmax (1, pat.stepsPerBar()));
            owner.selectedBar = bar;
            owner.barLabel.setText ("Bar " + juce::String (bar + 1), juce::dontSendNotification);
            repaint();
            return;
        }
        const int lane = (e.y - rulerH) / juce::jmax (1, owner.rowH());
        if (lane < 0 || lane >= (int) pat.lanes.size())
            return;
        const int step = juce::jlimit (0, pat.totalSteps() - 1, (int) ((float) e.x / cw));
        const int t0 = step * mdf::kStepTicks, t1 = t0 + mdf::kStepTicks;
        if (e.mods.isPopupMenu())
        {
            owner.proc.edit ([=] (mdf::Project& p)
            {
                auto& ev = p.pattern.lanes[(size_t) lane].events;
                ev.erase (std::remove_if (ev.begin(), ev.end(), [&] (const mdf::DrumEvent& x) { return x.tick >= t0 && x.tick < t1; }), ev.end());
            }, true);
            return;
        }
        // an existing hit in this cell? (prefer the one on the grid line)
        int found = -1;
        const auto& evs = pat.lanes[(size_t) lane].events;
        for (int i = 0; i < (int) evs.size(); ++i)
            if (evs[(size_t) i].tick >= t0 && evs[(size_t) i].tick < t1 && (found < 0 || evs[(size_t) i].tick == t0))
                found = i;
        dragLane = lane;
        dragMoved = false;
        dragStartY = e.y;
        if (found >= 0)
        {
            dragTick = evs[(size_t) found].tick;
            dragStartVel = evs[(size_t) found].vel;
            existed = true;
            if (e.mods.isShiftDown())
            {
                const int tick = dragTick;
                owner.proc.edit ([=] (mdf::Project& p)
                {
                    for (auto& x : p.pattern.lanes[(size_t) lane].events)
                        if (x.tick == tick) x.prob = nextProb (x.prob);
                }, true);
                dragLane = -1;
            }
            else
                owner.proc.edit ([] (mdf::Project&) {}, true);
        }
        else
        {
            dragTick = t0;
            dragStartVel = 100;
            existed = false;
            owner.proc.edit ([=] (mdf::Project& p)
            {
                mdf::DrumEvent ev;
                ev.tick = t0;
                ev.vel = 100;
                ev.length = 120;
                mdf::addDrumEvent (p.pattern.lanes[(size_t) lane], ev);
            }, true);
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragLane < 0 || std::abs (e.y - dragStartY) < 3)
            return;
        dragMoved = true;
        const int vel = juce::jlimit (1, 127, dragStartVel + (dragStartY - e.y) * 2);
        const int lane = dragLane, tick = dragTick;
        owner.proc.edit ([=] (mdf::Project& p)
        {
            for (auto& x : p.pattern.lanes[(size_t) lane].events)
                if (x.tick == tick) x.vel = vel;
        }, false);
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragLane >= 0 && existed && ! dragMoved)
        {
            const int lane = dragLane, tick = dragTick;
            owner.proc.edit ([=] (mdf::Project& p) { mdf::removeDrumEventAt (p.pattern.lanes[(size_t) lane], tick); }, false);
        }
        dragLane = -1;
    }

private:
    DrumGrid& owner;
    float cw = 20.f;
    int dragLane = -1, dragTick = 0, dragStartY = 0, dragStartVel = 100;
    bool dragMoved = false, existed = false;
};

// ------------------------------------------------------------------------------------------------
class DrumGrid::Header : public juce::Component
{
public:
    Header (DrumGrid& o, int laneIndex) : owner (o), lane (laneIndex)
    {
        auto mk = [this] (juce::TextButton& b, const juce::String& t, const juce::String& tip, std::function<void()> fn)
        {
            b.setButtonText (t);
            b.setTooltip (tip);
            b.onClick = std::move (fn);
            addAndMakeVisible (b);
        };
        const int l = lane;
        auto& pr = owner.proc;
        mk (mute, "M", "Mute", [&pr, l] { pr.edit ([l] (mdf::Project& p) { p.pattern.lanes[(size_t) l].mute = ! p.pattern.lanes[(size_t) l].mute; }, false); });
        mk (solo, "S", "Solo", [&pr, l] { pr.edit ([l] (mdf::Project& p) { p.pattern.lanes[(size_t) l].solo = ! p.pattern.lanes[(size_t) l].solo; }, false); });
        mk (lock, "L", "Lock: this lane keeps its hits when you generate", [&pr, l] { pr.edit ([l] (mdf::Project& p) { p.pattern.lanes[(size_t) l].locked = ! p.pattern.lanes[(size_t) l].locked; }, false); });
        mk (regen, "R", "Regenerate this lane", [&pr, l] { pr.edit ([l] (mdf::Project& p) { mdf::regenerateLane (p, l); }, true); });
        mk (rnd, "?", "Randomize this lane with new settings", [&pr, l] { pr.edit ([l] (mdf::Project& p) { mdf::randomizeLane (p, l, ForgeProcessor::newEntropy()); }, true); });
        mk (clr, "C", "Clear this lane", [&pr, l] { pr.edit ([l] (mdf::Project& p) { mdf::clearLane (p.pattern, l); }, true); });
        mk (left, "<", "Shift one step earlier", [&pr, l] { pr.edit ([l] (mdf::Project& p) { mdf::shiftLane (p.pattern, l, -1); }, true); });
        mk (right, ">", "Shift one step later", [&pr, l] { pr.edit ([l] (mdf::Project& p) { mdf::shiftLane (p.pattern, l, 1); }, true); });
        mk (del, "x", "Remove this custom lane", [&pr, l] { pr.edit ([l] (mdf::Project& p) { mdf::removeLane (p.pattern, l); }, true); });
        note.setSliderStyle (juce::Slider::IncDecButtons);
        note.setRange (0, 127, 1);
        note.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 28, 18);
        note.setTooltip ("MIDI note this lane sends");
        note.onValueChange = [this, &pr, l]
        {
            if (! refreshing)
            {
                const int v = (int) note.getValue();
                pr.edit ([l, v] (mdf::Project& p) { p.pattern.lanes[(size_t) l].note = v; }, false);
            }
        };
        addAndMakeVisible (note);
        name.setColour (juce::Label::textColourId, theme::text);
        addAndMakeVisible (name);
    }

    void update (const mdf::DrumLane& l)
    {
        refreshing = true;
        name.setText (l.name, juce::dontSendNotification);
        note.setValue (l.note, juce::dontSendNotification);
        mute.setColour (juce::TextButton::buttonColourId, l.mute ? theme::warn : theme::panelHi);
        solo.setColour (juce::TextButton::buttonColourId, l.solo ? theme::accent2 : theme::panelHi);
        lock.setColour (juce::TextButton::buttonColourId, l.locked ? theme::accent : theme::panelHi);
        del.setVisible (l.custom);
        refreshing = false;
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (1);
        name.setBounds (r.removeFromLeft (70));
        note.setBounds (r.removeFromLeft (84).reduced (0, 1));
        const int bw = 18;
        for (auto* b : { &mute, &solo, &lock, &regen, &rnd, &clr, &left, &right, &del })
            b->setBounds (r.removeFromLeft (bw + 1).reduced (0, 1).withWidth (bw));
    }

private:
    DrumGrid& owner;
    int lane;
    bool refreshing = false;
    juce::Label name;
    juce::Slider note;
    juce::TextButton mute, solo, lock, regen, rnd, clr, left, right, del;
};

// ------------------------------------------------------------------------------------------------
DrumGrid::DrumGrid (ForgeProcessor& p) : proc (p)
{
    content = std::make_unique<Content> (*this);
    viewport.setViewedComponent (content.get(), false);
    viewport.setScrollBarsShown (false, true);
    addAndMakeVisible (viewport);

    barLabel.setText ("Bar 1", juce::dontSendNotification);
    barLabel.setColour (juce::Label::textColourId, theme::textDim);
    addAndMakeVisible (barLabel);
    for (auto* b : { &copyBtn, &pasteBtn, &dupBtn, &allBtn, &clearBtn, &laneBtn })
        addAndMakeVisible (*b);

    copyBtn.setTooltip ("Copy the selected bar (click the bar number on the ruler)");
    copyBtn.onClick = [this]
    {
        const auto& pat = data.pattern;
        const int t0 = selectedBar * pat.ticksPerBar(), t1 = t0 + pat.ticksPerBar();
        clipboard.assign (pat.lanes.size(), {});
        for (size_t i = 0; i < pat.lanes.size(); ++i)
            for (auto e : pat.lanes[i].events)
                if (e.tick >= t0 && e.tick < t1) { e.tick -= t0; clipboard[i].push_back (e); }
        haveClipboard = true;
    };
    pasteBtn.setTooltip ("Paste the copied hits into the selected bar");
    pasteBtn.onClick = [this]
    {
        if (! haveClipboard) return;
        const int bar = selectedBar;
        const auto clip = clipboard;
        proc.edit ([bar, clip] (mdf::Project& p)
        {
            const int tpb = p.pattern.ticksPerBar(), t0 = bar * tpb, t1 = t0 + tpb;
            for (size_t i = 0; i < p.pattern.lanes.size() && i < clip.size(); ++i)
            {
                auto& ev = p.pattern.lanes[i].events;
                ev.erase (std::remove_if (ev.begin(), ev.end(), [&] (const mdf::DrumEvent& x) { return x.tick >= t0 && x.tick < t1; }), ev.end());
                for (auto e : clip[i])
                    if (e.tick < tpb) { e.tick += t0; ev.push_back (e); }
            }
            mdf::sanitizeDrums (p.pattern);
        }, true);
    };
    dupBtn.setTooltip ("Copy the selected bar onto the next bar");
    dupBtn.onClick = [this] { const int b = selectedBar; proc.edit ([b] (mdf::Project& p) { mdf::duplicateBar (p.pattern, b); }, true); };
    allBtn.setTooltip ("Copy the selected bar onto every bar");
    allBtn.onClick = [this] { const int b = selectedBar; proc.edit ([b] (mdf::Project& p) { mdf::copyBarToAll (p.pattern, b); }, true); };
    clearBtn.onClick = [this] { proc.edit ([] (mdf::Project& p) { mdf::clearAllDrums (p.pattern); }, true); };
    laneBtn.setTooltip ("Add a custom lane with its own MIDI note");
    laneBtn.onClick = [this]
    {
        proc.edit ([] (mdf::Project& p)
        {
            const int n = (int) p.pattern.lanes.size() - mdf::L_NUM_DEFAULT + 1;
            mdf::addCustomLane (p.pattern, "Custom " + juce::String (n).toStdString(), 56);
        }, true);
    };
}

DrumGrid::~DrumGrid() = default;

int DrumGrid::rowH() const
{
    const int lanes = juce::jmax (1, (int) data.pattern.lanes.size());
    return juce::jlimit (20, 34, (getHeight() - toolbarH - rulerH - 14) / lanes);
}

void DrumGrid::rebuildHeaders()
{
    headers.clear();
    for (int i = 0; i < (int) data.pattern.lanes.size(); ++i)
    {
        auto* h = headers.add (new Header (*this, i));
        addAndMakeVisible (h);
    }
    resized();
}

void DrumGrid::setData (const mdf::Project& p)
{
    const bool laneCountChanged = p.pattern.lanes.size() != data.pattern.lanes.size() || headers.size() != (int) p.pattern.lanes.size();
    data = p;
    selectedBar = juce::jlimit (0, juce::jmax (0, data.pattern.bars - 1), selectedBar);
    barLabel.setText ("Bar " + juce::String (selectedBar + 1), juce::dontSendNotification);
    if (laneCountChanged)
        rebuildHeaders();
    for (int i = 0; i < headers.size(); ++i)
        headers[i]->update (data.pattern.lanes[(size_t) i]);
    laneBtn.setEnabled ((int) data.pattern.lanes.size() < mdf::kMaxLanes);
    const int steps = juce::jmax (1, data.pattern.totalSteps());
    const float avail = (float) juce::jmax (200, getWidth() - headerW);
    content->setCellWidth (juce::jlimit (14.f, 30.f, avail / (float) steps));
    content->setSize ((int) std::ceil (content->cellW() * (float) steps) + 2, rulerH + (int) data.pattern.lanes.size() * rowH());
    content->repaint();
}

void DrumGrid::setPlayTick (int t)
{
    if (t != playTick)
    {
        playTick = t;
        content->repaint();
    }
}

void DrumGrid::paint (juce::Graphics& g)
{
    g.fillAll (theme::panel);
}

void DrumGrid::resized()
{
    auto r = getLocalBounds();
    auto bar = r.removeFromTop (toolbarH).reduced (2);
    barLabel.setBounds (bar.removeFromLeft (60));
    for (auto* b : { &copyBtn, &pasteBtn, &dupBtn, &allBtn, &clearBtn, &laneBtn })
        b->setBounds (bar.removeFromLeft (92).reduced (2, 0));
    const int rh = rowH();
    for (int i = 0; i < headers.size(); ++i)
        headers[i]->setBounds (0, toolbarH + rulerH + i * rh, headerW, rh);
    viewport.setBounds (headerW, toolbarH, juce::jmax (10, getWidth() - headerW), getHeight() - toolbarH);
    if (! data.pattern.lanes.empty())
        setData (data);
}
