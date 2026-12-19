#pragma once

#include <JuceHeader.h>

namespace tandem
{
// Cakewalk Next's clean charcoal surfaces and cyan highlight, fused with
// Cakewalk Sonar's warm graphite panels and amber active controls.
namespace Colour
{
    // Surfaces, from deepest to highest.
    inline const auto bg = juce::Colour(0xff121315);
    inline const auto backdrop = juce::Colour(0xff151619);
    inline const auto well = juce::Colour(0xff16171a);
    inline const auto panel = juce::Colour(0xff1a1c1f);
    inline const auto control = juce::Colour(0xff1e2024);
    inline const auto panelRaised = juce::Colour(0xff212327);
    inline const auto controlHover = juce::Colour(0xff26292e);
    inline const auto panelHigh = juce::Colour(0xff2a2d32);

    // Lines and text.
    inline const auto lineSoft = juce::Colour(0xff292c31);
    inline const auto line = juce::Colour(0xff363b42);
    inline const auto lineStrong = juce::Colour(0xff4a5058);
    inline const auto faint = juce::Colour(0xff535a63);
    inline const auto dim = juce::Colour(0xff626971);
    inline const auto muted = juce::Colour(0xff8c939b);
    inline const auto textSoft = juce::Colour(0xffc5cad0);
    inline const auto text = juce::Colour(0xffedf0f2);

    // Accents: Next cyan and Sonar amber.
    inline const auto accent = juce::Colour(0xff45d5c9);
    inline const auto selection = juce::Colour(0xff5d9df5);
    inline const auto amber = juce::Colour(0xfff0a65e);
    inline const auto solo = juce::Colour(0xffe7c56a);
    inline const auto danger = juce::Colour(0xfff16b7b);
    inline const auto record = juce::Colour(0xffff919f);
    inline const auto playhead = juce::Colour(0xffff6278);

