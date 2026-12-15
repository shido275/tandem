#include "MainComponent.h"
#include "UiKit.h"

namespace tandem
{
using ui::Icon;

namespace
{
constexpr float brandFontSize = 15.0f;
}

TransportBar::TransportBar(Project& projectToUse, AudioEngine& engineToUse)
    : project(projectToUse), engine(engineToUse)
{
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

juce::Rectangle<int> TransportBar::boundsFor(Hit hit) const
{
    const auto width = getWidth();
    const int centre = width / 2;
    const bool compact = compactLayout();
    const int groupX = compact ? juce::jmax(centre - 245, 300) : centre - 245;
    const int actionsX = compact ? width - 264 : width - 473;

    switch (hit)
    {
        case Hit::rewind: return { groupX, 19, 31, 31 };
        case Hit::play: return { groupX + 35, 15, 40, 40 };
        case Hit::stop: return { groupX + 79, 19, 31, 31 };
        case Hit::record: return { groupX + 114, 19, 31, 31 };
        case Hit::loop: return { groupX + 341, 20, 58, 28 };
        case Hit::click: return { groupX + 403, 20, 60, 28 };
        case Hit::projectName: return { 158, 12, compact ? 110 : 176, 46 };
        case Hit::tempo:
            return compact ? juce::Rectangle<int>(actionsX, 12, 68, 46)
                           : juce::Rectangle<int>(juce::jmax(actionsX - 33, centre + 230), 12, 120,
                                                  46);
        case Hit::import:
            return compact ? juce::Rectangle<int>(width - 179, 17, 34, 34)
                           : juce::Rectangle<int>(width - 353, 17, 128, 34);
        case Hit::exportWav:
            return compact ? juce::Rectangle<int>(width - 136, 17, 34, 34)
                           : juce::Rectangle<int>(width - 216, 17, 114, 34);
        case Hit::settings: return { width - 93, 17, 34, 34 };
        case Hit::help: return { width - 50, 17, 34, 34 };
        case Hit::none: break;
    }

    return {};
}

TransportBar::Hit TransportBar::hitAt(int x, int y) const
{
    for (auto hit : { Hit::rewind, Hit::play, Hit::stop, Hit::record, Hit::loop, Hit::click,
                      Hit::tempo, Hit::import, Hit::exportWav, Hit::settings, Hit::help,
                      Hit::projectName })
        if (boundsFor(hit).contains(x, y))
            return hit;

    return Hit::none;
}

void TransportBar::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds();
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff171b22), 0.0f, 0.0f,
                                           juce::Colour(0xff0d1015), 0.0f,
                                           static_cast<float>(bounds.getHeight()), false));
    g.fillRect(bounds);
    g.setColour(Colour::line);
    g.fillRect(0, bounds.getHeight() - 1, bounds.getWidth(), 1);

    // Brand mark: four glowing bars in a rounded tile.
    juce::Rectangle<float> mark(18.0f, 18.0f, 32.0f, 32.0f);
    g.setGradientFill(juce::ColourGradient(Colour::accent.withAlpha(0.14f), mark.getX(), mark.getY(),
                                           ui::accentBlue.withAlpha(0.04f), mark.getRight(),
                                           mark.getBottom(), false));
    g.fillRoundedRectangle(mark, 8.0f);
    g.setColour(Colour::accent.withAlpha(0.22f));
    g.drawRoundedRectangle(mark, 8.0f, 1.0f);

    const float barHeights[4] = { 8.0f, 17.0f, 12.0f, 21.0f };
    const float barOpacities[4] = { 0.55f, 1.0f, 0.8f, 1.0f };

    for (int index = 0; index < 4; ++index)
    {
        const float barHeight = barHeights[index];
        juce::Rectangle<float> bar(mark.getCentreX() - 6.5f + static_cast<float>(index) * 5.0f,
                                   mark.getCentreY() - barHeight * 0.5f, 3.0f, barHeight);
        g.setColour(juce::Colour(0xff4ec4ad).interpolatedWith(juce::Colour(0xff9cefe0), 0.6f)
                        .withAlpha(barOpacities[index]));
        g.fillRoundedRectangle(bar, 1.5f);
    }

    g.setColour(Colour::text);
    g.setFont(ui::sans(brandFontSize, true));
    g.drawText("TANDEM.", 59, 17, 84, 18, juce::Justification::centredLeft, false);
    g.setColour(Colour::accent);
    g.fillRect(59.0f + juce::GlyphArrangement::getStringWidth(ui::sans(brandFontSize, true),
                                                             "TANDEM."),
               27.0f, 3.0f, 3.0f);
    g.setColour(Colour::dim);
    g.setFont(ui::mono(6.5f));
    g.drawText("HYBRID WORKSTATION", 59, 35, 120, 10, juce::Justification::centredLeft, false);

    // Session block.
    g.setColour(Colour::line);
    g.fillRect(146, 18, 1, 32);

    g.setColour(Colour::dim);
    g.setFont(ui::mono(7.0f));
    g.drawText("SESSION", 158, 14, 50, 10, juce::Justification::centredLeft, false);
    g.setColour(juce::Colour(0xff5e9e8f));
    g.setFont(ui::mono(5.5f));
    g.drawText("SAVED LOCALLY", 208, 14, 90, 10, juce::Justification::centredLeft, false);
    g.setColour(Colour::textSoft);
    g.setFont(ui::sans(11.0f, true));
    g.drawText(project.name, 158, 29, compactLayout() ? 110 : 176, 16,
               juce::Justification::centredLeft, true);

    // Transport group.
    const auto rewindArea = boundsFor(Hit::rewind);
    const auto playArea = boundsFor(Hit::play);
    const auto stopArea = boundsFor(Hit::stop);
    const auto recordArea = boundsFor(Hit::record);

    auto paintTransportHover = [&](juce::Rectangle<int> area)
    {
        g.setColour(juce::Colours::white.withAlpha(0.05f));
        g.fillRoundedRectangle(area.toFloat(), 7.0f);
    };

    if (hovered == Hit::rewind)
        paintTransportHover(rewindArea);
    if (hovered == Hit::stop)
        paintTransportHover(stopArea);

    ui::drawIcon(g, Icon::rewind, rewindArea.toFloat().reduced(8.0f),
                 hovered == Hit::rewind ? Colour::text : Colour::muted, 1.4f);
    ui::drawIcon(g, Icon::stop, stopArea.toFloat().reduced(8.0f),
                 hovered == Hit::stop ? Colour::text : Colour::muted, 1.4f);

    g.setColour(juce::Colour(0xffa56c73));
    ui::drawIcon(g, Icon::record, recordArea.toFloat().reduced(9.0f),
                 engine.isRecording() ? juce::Colour(0xffff8b99)
                                      : (hovered == Hit::record ? juce::Colour(0xffff8b99)
                                                                : juce::Colour(0xffa56c73)),
                 1.4f);

    // Play button tile.
    juce::Rectangle<float> playTile = playArea.toFloat();
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff8df0dc), playTile.getX(), playTile.getY(),
                                           juce::Colour(0xff5acab3), playTile.getRight(),
                                           playTile.getBottom(), false));
    g.fillRoundedRectangle(playTile, 10.0f);
    g.setColour(juce::Colour(0xff06251f));
    ui::drawIcon(g, engine.isPlaying() ? Icon::pause : Icon::play,
                 playTile.reduced(engine.isPlaying() ? 11.0f : 10.0f), juce::Colour(0xff06251f), 1.4f);

    // Clock panel.
    const int clockWidth = compactLayout() ? 160 : 172;
    const auto clockArea =
        juce::Rectangle<int>(boundsFor(Hit::loop).getX() - 12 - clockWidth, 13, clockWidth, 42);
    g.setColour(juce::Colour(0xff0b0e12));
    g.fillRoundedRectangle(clockArea.toFloat(), 6.0f);
    g.setColour(juce::Colour(0xff242b34));
    g.drawRoundedRectangle(clockArea.toFloat(), 6.0f, 1.0f);

    const auto tokens = juce::StringArray::fromTokens(clockText, " ", "");
    const auto barText = tokens.size() > 0 ? tokens[0] : "001";
    const auto beatText = tokens.size() > 1 ? tokens[1] : "01";
    const auto tickText = tokens.size() > 2 ? tokens[2] : "000";
    const auto timeText = tokens.size() > 3 ? tokens[3] : "0:00.00";

    const int clockX = clockArea.getX() + 10;
    g.setColour(juce::Colour(0xff57616e));
    g.setFont(ui::mono(6.0f));
    g.drawText("BAR", clockX, clockArea.getY() + 6, 22, 10, juce::Justification::centredLeft, false);
    g.setColour(Colour::accent);
    g.setFont(ui::mono(16.0f, true));
    g.drawText(barText, clockX + 26, clockArea.getY() + 3, 42, 20, juce::Justification::centredLeft,
               false);
    g.setColour(juce::Colour(0xff3d4652));
    g.setFont(ui::mono(9.0f));
    g.drawText(juce::CharPointer_UTF8("\xc2\xb7"), clockX + 66, clockArea.getY() + 7, 10, 12,
               juce::Justification::centred, false);
    g.setColour(juce::Colour(0xffaab5c0));
    g.setFont(ui::mono(11.0f));
    g.drawText(beatText, clockX + 74, clockArea.getY() + 6, 22, 14, juce::Justification::centredLeft,
               false);
    g.setColour(juce::Colour(0xff3d4652));
    g.drawText(juce::CharPointer_UTF8("\xc2\xb7"), clockX + 94, clockArea.getY() + 7, 10, 12,
               juce::Justification::centred, false);
    g.setColour(juce::Colour(0xffaab5c0));
    g.drawText(tickText, clockX + 102, clockArea.getY() + 6, 34, 14, juce::Justification::centredLeft,
               false);

    g.setColour(juce::Colour(0xff5f6b78));
    g.setFont(ui::mono(7.0f));
    g.drawText("TIME", clockX, clockArea.getY() + 23, 30, 10, juce::Justification::centredLeft, false);
    g.drawText(timeText, clockX + 34, clockArea.getY() + 23, 80, 10, juce::Justification::centredLeft,
               false);

    // Loop and click pills.
    auto paintPill = [&](juce::Rectangle<int> area, Icon icon, const juce::String& text, bool active,
                         bool hover)
    {
        const auto base = active ? Colour::accent.withAlpha(0.09f) : juce::Colour(0xff11151a);
        const auto border = active ? Colour::accent.withAlpha(0.34f)
                                   : (hover ? juce::Colour(0xff36404d) : juce::Colour(0xff252c35));
        const auto content = active ? Colour::accent : (hover ? Colour::textSoft : juce::Colour(0xff6f7a87));

        g.setColour(base);
        g.fillRoundedRectangle(area.toFloat(), 5.0f);
        g.setColour(border);
        g.drawRoundedRectangle(area.toFloat(), 5.0f, 1.0f);
        ui::drawIcon(g, icon, juce::Rectangle<float>(static_cast<float>(area.getX() + 7),
                                                     static_cast<float>(area.getY() + 6), 15.0f, 15.0f),
                     content, 1.3f);
        g.setColour(content);
        g.setFont(ui::mono(7.0f));
        g.drawText(text, area.getX() + 27, area.getY(), area.getWidth() - 30, area.getHeight(),
                   juce::Justification::centredLeft, false);
    };

    paintPill(boundsFor(Hit::loop), Icon::loop, "LOOP", project.loopEnabled.load(),
              hovered == Hit::loop);
    paintPill(boundsFor(Hit::click), Icon::metronome, "CLICK", project.metronome.load(),
              hovered == Hit::click);

    // Right side actions.
    const auto tempoArea = boundsFor(Hit::tempo);
    g.setColour(Colour::dim);
    g.setFont(ui::mono(7.0f));
    g.drawText("TEMPO", tempoArea.getX(), 12, 60, 10, juce::Justification::centredLeft, false);
    g.setColour(juce::Colour(0xffdbe3ea));
    g.setFont(ui::mono(15.0f, true));
    g.drawText(juce::String(static_cast<int>(std::round(project.bpm.load()))), tempoArea.getX(), 25,
               40, 20, juce::Justification::centredLeft, false);
    g.setColour(Colour::dim);
    g.setFont(ui::mono(6.5f));
    g.drawText("BPM", tempoArea.getX() + 40, 31, 24, 10, juce::Justification::centredLeft, false);
    if (!compactLayout())
    {
        g.setColour(Colour::line);
        g.fillRect(tempoArea.getX() + 68, 14, 1, 38);
        g.setColour(Colour::muted);
        g.setFont(ui::mono(10.0f));
        g.drawText("4 / 4", tempoArea.getX() + 77, 24, 40, 16,
                   juce::Justification::centredLeft, false);
    }

    auto paintAction = [&](juce::Rectangle<int> area, const juce::String& text, Icon icon,
                           juce::Colour iconColour, bool busy)
    {
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff1b2028), 0.0f,
                                               static_cast<float>(area.getY()),
                                               juce::Colour(0xff151920), 0.0f,
                                               static_cast<float>(area.getBottom()), false));
        g.fillRoundedRectangle(area.toFloat(), 6.0f);
        g.setColour(busy ? ui::accentBlue.withAlpha(0.36f) : juce::Colour(0xff2c343e));
        g.drawRoundedRectangle(area.toFloat(), 6.0f, 1.0f);
        if (area.getWidth() < 60)
        {
            ui::drawIcon(g, icon, area.toFloat().reduced(9.0f), iconColour, 1.3f);
            return;
        }

        ui::drawIcon(g, icon, juce::Rectangle<float>(static_cast<float>(area.getX() + 10),
                                                     static_cast<float>(area.getY() + 9), 15.0f, 15.0f),
                     iconColour, 1.3f);
        g.setColour(Colour::textSoft);
        g.setFont(ui::mono(7.5f));
        g.drawText(text, area.getX() + 32, area.getY(), area.getWidth() - 38, area.getHeight(),
                   juce::Justification::centredLeft, false);
    };

    paintAction(boundsFor(Hit::import), "IMPORT AUDIO", Icon::upload, Colour::accent, false);
    paintAction(boundsFor(Hit::exportWav), "EXPORT WAV", Icon::download, ui::accentBlue, false);

    auto paintSquare = [&](juce::Rectangle<int> area, Icon icon, bool hover)
    {
        g.setColour(hover ? juce::Colour(0xff1a2028) : juce::Colour(0xff14191f));
        g.fillRoundedRectangle(area.toFloat(), 6.0f);
        g.setColour(hover ? juce::Colour(0xff46515d) : juce::Colour(0xff2c343e));
        g.drawRoundedRectangle(area.toFloat(), 6.0f, 1.0f);
        ui::drawIcon(g, icon, area.toFloat().reduced(9.0f), hover ? Colour::accent : juce::Colour(0xff788491),
                     1.3f);
    };

    paintSquare(boundsFor(Hit::settings), Icon::settings, hovered == Hit::settings);
    paintSquare(boundsFor(Hit::help), Icon::help, hovered == Hit::help);
}

