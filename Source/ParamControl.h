#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

#include "PluginProcessor.h"
#include "Theme.h"

// One labelled control (slider, drop-down or tick box) that reads and writes a field of mdf::Project.
class ParamControl : public juce::Component, public juce::SettableTooltipClient
{
public:
    enum class Kind { Slider, Combo, Toggle };
    using Getter = std::function<double (const mdf::Project&)>;
    using Setter = std::function<void (mdf::Project&, double)>;

    ParamControl (ForgeProcessor& p, Kind k, const juce::String& name, Getter g, Setter s, bool undoable = false)
        : proc (p), kind (k), get (std::move (g)), set (std::move (s)), undo (undoable)
    {
        label.setText (name, juce::dontSendNotification);
        label.setColour (juce::Label::textColourId, theme::textDim);
        label.setJustificationType (juce::Justification::centredLeft);
        if (kind == Kind::Slider)
        {
            addAndMakeVisible (label);
            addAndMakeVisible (slider);
            slider.setSliderStyle (juce::Slider::LinearHorizontal);
            slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 20);
            slider.setColour (juce::Slider::trackColourId, theme::accent);
            slider.setColour (juce::Slider::thumbColourId, theme::text);
            slider.setColour (juce::Slider::backgroundColourId, theme::line);
            slider.setColour (juce::Slider::textBoxTextColourId, theme::text);
            slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            slider.onValueChange = [this] { if (! refreshing) push (slider.getValue()); };
        }
        else if (kind == Kind::Combo)
        {
            addAndMakeVisible (label);
            addAndMakeVisible (combo);
            combo.onChange = [this] { if (! refreshing) push ((double) (combo.getSelectedId() - 1)); };
        }
        else
        {
            addAndMakeVisible (toggle);
            toggle.setButtonText (name);
            toggle.setColour (juce::ToggleButton::textColourId, theme::text);
            toggle.setColour (juce::ToggleButton::tickColourId, theme::accent);
            toggle.onClick = [this] { if (! refreshing) push (toggle.getToggleState() ? 1.0 : 0.0); };
        }
    }

    ParamControl* range (double lo, double hi, double step, bool percent = false)
    {
        slider.setRange (lo, hi, step);
        if (percent)
        {
            slider.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + "%"; };
            slider.valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue() / 100.0; };
        }
        return this;
    }
    ParamControl* items (const juce::StringArray& names)
    {
        combo.clear (juce::dontSendNotification);
        for (int i = 0; i < names.size(); ++i)
            combo.addItem (names[i], i + 1);
        return this;
    }
    ParamControl* tip (const juce::String& t) { setTooltip (t); return this; }

    void refresh (const mdf::Project& p)
    {
        refreshing = true;
        const double v = get (p);
        if (kind == Kind::Slider) slider.setValue (v, juce::dontSendNotification);
        else if (kind == Kind::Combo) combo.setSelectedId ((int) std::lround (v) + 1, juce::dontSendNotification);
        else toggle.setToggleState (v > 0.5, juce::dontSendNotification);
        refreshing = false;
    }

    std::function<void()> onChanged;

    void resized() override
    {
        auto r = getLocalBounds();
        if (kind == Kind::Toggle) { toggle.setBounds (r); return; }
        label.setBounds (r.removeFromLeft (juce::jmin (118, r.getWidth() / 2)));
        if (kind == Kind::Slider) slider.setBounds (r);
        else combo.setBounds (r.reduced (0, 2));
    }

private:
    void push (double v)
    {
        auto s = set;
        proc.edit ([s, v] (mdf::Project& p) { s (p, v); }, undo);
        if (onChanged) onChanged();
    }

    ForgeProcessor& proc;
    Kind kind;
    Getter get;
    Setter set;
    bool undo;
    bool refreshing = false;
    juce::Label label;
    juce::Slider slider;
    juce::ComboBox combo;
    juce::ToggleButton toggle;
};