    // Shared track and clip palette.
    inline const auto trackOrange = juce::Colour(0xffe8a45e);
    inline const auto trackTeal = juce::Colour(0xff45d2c4);
    inline const auto trackBlue = juce::Colour(0xff5f95f4);
    inline const auto trackRose = juce::Colour(0xffef7d96);
    inline const auto trackViolet = juce::Colour(0xffab90f0);
    inline const auto trackSlate = juce::Colour(0xff8f9daa);
    inline const auto trackGold = juce::Colour(0xffe6c66a);
    inline const auto trackLime = juce::Colour(0xff6ad19e);
    inline const auto trackCyan = juce::Colour(0xff58d0e8);
    inline const juce::Colour trackPalette[] = { trackOrange, trackTeal, trackBlue, trackRose,
                                                 trackViolet, trackSlate, trackGold };
    inline constexpr auto trackPaletteSize = sizeof(trackPalette) / sizeof(trackPalette[0]);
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
        setColour(juce::TextButton::buttonOnColourId, Colour::accent.withAlpha(0.16f));
        setColour(juce::TextButton::textColourOffId, Colour::textSoft);
        setColour(juce::TextButton::textColourOnId, Colour::accent);
        setColour(juce::ToggleButton::textColourId, Colour::textSoft);
        setColour(juce::ToggleButton::tickColourId, Colour::accent);
        setColour(juce::ComboBox::backgroundColourId, Colour::panelRaised);
        setColour(juce::ComboBox::outlineColourId, Colour::line);
        setColour(juce::ComboBox::textColourId, Colour::textSoft);
        setColour(juce::ComboBox::arrowColourId, Colour::muted);
        setColour(juce::PopupMenu::backgroundColourId, Colour::panelRaised);
        setColour(juce::PopupMenu::textColourId, Colour::textSoft);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, Colour::accent.withAlpha(0.16f));
        setColour(juce::PopupMenu::highlightedTextColourId, Colour::text);
        setColour(juce::Slider::thumbColourId, Colour::accent);
        setColour(juce::Slider::trackColourId, Colour::accent.withAlpha(0.5f));
        setColour(juce::Slider::backgroundColourId, Colour::lineSoft);
        setColour(juce::Slider::textBoxTextColourId, Colour::textSoft);
        setColour(juce::Slider::textBoxBackgroundColourId, Colour::panelHigh);
        setColour(juce::Slider::textBoxOutlineColourId, Colour::line);
        setColour(juce::TextEditor::backgroundColourId, Colour::panelHigh);
        setColour(juce::TextEditor::textColourId, Colour::text);
        setColour(juce::TextEditor::outlineColourId, Colour::line);
        setColour(juce::TextEditor::focusedOutlineColourId, Colour::accent.withAlpha(0.7f));
        setColour(juce::TextEditor::highlightColourId, Colour::selection.withAlpha(0.35f));
        setColour(juce::TextEditor::highlightedTextColourId, Colour::text);
        setColour(juce::CaretComponent::caretColourId, Colour::accent);
        setColour(juce::ListBox::backgroundColourId, Colour::panel);
        setColour(juce::ListBox::outlineColourId, Colour::line);
        setColour(juce::ScrollBar::thumbColourId, Colour::line);
        setColour(juce::ScrollBar::backgroundColourId, juce::Colours::transparentBlack);
        setColour(juce::TooltipWindow::backgroundColourId, Colour::panelHigh);
        setColour(juce::TooltipWindow::textColourId, Colour::textSoft);
        setColour(juce::TooltipWindow::outlineColourId, Colour::line);
        setColour(juce::AlertWindow::backgroundColourId, Colour::panel);
        setColour(juce::AlertWindow::textColourId, Colour::textSoft);
        setColour(juce::AlertWindow::outlineColourId, Colour::line);
        setColour(juce::ProgressBar::backgroundColourId, Colour::panelHigh);
        setColour(juce::ProgressBar::foregroundColourId, Colour::accent);
    }

    juce::Font getLabelFont(juce::Label&) override { return juce::Font(juce::FontOptions(12.5f)); }

    juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override
    {
        return juce::Font(juce::FontOptions(juce::jmin(12.0f, buttonHeight * 0.55f)));
    }

    juce::Font getComboBoxFont(juce::ComboBox&) override
    {
        return juce::Font(juce::FontOptions(12.0f));
    }

    void drawButtonBackground(juce::Graphics& g,
                              juce::Button& button,
                              const juce::Colour&,
                              bool highlighted,
                              bool down) override
    {
        auto area = button.getLocalBounds().toFloat().reduced(0.5f);
        const bool on = button.getToggleState();
        auto base = button.findColour(on ? juce::TextButton::buttonOnColourId
                                         : juce::TextButton::buttonColourId);
        auto border = on ? Colour::accent.withAlpha(0.7f)
                         : (highlighted ? Colour::lineStrong : Colour::line);

        if (!button.isEnabled())
        {
            base = Colour::panel;
            border = Colour::lineSoft;
        }
        else
        {
            if (highlighted)
                base = base.brighter(0.12f);
            if (down)
                base = base.darker(0.12f);
        }

        g.setColour(base);
        g.fillRoundedRectangle(area, 3.5f);
        g.setColour(border);
        g.drawRoundedRectangle(area, 3.5f, 1.0f);
    }

    void drawComboBox(juce::Graphics& g,
                      int width,
                      int height,
                      bool,
                      int buttonX,
                      int buttonY,
                      int buttonW,
                      int buttonH,
                      juce::ComboBox& box) override
    {
        auto area = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width),
                                           static_cast<float>(height))
                        .reduced(0.5f);
        const auto focused = box.hasKeyboardFocus(false);

        g.setColour(box.isEnabled() ? Colour::panelRaised : Colour::panel);
        g.fillRoundedRectangle(area, 3.5f);
        g.setColour(!box.isEnabled() ? Colour::lineSoft
                                     : focused ? Colour::accent.withAlpha(0.7f) : Colour::line);
        g.drawRoundedRectangle(area, 3.5f, 1.0f);

        const float cx = static_cast<float>(buttonX) + static_cast<float>(buttonW) * 0.5f;
        const float cy = static_cast<float>(buttonY) + static_cast<float>(buttonH) * 0.5f;
        juce::Path arrow;
        arrow.startNewSubPath(cx - 3.2f, cy - 1.5f);
        arrow.lineTo(cx, cy + 1.7f);
        arrow.lineTo(cx + 3.2f, cy - 1.5f);
        g.setColour(box.isEnabled() ? Colour::muted : Colour::dim);
        g.strokePath(arrow, juce::PathStrokeType(1.3f, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
    }

    void drawToggleButton(juce::Graphics& g,
                          juce::ToggleButton& button,
                          bool highlighted,
                          bool) override
    {
        auto bounds = button.getLocalBounds();
        auto box = bounds.removeFromLeft(16).withSizeKeepingCentre(13, 13).toFloat();
        const bool enabled = button.isEnabled();
        const bool on = enabled && button.getToggleState();

        g.setColour(enabled ? Colour::panelHigh : Colour::panel);
        g.fillRoundedRectangle(box, 3.0f);
        g.setColour(on ? Colour::accent : (enabled ? Colour::line : Colour::lineSoft));
        g.drawRoundedRectangle(box, 3.0f, 1.0f);

        if (on)
        {
            g.setColour(Colour::accent);
            g.fillRoundedRectangle(box.reduced(3.0f), 1.5f);
        }

        g.setColour(!enabled ? Colour::dim : (highlighted ? Colour::text : Colour::textSoft));
        g.setFont(juce::Font(juce::FontOptions(12.0f)));
        g.drawText(button.getButtonText(), bounds.reduced(5, 0), juce::Justification::centredLeft);
    }
};
} // namespace tandem