void TransportBar::mouseMove(const juce::MouseEvent& event)
{
    const auto hit = hitAt(event.x, event.y);

    if (hit != hovered)
    {
        hovered = hit;
        repaint();
    }
}

void TransportBar::mouseExit(const juce::MouseEvent&)
{
    if (hovered != Hit::none)
    {
        hovered = Hit::none;
        repaint();
    }
}

void TransportBar::mouseDown(const juce::MouseEvent& event)
{
    pressed = hitAt(event.x, event.y);

    if (pressed == Hit::tempo)
    {
        draggingTempo = true;
        tempoStart = project.bpm.load();
        dragStartY = static_cast<double>(event.y);
        return;
    }

}

void TransportBar::mouseDrag(const juce::MouseEvent& event)
{
    if (!draggingTempo)
        return;

    const auto delta = (dragStartY - static_cast<double>(event.y)) * 0.5;
    project.bpm.store(juce::jlimit(40.0, 240.0, tempoStart + delta));
    repaint();
}

void TransportBar::mouseUp(const juce::MouseEvent&)
{
    const auto hit = pressed;
    pressed = Hit::none;
    draggingTempo = false;

    switch (hit)
    {
        case Hit::rewind: engine.seek(0.0); if (onReturnToZero) onReturnToZero(); break;
        case Hit::play: if (onPlay) onPlay(); break;
        case Hit::stop: if (onStop) onStop(); break;
        case Hit::record: if (onRecord) onRecord(); break;
        case Hit::loop: if (onToggleLoop) onToggleLoop(); break;
        case Hit::click: if (onToggleMetronome) onToggleMetronome(); break;
        case Hit::import: if (onImport) onImport(); break;
        case Hit::exportWav: if (onExport) onExport(); break;
        case Hit::settings: if (onOpenPreferences) onOpenPreferences(); break;
        case Hit::help: if (onShowShortcuts) onShowShortcuts(); break;
        case Hit::projectName: if (onFileMenu) onFileMenu(); break;
        default: break;
    }

    repaint();
}

void TransportBar::mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
{
    if (!boundsFor(Hit::tempo).contains(event.x, event.y))
        return;

    project.bpm.store(juce::jlimit(40.0, 240.0, project.bpm.load() + (wheel.deltaY > 0 ? 1.0 : -1.0)));
    repaint();
}

void TransportBar::refresh()
{
    repaint();
}
} // namespace tandem
