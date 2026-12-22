#include "MelodyView.h"

#include "Theme.h"

void MelodyView::setData (const mdf::Project& p)
{
    pat = p.pattern;
    key = p.mel.key;
    scale = p.mel.scale;
    flats = p.mel.useFlats;
    naming = p.settings.noteNaming;
    lo = p.mel.minPitch;
    hi = p.mel.maxPitch;
    for (const auto& n : pat.melody)
    {
        lo = juce::jmin (lo, n.pitch);
        hi = juce::jmax (hi, n.pitch);
    }
    lo = juce::jlimit (0, 126, lo - 1);
    hi = juce::jlimit (lo + 11, 127, hi + 1);
    if (selected >= (int) pat.melody.size())
        selected = -1;
    repaint();
}

void MelodyView::setPlayTick (int t)
{
    if (t != playTick)
    {
        playTick = t;
        repaint();
    }
}

float MelodyView::tickToX (int tick) const
{
    return (float) keysW + (float) tick * (float) (getWidth() - keysW) / (float) total();
}

int MelodyView::xToTick (float x) const
{
    return (int) std::floor ((x - (float) keysW) * (float) total() / (float) juce::jmax (1, getWidth() - keysW));
}

float MelodyView::pitchToY (int pitch) const
{
    const float rows = (float) (hi - lo + 1);
    const float rowH = (float) (getHeight() - rulerH) / rows;
    return (float) rulerH + (float) (hi - pitch) * rowH;
}

int MelodyView::yToPitch (float y) const
{
    const float rows = (float) (hi - lo + 1);
    const float rowH = (float) (getHeight() - rulerH) / rows;
    return juce::jlimit (lo, hi, hi - (int) std::floor ((y - (float) rulerH) / rowH));
}

int MelodyView::hitNote (juce::Point<float> pos, bool& nearRightEdge) const
{
    nearRightEdge = false;
    const float rowH = (float) (getHeight() - rulerH) / (float) (hi - lo + 1);
    for (int i = (int) pat.melody.size() - 1; i >= 0; --i)
    {
        const auto& n = pat.melody[(size_t) i];
        const juce::Rectangle<float> r (tickToX (n.tick), pitchToY (n.pitch), juce::jmax (4.f, tickToX (n.tick + n.length) - tickToX (n.tick)), rowH);
        if (r.contains (pos))
        {
            nearRightEdge = pos.x > r.getRight() - 7.f;
            return i;
        }
    }
    return -1;
}

void MelodyView::paint (juce::Graphics& g)
{
    g.fillAll (theme::panel);
    const float rowH = (float) (getHeight() - rulerH) / (float) (hi - lo + 1);
    const int bars = pat.bars;
    // rows
    for (int p = lo; p <= hi; ++p)
    {
        const float y = pitchToY (p);
        const bool black = std::array<bool, 12> { false, true, false, true, false, false, true, false, true, false, true, false }[(size_t) (p % 12)];
        g.setColour (mdf::inScale (p, key, scale) ? theme::inScaleRow : theme::panel);
        g.fillRect ((float) keysW, y, (float) (getWidth() - keysW), rowH);
        if (black) { g.setColour (juce::Colours::black.withAlpha (0.18f)); g.fillRect ((float) keysW, y, (float) (getWidth() - keysW), rowH); }
        g.setColour (theme::line.withAlpha (0.4f));
        g.drawHorizontalLine ((int) y, (float) keysW, (float) getWidth());
        // keyboard strip
        g.setColour (black ? juce::Colour (0xff22252b) : juce::Colour (0xffd9dde5));
        g.fillRect (0.f, y, (float) keysW - 1.f, rowH);
        if (p % 12 == 0 || rowH >= 13.f)
        {
            g.setColour (black ? theme::textDim : juce::Colours::black.withAlpha (0.75f));
            g.setFont (juce::jmin (11.f, rowH));
            g.drawText (juce::String (mdf::noteName (p, flats, naming)), 2, (int) y, keysW - 4, (int) juce::jmax (1.f, rowH), juce::Justification::centredLeft);
        }
    }
    // time grid
    const int ticksPerBar = pat.ticksPerBar();
    const int beat = pat.sig == mdf::TimeSig::SixEight ? mdf::kPPQ * 3 / 2 : mdf::kPPQ;
    for (int t = 0; t < total(); t += mdf::kStepTicks)
    {
        const float x = tickToX (t);
        const bool barLine = t % ticksPerBar == 0;
        const bool beatLine = t % beat == 0;
        g.setColour (barLine ? theme::textDim : beatLine ? theme::line : theme::line.withAlpha (0.35f));
        g.drawVerticalLine ((int) x, (float) rulerH, (float) getHeight());
        if (barLine)
        {
            g.setColour (theme::textDim);
            g.setFont (11.f);
            g.drawText (juce::String (t / ticksPerBar + 1), (int) x + 3, 0, 30, rulerH, juce::Justification::centredLeft);
        }
    }
    (void) bars;
    // notes
    for (int i = 0; i < (int) pat.melody.size(); ++i)
    {
        const auto& n = pat.melody[(size_t) i];
        const juce::Rectangle<float> r (tickToX (n.tick), pitchToY (n.pitch) + 1.f, juce::jmax (3.f, tickToX (n.tick + n.length) - tickToX (n.tick) - 1.f), juce::jmax (2.f, rowH - 2.f));
        g.setColour (theme::noteCol.withAlpha (0.35f + 0.65f * (float) n.vel / 127.f));
        g.fillRoundedRectangle (r, 2.f);
        g.setColour (i == selected ? theme::text : theme::noteCol.brighter (0.4f));
        g.drawRoundedRectangle (r, 2.f, i == selected ? 2.f : 1.f);
    }
    if (selected >= 0 && selected < (int) pat.melody.size())
    {
        const auto& n = pat.melody[(size_t) selected];
        g.setColour (theme::text);
        g.setFont (12.f);
        g.drawText (juce::String (mdf::noteName (n.pitch, flats, naming)) + "  vel " + juce::String (n.vel) + "  len " + juce::String (n.length), keysW + 6, getHeight() - 20, 260, 18, juce::Justification::centredLeft);
    }
    if (pat.melody.empty())
    {
        g.setColour (theme::textDim);
        g.setFont (14.f);
        g.drawText ("No notes yet. Press Generate, or click here to draw notes.", getLocalBounds().withTrimmedLeft (keysW), juce::Justification::centred);
    }
    if (playTick >= 0)
    {
        g.setColour (theme::accent2);
        g.drawVerticalLine ((int) tickToX (playTick), (float) rulerH, (float) getHeight());
    }
    g.setColour (theme::line);
    g.drawRect (getLocalBounds());
}

