#pragma once

#include <JuceHeader.h>
#include "Theme.h"

namespace tandem
{
namespace ui
{
// Sharing the geometry of the first Tandem UI keeps the native window aligned
// with the layout of that design.
constexpr int topBarHeight = 68;
constexpr int toolbarHeight = 38;
constexpr int headerWidth = 252;
constexpr int inspectorWidth = 295;
constexpr int rowHeight = 78;
constexpr int rulerHeight = 64;
constexpr int loopStripHeight = 20;
constexpr int dockHeight = 292;
constexpr int dockTabsHeight = 37;
constexpr int defaultPxPerBeat = 60;

inline const juce::Colour laneColour { 0xff0e1217 };
inline const juce::Colour laneSelectedColour { 0xff10151b };
inline const juce::Colour headerColour { 0xff101419 };
inline const juce::Colour headerSelectedColour { 0xff171c23 };
inline const juce::Colour accentBlue { 0xff7fa3ff };
inline const juce::Colour soloYellow { 0xffe5cf6b };

inline const juce::Colour trackColours[] = {
    juce::Colour(0xfff0a35f), juce::Colour(0xff68c9a6), juce::Colour(0xff7ea2ff),
    juce::Colour(0xfff37996), juce::Colour(0xffb18cf2), juce::Colour(0xff93a0ad),
    juce::Colour(0xffe5cf6b)
};

inline juce::Font sans(float height, bool bold = false)
{
    return juce::Font(juce::FontOptions("Ubuntu", height,
                                        bold ? juce::Font::bold : juce::Font::plain));
}

inline juce::Font sansSpaced(float height, bool bold = false)
{
    return sans(height, bold);
}

inline juce::Font mono(float height, bool bold = false)
{
    return juce::Font(juce::FontOptions("Ubuntu Mono", height,
                                        bold ? juce::Font::bold : juce::Font::plain));
}

inline juce::Colour mix(const juce::Colour& a, const juce::Colour& b, float ratio)
{
    return a.interpolatedWith(b, juce::jlimit(0.0f, 1.0f, ratio));
}

inline juce::String dbLabel(float gain)
{
    if (gain <= 0.001f)
        return "-inf";

    const auto db = 20.0f * std::log10(gain);
    return (db > 0.0f ? "+" : "") + juce::String(db, 1);
}

inline juce::String panLabel(float pan)
{
    if (std::abs(pan) < 0.02f)
        return "C";

    return juce::String(juce::roundToInt(std::abs(pan) * 100.0f)) + (pan < 0.0f ? "L" : "R");
}

enum class Icon
{
    rewind, play, pause, stop, record, loop, metronome, upload, download,
    settings, help, grid, undo, redo, flag, scissors, copy, trash, plus,
    piano, magnet, zoomIn, zoomOut, mixer, automation, sliders, wave,
    chevronDown, x, headphones, script, note
};

inline void drawIcon(juce::Graphics& g, Icon icon, juce::Rectangle<float> area,
                     juce::Colour colour, float thickness = 1.4f)
{
    const auto scale = juce::jmin(area.getWidth(), area.getHeight()) / 32.0f;
    const auto origin = area.getCentre() - juce::Point<float>(16.0f * scale, 16.0f * scale);
    auto point = [&](float x, float y)
    {
        return juce::Point<float>(origin.x + x * scale, origin.y + y * scale);
    };

    g.setColour(colour);
    juce::Path path;

    auto strokeLine = [&](float x1, float y1, float x2, float y2)
    {
        g.drawLine(juce::Line<float>(point(x1, y1), point(x2, y2)), thickness * scale * 1.5f);
    };

    auto triangle = [&](float x1, float y1, float x2, float y2, float x3, float y3)
    {
        juce::Path trianglePath;
        trianglePath.addTriangle(point(x1, y1), point(x2, y2), point(x3, y3));
        g.fillPath(trianglePath);
    };

    switch (icon)
    {
        case Icon::play:
            triangle(11.0f, 6.5f, 11.0f, 25.5f, 25.0f, 16.0f);
            break;

        case Icon::pause:
            g.fillRoundedRectangle(juce::Rectangle<float>(point(10, 7), point(14, 25)), 1.0f);
            g.fillRoundedRectangle(juce::Rectangle<float>(point(18, 7), point(22, 25)), 1.0f);
            break;

        case Icon::stop:
            g.fillRoundedRectangle(juce::Rectangle<float>(point(9, 9), point(23, 23)), 1.6f);
            break;

        case Icon::record:
            g.fillEllipse(juce::Rectangle<float>(point(9, 9), point(23, 23)));
            break;

        case Icon::rewind:
            triangle(15.0f, 16.0f, 22.0f, 9.0f, 22.0f, 23.0f);
            triangle(7.0f, 16.0f, 14.0f, 9.0f, 14.0f, 23.0f);
            g.fillRoundedRectangle(juce::Rectangle<float>(point(5.0f, 9.0f), point(7.0f, 23.0f)), 0.6f);
            break;

        case Icon::loop:
        {
            juce::Path loopPath;
            loopPath.addRoundedRectangle(point(8, 10).x, point(8, 10).y,
                                         point(24, 10).x - point(8, 10).x,
                                         point(24, 22).y - point(8, 10).y,
                                         5.0f * scale);
            g.strokePath(loopPath, juce::PathStrokeType(thickness * scale * 1.5f));
            triangle(20.0f, 7.0f, 25.0f, 10.5f, 20.0f, 14.0f);
            triangle(12.0f, 18.0f, 7.0f, 21.5f, 12.0f, 25.0f);
            break;
        }

        case Icon::metronome:
            strokeLine(12, 7, 20, 7);
            strokeLine(13, 7, 9, 26);
            strokeLine(19, 7, 23, 26);
            strokeLine(10, 26, 22, 26);
            strokeLine(16, 12, 20, 24);
            break;

        case Icon::upload:
        case Icon::download:
        {
            const float dir = icon == Icon::upload ? -1.0f : 1.0f;
            strokeLine(16, 9, 16, 21);
            juce::Path arrow;
            arrow.addTriangle(point(16, 9 + dir * -3.0f), point(16 + 4.5f, 9 + dir * 2.0f),
                              point(16 - 4.5f, 9 + dir * 2.0f));
            if (icon == Icon::download)
            {
                arrow.clear();
                arrow.addTriangle(point(16, 9 + 12.0f), point(16 + 4.5f, 9 + 7.0f),
                                  point(16 - 4.5f, 9 + 7.0f));
            }
            g.fillPath(arrow);
            strokeLine(9, 25, 23, 25);
            break;
        }

        case Icon::settings:
            g.drawEllipse(juce::Rectangle<float>(point(12, 12), point(20, 20)), thickness * scale * 1.4f);
            for (int tooth = 0; tooth < 8; ++tooth)
            {
                const float angle = tooth * juce::MathConstants<float>::twoPi / 8.0f;
                const auto inner = point(16.0f + std::cos(angle) * 5.5f, 16.0f + std::sin(angle) * 5.5f);
                const auto outer = point(16.0f + std::cos(angle) * 8.5f, 16.0f + std::sin(angle) * 8.5f);
                g.drawLine(juce::Line<float>(inner, outer), thickness * scale * 1.5f);
            }
            break;

        case Icon::help:
            g.drawEllipse(juce::Rectangle<float>(point(7, 7), point(25, 25)), thickness * scale * 1.4f);
            g.setFont(mono(15.0f * scale * 1.35f, true));
            g.drawText("?", area, juce::Justification::centred, false);
            break;

        case Icon::grid:
            strokeLine(8, 9, 24, 9);
            strokeLine(8, 16, 24, 16);
            strokeLine(8, 23, 24, 23);
            strokeLine(12, 7, 12, 25);
            strokeLine(20, 7, 20, 25);
            break;

        case Icon::undo:
        case Icon::redo:
        {
            juce::Path arc;
            const bool undo = icon == Icon::undo;
            arc.addCentredArc(point(16, 16).x, point(16, 16).y, 7.0f * scale, 7.0f * scale, 0.0f,
                              -2.2f, 2.2f, true);
            g.strokePath(arc, juce::PathStrokeType(thickness * scale * 1.5f));
            const float tipX = undo ? 8.0f : 24.0f;
            triangle(tipX, 9.0f, tipX + (undo ? 6.0f : -6.0f), 9.0f, tipX, 15.0f);
            break;
        }

        case Icon::flag:
        {
            strokeLine(10, 6, 10, 26);
            juce::Path flagPath;
            flagPath.addTriangle(point(10, 7), point(24, 10), point(10, 16));
            g.fillPath(flagPath);
            break;
        }

        case Icon::scissors:
            g.drawEllipse(juce::Rectangle<float>(point(6, 18), point(12, 24)), thickness * scale * 1.4f);
            g.drawEllipse(juce::Rectangle<float>(point(6, 8), point(12, 14)), thickness * scale * 1.4f);
            strokeLine(11, 12, 25, 23);
            strokeLine(11, 20, 25, 9);
            break;

        case Icon::copy:
            g.drawRoundedRectangle(juce::Rectangle<float>(point(9, 9), point(21, 23)), 2.0f * scale,
                                   thickness * scale * 1.4f);
            g.drawRoundedRectangle(juce::Rectangle<float>(point(13, 5), point(25, 19)), 2.0f * scale,
                                   thickness * scale * 1.4f);
            break;

        case Icon::trash:
            strokeLine(8, 10, 24, 10);
            strokeLine(13, 7, 19, 7);
            strokeLine(11, 10, 12, 26);
            strokeLine(21, 10, 20, 26);
            strokeLine(12, 26, 20, 26);
            break;

        case Icon::plus:
            strokeLine(16, 8, 16, 24);
            strokeLine(8, 16, 24, 16);
            break;

        case Icon::piano:
            g.drawRoundedRectangle(juce::Rectangle<float>(point(7, 9), point(25, 24)), 2.0f * scale,
                                   thickness * scale * 1.3f);
            strokeLine(11, 9, 11, 19);
            strokeLine(16, 9, 16, 19);
            strokeLine(21, 9, 21, 19);
            break;

        case Icon::magnet:
            g.drawEllipse(juce::Rectangle<float>(point(9, 8), point(23, 24)), thickness * scale * 1.4f);
            g.setColour(Colour::bg);
            g.fillRect(juce::Rectangle<float>(point(14, 19), point(18, 25)));
            break;

        case Icon::zoomIn:
        case Icon::zoomOut:
        {
            g.drawEllipse(juce::Rectangle<float>(point(8, 8), point(21, 21)), thickness * scale * 1.4f);
            strokeLine(20, 20, 25, 25);
            strokeLine(11, 14.5f, 18, 14.5f);
            if (icon == Icon::zoomIn)
                strokeLine(14.5f, 11, 14.5f, 18);
            break;
        }

        case Icon::mixer:
            strokeLine(10, 8, 10, 24);
            strokeLine(16, 8, 16, 24);
            strokeLine(22, 8, 22, 24);
            g.fillRoundedRectangle(juce::Rectangle<float>(point(8, 12), point(12, 15)), 1.0f);
            g.fillRoundedRectangle(juce::Rectangle<float>(point(14, 19), point(18, 22)), 1.0f);
            g.fillRoundedRectangle(juce::Rectangle<float>(point(20, 9), point(24, 12)), 1.0f);
            break;

        case Icon::automation:
        {
            juce::Path line;
            line.startNewSubPath(point(7, 22));
            line.lineTo(point(12, 14));
            line.lineTo(point(17, 19));
            line.lineTo(point(25, 9));
            g.strokePath(line, juce::PathStrokeType(thickness * scale * 1.5f));
            g.fillEllipse(juce::Rectangle<float>(point(10, 12), point(14, 16)));
            g.fillEllipse(juce::Rectangle<float>(point(15, 17), point(19, 21)));
            break;
        }

        case Icon::sliders:
            strokeLine(8, 11, 24, 11);
            strokeLine(8, 16, 24, 16);
            strokeLine(8, 21, 24, 21);
            g.fillEllipse(juce::Rectangle<float>(point(17, 9), point(21, 13)));
            g.fillEllipse(juce::Rectangle<float>(point(11, 14), point(15, 18)));
            g.fillEllipse(juce::Rectangle<float>(point(18, 19), point(22, 23)));
            break;

        case Icon::wave:
        {
            juce::Path wavePath;
            wavePath.startNewSubPath(point(7, 16));
            for (int step = 0; step <= 18; ++step)
                wavePath.lineTo(point(7.0f + step, 16.0f + std::sin(step * 0.8f) * 6.0f));
            g.strokePath(wavePath, juce::PathStrokeType(thickness * scale * 1.4f));
            break;
        }

        case Icon::chevronDown:
            strokeLine(11, 13, 16, 18);
            strokeLine(16, 18, 21, 13);
            break;

        case Icon::x:
            strokeLine(10, 10, 22, 22);
            strokeLine(22, 10, 10, 22);
            break;

        case Icon::headphones:
            g.drawEllipse(juce::Rectangle<float>(point(9, 8), point(23, 24)), thickness * scale * 1.4f);
            g.fillRect(juce::Rectangle<float>(point(10, 18), point(13, 24)));
            g.fillRect(juce::Rectangle<float>(point(19, 18), point(22, 24)));
            break;

        case Icon::script:
            g.drawRoundedRectangle(juce::Rectangle<float>(point(8, 6), point(24, 26)),
                                   1.5f * scale, thickness * scale * 1.3f);
            strokeLine(11, 11, 21, 11);
            strokeLine(11, 16, 21, 16);
            strokeLine(11, 21, 17, 21);
            break;

        case Icon::note:
        {
            juce::Path page;
            page.startNewSubPath(point(9, 6));
            page.lineTo(point(19, 6));
            page.lineTo(point(24, 11));
            page.lineTo(point(24, 26));
            page.lineTo(point(9, 26));
            page.closeSubPath();
            g.strokePath(page, juce::PathStrokeType(thickness * scale * 1.3f));
            strokeLine(19, 6, 19, 11);
            strokeLine(19, 11, 24, 11);
            strokeLine(12, 16, 21, 16);
            strokeLine(12, 20, 21, 20);
            break;
        }
    }
}

inline void drawTag(juce::Graphics& g, juce::Rectangle<float> area, const juce::String& text,
                    juce::Colour border, juce::Colour fill, juce::Colour textColour)
{
    g.setColour(fill);
    g.fillRoundedRectangle(area, 3.0f);
    g.setColour(border);
    g.drawRoundedRectangle(area, 3.0f, 1.0f);
    g.setColour(textColour);
    g.setFont(mono(6.5f));
    g.drawText(text, area, juce::Justification::centred, false);
}
} // namespace ui
} // namespace tandem
