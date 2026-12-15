#pragma once

#include <JuceHeader.h>

namespace tandem
{
namespace Colour
{
    inline const auto bg = juce::Colour(0xff080a0d);
    inline const auto panel = juce::Colour(0xff101318);
    inline const auto panelRaised = juce::Colour(0xff161b22);
    inline const auto panelHigh = juce::Colour(0xff1b2129);
    inline const auto line = juce::Colour(0xff242a33);
    inline const auto lineSoft = juce::Colour(0xff1a1f27);
    inline const auto text = juce::Colour(0xffe8ecf1);
    inline const auto textSoft = juce::Colour(0xffb7c0ca);
    inline const auto muted = juce::Colour(0xff848f9c);
    inline const auto dim = juce::Colour(0xff5d6876);
    inline const auto accent = juce::Colour(0xff68ddc5);
    inline const auto danger = juce::Colour(0xfff16a7c);
    inline const auto amber = juce::Colour(0xfff0a35f);
    inline const auto playhead = juce::Colour(0xffff6278);
}

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel()
    {
        setColour(juce::ResizableWindow::backgroundColourId, Colour::bg);
        setColour(juce::DocumentWindow::textColourId, Colour::text);
        setColour(juce::Label::textColourId, Colour::textSoft);
        setColour(juce::TextButton::buttonColourId, Colour::panelRaised);
        setColour(juce::TextButton::buttonOnColourId, Colour::accent.withAlpha(0.18f));
        setColour(juce::TextButton::textColourOffId, Colour::textSoft);
        setColour(juce::TextButton::textColourOnId, Colour::accent);
        setColour(juce::ToggleButton::textColourId, Colour::textSoft);
        setColour(juce::ToggleButton::tickColourId, Colour::accent);
        setColour(juce::ComboBox::backgroundColourId, Colour::panelHigh);
        setColour(juce::ComboBox::outlineColourId, Colour::line);
        setColour(juce::ComboBox::textColourId, Colour::textSoft);
        setColour(juce::ComboBox::arrowColourId, Colour::muted);
        setColour(juce::PopupMenu::backgroundColourId, Colour::panelRaised);
        setColour(juce::PopupMenu::textColourId, Colour::textSoft);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, Colour::accent.withAlpha(0.16f));
        setColour(juce::PopupMenu::highlightedTextColourId, Colour::text);
        setColour(juce::Slider::thumbColourId, Colour::accent);
        setColour(juce::Slider::trackColourId, Colour::accent.withAlpha(0.45f));
        setColour(juce::Slider::backgroundColourId, Colour::line);
        setColour(juce::Slider::textBoxTextColourId, Colour::textSoft);
        setColour(juce::Slider::textBoxBackgroundColourId, Colour::panelHigh);
        setColour(juce::Slider::textBoxOutlineColourId, Colour::line);
        setColour(juce::TextEditor::backgroundColourId, Colour::panelHigh);
        setColour(juce::TextEditor::textColourId, Colour::text);
        setColour(juce::TextEditor::outlineColourId, Colour::line);
        setColour(juce::TextEditor::focusedOutlineColourId, Colour::accent.withAlpha(0.6f));
        setColour(juce::ListBox::backgroundColourId, Colour::panel);
        setColour(juce::ListBox::outlineColourId, Colour::line);
        setColour(juce::ScrollBar::thumbColourId, Colour::line.brighter(0.18f));
        setColour(juce::ScrollBar::backgroundColourId, juce::Colours::transparentBlack);
    }

    juce::Font getLabelFont(juce::Label&) override { return juce::Font(juce::FontOptions(12.5f)); }

    juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override
    {
        return juce::Font(juce::FontOptions(juce::jmin(12.0f, buttonHeight * 0.55f)));
    }

    void drawButtonBackground(juce::Graphics& g,
                              juce::Button& button,
                              const juce::Colour&,
                              bool highlighted,
                              bool down) override
    {
        auto area = button.getLocalBounds().toFloat().reduced(0.5f);
        auto base = button.getToggleState()
                        ? button.findColour(juce::TextButton::buttonOnColourId)
                        : Colour::panelRaised;

        if (highlighted)
            base = base.brighter(0.07f);
        if (down)
            base = base.darker(0.1f);

        g.setColour(base);
        g.fillRoundedRectangle(area, 4.0f);
        g.setColour(button.getToggleState() ? Colour::accent.withAlpha(0.55f) : Colour::line);
        g.drawRoundedRectangle(area, 4.0f, 1.0f);
    }

    void drawToggleButton(juce::Graphics& g,
                          juce::ToggleButton& button,
                          bool highlighted,
                          bool) override
    {
        auto bounds = button.getLocalBounds();
        auto box = bounds.removeFromLeft(16).withSizeKeepingCentre(13, 13).toFloat();

        g.setColour(Colour::panelHigh);
        g.fillRoundedRectangle(box, 3.0f);
        g.setColour(button.getToggleState() ? Colour::accent : Colour::line);
        g.drawRoundedRectangle(box, 3.0f, 1.0f);

        if (button.getToggleState())
        {
            g.setColour(Colour::accent);
            g.fillRoundedRectangle(box.reduced(3.0f), 1.5f);
        }

        g.setColour(highlighted ? Colour::text : Colour::textSoft);
        g.setFont(juce::Font(juce::FontOptions(12.0f)));
        g.drawText(button.getButtonText(), bounds.reduced(5, 0), juce::Justification::centredLeft);
    }
};
} // namespace tandem