void MelodyView::mouseDown (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    if (e.x < keysW || e.y < rulerH)
        return;
    bool edge = false;
    const int idx = hitNote (e.position, edge);
    drag = Drag::None;
    dirty = false;
    if (idx >= 0)
    {
        selected = idx;
        if (e.mods.isPopupMenu())
        {
            deleteNote (idx);
            return;
        }
        proc.edit ([] (mdf::Project&) {}, true); // remember state for undo
        const auto n = pat.melody[(size_t) idx];
        drag = edge ? Drag::Resize : Drag::Move;
        grabTickOffset = xToTick (e.position.x) - n.tick;
        grabPitch = yToPitch (e.position.y) - n.pitch;
        repaint();
        return;
    }
    if (e.mods.isPopupMenu())
        return;
    // add a new note
    mdf::MelodyNote n;
    n.tick = juce::jlimit (0, total() - 1, (xToTick (e.position.x) / snap (e)) * snap (e));
    n.pitch = yToPitch (e.position.y);
    n.length = juce::jmin (snap (e), total() - n.tick);
    n.vel = 100;
    proc.edit ([n] (mdf::Project& p) { p.pattern.melody.push_back (n); }, true);
    selected = (int) pat.melody.size(); // the refresh will bring the new note at this index
    drag = Drag::Resize;
    grabTickOffset = 0;
    dirty = true;
}

void MelodyView::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == Drag::None || selected < 0)
        return;
    const int idx = selected;
    const int total_ = total();
    const int s = snap (e);
    if (drag == Drag::Move)
    {
        const int tick = juce::jlimit (0, total_ - 1, ((xToTick (e.position.x) - grabTickOffset + s / 2) / s) * s);
        const int pitch = juce::jlimit (0, 127, yToPitch (e.position.y) - grabPitch);
        proc.edit ([=] (mdf::Project& p)
        {
            if (idx < (int) p.pattern.melody.size())
            {
                auto& n = p.pattern.melody[(size_t) idx];
                n.tick = tick;
                n.pitch = pitch;
                n.length = juce::jmin (n.length, total_ - tick);
            }
        }, false);
    }
    else
    {
        proc.edit ([=] (mdf::Project& p)
        {
            if (idx < (int) p.pattern.melody.size())
            {
                auto& n = p.pattern.melody[(size_t) idx];
                const int end = juce::jlimit (n.tick + 1, total_, ((xToTick (e.position.x) + s - 1) / s) * s);
                n.length = juce::jmax (juce::jmin (s, 60), end - n.tick);
            }
        }, false);
    }
    dirty = true;
}

void MelodyView::mouseUp (const juce::MouseEvent&)
{
    if (dirty)
        proc.edit ([] (mdf::Project& p) { mdf::sanitizeMelody (p.pattern); }, false);
    drag = Drag::None;
    dirty = false;
    selected = -1;
}

void MelodyView::deleteNote (int idx)
{
    proc.edit ([idx] (mdf::Project& p)
    {
        if (idx >= 0 && idx < (int) p.pattern.melody.size())
            p.pattern.melody.erase (p.pattern.melody.begin() + idx);
    }, true);
    selected = -1;
}

void MelodyView::mouseDoubleClick (const juce::MouseEvent& e)
{
    bool edge = false;
    const int idx = hitNote (e.position, edge);
    if (idx >= 0)
        deleteNote (idx);
}

void MelodyView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    bool edge = false;
    const int idx = hitNote (e.position, edge);
    if (idx < 0)
        return;
    const int delta = w.deltaY > 0 ? 6 : -6;
    proc.edit ([idx, delta] (mdf::Project& p)
    {
        if (idx < (int) p.pattern.melody.size())
            p.pattern.melody[(size_t) idx].vel = juce::jlimit (1, 127, p.pattern.melody[(size_t) idx].vel + delta);
    }, false);
    selected = idx;
}
