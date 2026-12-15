#include "MainComponent.h"
#include "UiKit.h"

namespace tandem
{
using ui::Icon;

namespace
{
juce::String presetLabel(const Track& track)
{
    if (track.instrument.equalsIgnoreCase("Audio"))
        return "AUDIO INPUT";

    return track.instrument.toUpperCase();
}

float clipLeft(const Clip& clip, double pxPerBeat, double scrollX)
{
    return static_cast<float>(ui::headerWidth + clip.start * pxPerBeat - scrollX);
}
} // namespace

ArrangementView::ArrangementView(Project& projectToUse, AudioEngine& engineToUse)
    : project(projectToUse), engine(engineToUse)
{
}

void ArrangementView::setSelection(int trackIndex, int clipIndex)
{
    selectedTrack = trackIndex;
    selectedClip = clipIndex;
    repaint();
}

void ArrangementView::setHistoryState(bool undoAvailable, bool redoAvailable)
{
    canUndo = undoAvailable;
    canRedo = redoAvailable;
    repaint();
}

void ArrangementView::setPxPerBeat(double value)
{
    pxPerBeat = juce::jlimit(32.0, 120.0, value);
    repaint();
}

void ArrangementView::refresh()
{
    repaint();
}

void ArrangementView::focusSelectedClip()
{
    if (selectedTrack < 0 || selectedTrack >= static_cast<int>(project.tracks.size()))
        return;

    auto& track = *project.tracks[static_cast<size_t>(selectedTrack)];

    if (selectedClip < 0 || selectedClip >= static_cast<int>(track.clips.size()))
        return;

    const auto& clip = track.clips[static_cast<size_t>(selectedClip)];
    const auto visibleWidth = juce::jmax(120, getWidth() - ui::headerWidth);
    const auto clipCentre = clip.start * pxPerBeat + clip.length * pxPerBeat * 0.5;

    if (clipCentre < scrollX + 40 || clipCentre > scrollX + visibleWidth - 40)
        scrollX = juce::jmax(0.0, clipCentre - visibleWidth * 0.5);

    repaint();
}

double ArrangementView::beatAtX(double x) const
{
    return juce::jlimit(0.0, project.lengthBeats(),
                        (x - ui::headerWidth + scrollX) / juce::jmax(1.0, pxPerBeat));
}

double ArrangementView::xForBeat(double beat) const
{
    return ui::headerWidth + beat * pxPerBeat - scrollX;
}

double ArrangementView::snapValue(double beat) const
{
    const auto snap = project.snap.load();

    if (snap <= 0.0)
        return beat;

    return std::round(beat / snap) * snap;
}

juce::Rectangle<float> ArrangementView::laneBounds(int trackIndex) const
{
    return { static_cast<float>(ui::headerWidth),
             static_cast<float>(ui::toolbarHeight + ui::rulerHeight + trackIndex * ui::rowHeight),
             static_cast<float>(juce::jmax(0, getWidth() - ui::headerWidth)),
             static_cast<float>(ui::rowHeight) };
}

juce::Rectangle<float> ArrangementView::clipBounds(int trackIndex, int clipIndex) const
{
    if (trackIndex < 0 || trackIndex >= static_cast<int>(project.tracks.size()))
        return {};

    auto& track = *project.tracks[static_cast<size_t>(trackIndex)];

    if (clipIndex < 0 || clipIndex >= static_cast<int>(track.clips.size()))
        return {};

    const auto& clip = track.clips[static_cast<size_t>(clipIndex)];
    const auto lane = laneBounds(trackIndex);
    const auto left = clipLeft(clip, pxPerBeat, scrollX);
    const auto width = juce::jmax(24.0f, static_cast<float>(clip.length * pxPerBeat - 2.0));

    return { left, lane.getY() + 8.0f, width, lane.getHeight() - 17.0f };
}

int ArrangementView::trackAt(int y) const
{
    const auto start = ui::toolbarHeight + ui::rulerHeight;

    if (y < start)
        return -1;

    const int index = (y - start) / ui::rowHeight;
    return index < static_cast<int>(project.tracks.size()) ? index : -1;
}

int ArrangementView::clipAt(int trackIndex, double x) const
{
    if (trackIndex < 0 || trackIndex >= static_cast<int>(project.tracks.size()))
        return -1;

    auto& track = *project.tracks[static_cast<size_t>(trackIndex)];

    for (int index = 0; index < static_cast<int>(track.clips.size()); ++index)
        if (clipBounds(trackIndex, index).contains(static_cast<float>(x),
                                                   static_cast<float>(ui::toolbarHeight
                                                                      + ui::rulerHeight
                                                                      + trackIndex * ui::rowHeight
                                                                      + ui::rowHeight / 2)))
            return index;

    return -1;
}

int ArrangementView::markerAt(int x) const
{
    for (int index = 0; index < static_cast<int>(project.markers.size()); ++index)
        if (std::abs(x - static_cast<int>(xForBeat(project.markers[static_cast<size_t>(index)].beat))) < 8)
            return index;

    return -1;
}

juce::Rectangle<int> ArrangementView::toolbarButton(int index) const
{
    const auto width = getWidth();
    int x = width - 12;

    const auto zoomIn = juce::Rectangle<int>(x - 25, 6, 25, 25);
    x -= 27;
    const auto zoomValue = juce::Rectangle<int>(x - 22, 6, 22, 25);
    x -= 22;
    const auto zoomOut = juce::Rectangle<int>(x - 25, 6, 25, 25);
    x -= 25 + 7;
    const auto snap = juce::Rectangle<int>(x - 58, 6, 58, 25);
    x -= 58 + 5;
    const auto addTrack = juce::Rectangle<int>(x - 62, 6, 62, 25);
    x -= 62 + 4;
    const auto addClip = juce::Rectangle<int>(x - 56, 6, 56, 25);
    x -= 56 + 8;
    const auto del = juce::Rectangle<int>(x - 25, 6, 25, 25);
    x -= 27;
    const auto dup = juce::Rectangle<int>(x - 25, 6, 25, 25);
    x -= 27;
    const auto split = juce::Rectangle<int>(x - 25, 6, 25, 25);
    x -= 27;
    const auto marker = juce::Rectangle<int>(x - 25, 6, 25, 25);
    x -= 25 + 8;
    const auto redo = juce::Rectangle<int>(x - 25, 6, 25, 25);
    x -= 27;
    const auto undo = juce::Rectangle<int>(x - 25, 6, 25, 25);

    switch (index)
    {
        case 0: return undo;
        case 1: return redo;
        case 2: return marker;
        case 3: return split;
        case 4: return dup;
        case 5: return del;
        case 6: return addClip;
        case 7: return addTrack;
        case 8: return snap;
        case 9: return zoomOut;
        case 10: return zoomIn;
        case 11: return zoomValue;
        default: return {};
    }
}

int ArrangementView::toolbarHit(int x, int y) const
{
    for (int index = 0; index < 11; ++index)
        if (toolbarButton(index).contains(x, y))
            return index;

    return -1;
}

int ArrangementView::headerButtonAt(int trackIndex, int x, int y) const
{
    if (trackIndex < 0 || trackIndex >= static_cast<int>(project.tracks.size()))
        return -1;

    const int rowY = ui::toolbarHeight + ui::rulerHeight + trackIndex * ui::rowHeight;
    const int buttonY = rowY + 43;
    const int right = ui::headerWidth - 10 - 42;

    if (y < buttonY || y > buttonY + 18)
        return -1;

    for (int index = 0; index < 3; ++index)
    {
        const int buttonX = right - (3 - index) * 20;

        if (x >= buttonX && x < buttonX + 18)
            return index;
    }

    return -1;
}

void ArrangementView::paint(juce::Graphics& g)
{
    const auto width = getWidth();
    const auto height = getHeight();
    const auto beatsPerBar = juce::jmax(1, project.beatsPerBar.load());
    const auto beats = project.lengthBeats();
    const auto contentWidth = static_cast<int>(std::ceil(beats * pxPerBeat));
    const auto laneWidth = juce::jmax(0, width - ui::headerWidth);
    const auto maxScroll = juce::jmax(0.0, static_cast<double>(contentWidth - laneWidth));

    scrollX = juce::jlimit(0.0, maxScroll, scrollX);

    g.fillAll(juce::Colour(0xff0a0d11));

    // ---- Toolbar ----------------------------------------------------------
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff12161c), 0.0f, 0.0f,
                                           juce::Colour(0xff0e1116), 0.0f,
                                           static_cast<float>(ui::toolbarHeight), false));
    g.fillRect(0, 0, width, ui::toolbarHeight);
    g.setColour(Colour::line);
    g.fillRect(0, ui::toolbarHeight - 1, width, 1);

    ui::drawIcon(g, Icon::grid, juce::Rectangle<float>(13.0f, 12.0f, 15.0f, 15.0f),
                 Colour::accent.withAlpha(0.8f), 1.2f);
    g.setColour(juce::Colour(0xffaeb8c3));
    g.setFont(ui::mono(8.0f));
    g.drawText("ARRANGEMENT", 35, 10, 92, 18, juce::Justification::centredLeft, false);
    g.setColour(juce::Colour(0xff586472));
    g.setFont(ui::mono(6.5f));
    g.drawText(juce::String(project.tracks.size()) + " TRACKS\xc2\xb7 " + juce::String(project.bars.load())
                   + " BARS",
               132, 10, 140, 18, juce::Justification::centredLeft, false);
    g.setColour(juce::Colour(0xff535e6a));
    g.setFont(ui::sans(9.0f));
    g.drawText("Double-click a lane to draw. Drag clips to move.", 300, 10,
               juce::jmax(0, width - 820), 18, juce::Justification::centredLeft, true);

    auto paintTool = [&](juce::Rectangle<int> area, Icon icon, bool enabled, bool danger = false)
    {
        g.setColour(juce::Colour(0xff14191f));
        g.fillRoundedRectangle(area.toFloat(), 4.0f);
        g.setColour(juce::Colour(0xff27303a));
        g.drawRoundedRectangle(area.toFloat(), 4.0f, 1.0f);
        g.setColour(enabled ? (danger ? juce::Colour(0xffa06a74) : juce::Colour(0xff74808c))
                            : juce::Colour(0xff3a444f));
        ui::drawIcon(g, icon, area.toFloat().reduced(6.0f),
                     enabled ? (danger ? juce::Colour(0xffa06a74) : juce::Colour(0xff74808c))
                             : juce::Colour(0xff3a444f),
                     1.3f);
    };

    const bool hasClip = selectedClip >= 0;

    paintTool(toolbarButton(0), Icon::undo, canUndo);
    paintTool(toolbarButton(1), Icon::redo, canRedo);
    paintTool(toolbarButton(2), Icon::flag, true);
    paintTool(toolbarButton(3), Icon::scissors, hasClip);
    paintTool(toolbarButton(4), Icon::copy, hasClip);
    paintTool(toolbarButton(5), Icon::trash, hasClip, true);

    auto paintSmallAction = [&](juce::Rectangle<int> area, Icon icon, const juce::String& text)
    {
        g.setColour(juce::Colour(0xff171c23));
        g.fillRoundedRectangle(area.toFloat(), 4.0f);
        g.setColour(juce::Colour(0xff29313b));
        g.drawRoundedRectangle(area.toFloat(), 4.0f, 1.0f);
        ui::drawIcon(g, icon, juce::Rectangle<float>(static_cast<float>(area.getX() + 8),
                                                     static_cast<float>(area.getY() + 6), 14.0f, 14.0f),
                     juce::Colour(0xff8e99a5), 1.2f);
        g.setColour(juce::Colour(0xff8e99a5));
        g.setFont(ui::mono(7.0f));
        g.drawText(text, area.getX() + 27, area.getY(), area.getWidth() - 31, area.getHeight(),
                   juce::Justification::centredLeft, false);
    };

    paintSmallAction(toolbarButton(6), Icon::plus, "CLIP");
    paintSmallAction(toolbarButton(7), Icon::piano, "TRACK");

    // Snap control.
    const auto snapArea = toolbarButton(8);
    g.setColour(juce::Colour(0xff12161b));
    g.fillRoundedRectangle(snapArea.toFloat(), 4.0f);
    g.setColour(juce::Colour(0xff29313b));
    g.drawRoundedRectangle(snapArea.toFloat(), 4.0f, 1.0f);
    ui::drawIcon(g, Icon::magnet, juce::Rectangle<float>(static_cast<float>(snapArea.getX() + 8),
                                                         static_cast<float>(snapArea.getY() + 6), 14.0f, 14.0f),
                 juce::Colour(0xff6f7a86), 1.2f);
    const auto snap = project.snap.load();
    const auto snapText = snap <= 0.0 ? juce::String("OFF")
                                      : snap == 0.25 ? juce::String("1/16")
                                                     : snap == 0.5 ? juce::String("1/8")
                                                                   : juce::String("1/4");
    g.setColour(juce::Colour(0xff7c8894));
    g.setFont(ui::mono(6.5f));
    g.drawText(snapText, snapArea.getX() + 26, snapArea.getY(), 30, snapArea.getHeight(),
               juce::Justification::centredLeft, false);
    ui::drawIcon(g, Icon::chevronDown,
                 juce::Rectangle<float>(static_cast<float>(snapArea.getRight() - 14),
                                        static_cast<float>(snapArea.getY() + 8), 8.0f, 8.0f),
                 juce::Colour(0xff5f6b77), 1.0f);

    ui::drawIcon(g, Icon::zoomOut,
                 juce::Rectangle<float>(static_cast<float>(toolbarButton(9).getX() + 5),
                                        static_cast<float>(toolbarButton(9).getY() + 5), 15.0f, 15.0f),
                 juce::Colour(0xff6f7a86), 1.2f);
    g.setColour(juce::Colour(0xff5f6b77));
    g.setFont(ui::mono(6.5f));
    g.drawText(juce::String(juce::roundToInt(pxPerBeat)), toolbarButton(11),
               juce::Justification::centred, false);
    ui::drawIcon(g, Icon::zoomIn,
                 juce::Rectangle<float>(static_cast<float>(toolbarButton(10).getX() + 5),
                                        static_cast<float>(toolbarButton(10).getY() + 5), 15.0f, 15.0f),
                 juce::Colour(0xff6f7a86), 1.2f);

    // ---- Ruler ------------------------------------------------------------
    const int rulerY = ui::toolbarHeight;
    const int loopY = rulerY;
    const int mainRulerY = rulerY + ui::loopStripHeight;
    const int mainRulerH = ui::rulerHeight - ui::loopStripHeight;

    // Corner block.
    g.setColour(juce::Colour(0xff0f1318));
    g.fillRect(0, rulerY, ui::headerWidth, ui::rulerHeight);
    g.setGradientFill(juce::ColourGradient(Colour::accent.withAlpha(0.035f), 0.0f,
                                           static_cast<float>(rulerY), juce::Colours::transparentBlack,
                                           static_cast<float>(ui::headerWidth),
                                           static_cast<float>(rulerY + ui::rulerHeight), false));
    g.fillRect(0, rulerY, ui::headerWidth, ui::rulerHeight);
    g.setColour(Colour::line);
    g.fillRect(ui::headerWidth - 1, rulerY, 1, ui::rulerHeight);
    g.fillRect(0, rulerY + ui::rulerHeight - 1, width, 1);
    g.setColour(juce::Colour(0xff9ba6b2));
    g.setFont(ui::mono(7.0f));
    g.drawText("TRACK / CHANNEL", 13, rulerY + 13, 160, 12, juce::Justification::centredLeft,
               false);
    g.setColour(Colour::accent);
    g.fillEllipse(13.0f, static_cast<float>(rulerY + 48), 4.0f, 4.0f);
    g.setColour(juce::Colour(0xff56616e));
    g.setFont(ui::mono(6.0f));
    g.drawText("48 kHz \xc2\xb7 24 bit", 22, rulerY + 44, 120, 12, juce::Justification::centredLeft,
               false);

    // Loop strip.
    g.setColour(juce::Colour(0xff0c0f13));
    g.fillRect(ui::headerWidth, loopY, width - ui::headerWidth, ui::loopStripHeight);
    g.setColour(juce::Colour(0xff1c222a));
    g.fillRect(ui::headerWidth, loopY + ui::loopStripHeight - 1, width - ui::headerWidth, 1);

    for (double beat = 0.0; beat < beats; beat += 1.0)
    {
        const auto x = static_cast<float>(xForBeat(beat));

        if (x < ui::headerWidth || x > width)
            continue;

        g.setColour(juce::Colour(0xff1e242c));
        g.fillRect(x, static_cast<float>(loopY), 1.0f, static_cast<float>(ui::loopStripHeight));
    }

    g.setColour(juce::Colour(0xff46515e));
    g.setFont(ui::mono(6.0f));
    g.drawText("LOOP RANGE", ui::headerWidth + 8, loopY + 5, 90, 12,
               juce::Justification::centredLeft, false);

    const auto loopLeft = static_cast<float>(xForBeat(project.loopStart.load()));
    const auto loopRight = static_cast<float>(xForBeat(project.loopEnd.load()));
    juce::Rectangle<float> loopArea(loopLeft, static_cast<float>(loopY + 4),
                                    juce::jmax(3.0f, loopRight - loopLeft), 11.0f);
    const bool loopOn = project.loopEnabled.load();
    g.setColour(loopOn ? Colour::accent.withAlpha(0.15f) : ui::accentBlue.withAlpha(0.09f));
    g.fillRoundedRectangle(loopArea, 2.0f);
    g.setColour(loopOn ? Colour::accent.withAlpha(0.55f) : ui::accentBlue.withAlpha(0.24f));
    g.drawRoundedRectangle(loopArea, 2.0f, 1.0f);
    g.setColour(juce::Colour(0xffcbfff5).withAlpha(0.4f));
    g.fillRect(loopArea.getX() + 1.0f, loopArea.getY() + 2.0f, 2.0f, loopArea.getHeight() - 4.0f);
    g.fillRect(loopArea.getRight() - 3.0f, loopArea.getY() + 2.0f, 2.0f, loopArea.getHeight() - 4.0f);

    // Main ruler with bar markers.
    g.setColour(juce::Colour(0xff0d1116));
    g.fillRect(ui::headerWidth, mainRulerY, width - ui::headerWidth, mainRulerH);

    for (int bar = 0; bar < project.bars.load(); ++bar)
    {
        const auto x = static_cast<float>(xForBeat(bar * beatsPerBar));

        if (x < ui::headerWidth - 1 || x > width)
            continue;

        g.setColour(juce::Colours::white.withAlpha(0.11f));
        g.fillRect(x, static_cast<float>(mainRulerY), 1.0f, static_cast<float>(mainRulerH));
        g.setColour(juce::Colour(0xff687482));
        g.setFont(ui::mono(8.0f));
        g.drawText(juce::String(bar + 1), static_cast<int>(x) + 6, mainRulerY + 6, 30, 12,
                   juce::Justification::centredLeft, false);
    }

    // Markers.
    for (const auto& marker : project.markers)
    {
        const auto x = static_cast<float>(xForBeat(marker.beat));

        if (x < ui::headerWidth - 20 || x > width)
            continue;

        juce::Rectangle<float> flag(x + 1.0f, static_cast<float>(mainRulerY + mainRulerH - 17),
                                    juce::jmin(74.0f, static_cast<float>(width) - x - 4.0f), 15.0f);
        g.setColour(Colour::accent.withAlpha(0.18f));
        g.fillRoundedRectangle(flag, 2.0f);
        g.setColour(Colour::accent.withAlpha(0.48f));
        g.drawRoundedRectangle(flag, 2.0f, 1.0f);
        ui::drawIcon(g, Icon::flag, flag.removeFromLeft(12.0f).reduced(2.0f),
                     Colour::accent, 1.0f);
        g.setColour(Colour::accent);
        g.setFont(ui::mono(5.5f));
        g.drawText(marker.name.toUpperCase(), flag.withTrimmedLeft(1.0f),
                   juce::Justification::centredLeft, true);
    }

    // Playhead in ruler.
    const auto playheadX = static_cast<float>(xForBeat(engine.position()));
    g.setColour(Colour::playhead);
    g.fillRect(playheadX, static_cast<float>(rulerY), 1.0f, static_cast<float>(ui::rulerHeight));
    juce::Path head;
    head.addTriangle(playheadX - 4.5f, static_cast<float>(rulerY + ui::rulerHeight - 1),
                     playheadX + 4.5f, static_cast<float>(rulerY + ui::rulerHeight - 1),
                     playheadX, static_cast<float>(rulerY + ui::rulerHeight + 5));
    g.fillPath(head);

    // ---- Tracks ------------------------------------------------------------
    const int tracksTop = ui::toolbarHeight + ui::rulerHeight;
    const int footerSpace = 28;

    for (int trackIndex = 0; trackIndex < static_cast<int>(project.tracks.size()); ++trackIndex)
    {
        auto& track = *project.tracks[static_cast<size_t>(trackIndex)];
        const auto lane = laneBounds(trackIndex);

        if (lane.getY() > height)
            break;

        // Header.
        const bool trackSelected = trackIndex == selectedTrack;
        g.setColour(trackSelected ? ui::headerSelectedColour : ui::headerColour);
        g.fillRect(0, static_cast<int>(lane.getY()), ui::headerWidth, ui::rowHeight);
        g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.02f), 0.0f,
                                               lane.getY(), juce::Colours::transparentBlack,
                                               static_cast<float>(ui::headerWidth), lane.getY(), false));
        g.fillRect(0, static_cast<int>(lane.getY()), ui::headerWidth, ui::rowHeight);
        g.setColour(track.colour.withAlpha(trackSelected ? 1.0f : 0.82f));
        g.fillRect(0, static_cast<int>(lane.getY()), 3, ui::rowHeight);

        const int indexY = static_cast<int>(lane.getY()) + 14;
        g.setColour(juce::Colour(0xff46515e));
        g.setFont(ui::mono(7.0f));
        g.drawText(juce::String(trackIndex + 1).paddedLeft('0', 2), 14, indexY, 20, 14,
                   juce::Justification::centredLeft, false);

        g.setColour(juce::Colour(0xffcfd7df));
        g.setFont(ui::sans(11.5f, true));
        g.drawText(track.name, 34, indexY - 2, ui::headerWidth - 78, 18,
                   juce::Justification::centredLeft, true);

        juce::Rectangle<int> badge(ui::headerWidth - 30, indexY, 20, 18);
        g.setColour(juce::Colour(0xff11151a));
        g.fillRoundedRectangle(badge.toFloat(), 3.0f);
        g.setColour(juce::Colour(0xff29313a));
        g.drawRoundedRectangle(badge.toFloat(), 3.0f, 1.0f);
        ui::drawIcon(g, track.instrument.equalsIgnoreCase("Audio") ? Icon::wave : Icon::piano,
                     badge.toFloat().reduced(3.5f), juce::Colour(0xff66717e), 1.2f);

        const int bottomY = indexY + 27;
        g.setColour(juce::Colour(0xff5d6875));
        g.setFont(ui::mono(6.0f));
        g.drawText(presetLabel(track), 34, bottomY, 96, 14, juce::Justification::centredLeft,
                   true);

        // M / S / R buttons.
        const bool isAudio = track.instrument.equalsIgnoreCase("Audio");
        const int buttonCount = isAudio ? 3 : 2;
        const int right = ui::headerWidth - 10 - 42;

        for (int button = 0; button < buttonCount; ++button)
        {
            const int buttonX = right - (buttonCount - button) * 20;
            const bool active = button == 0 ? track.mute.load()
                                            : button == 1 ? track.solo.load() : track.armed.load();
            juce::Rectangle<float> area(static_cast<float>(buttonX), static_cast<float>(bottomY),
                                        18.0f, 17.0f);
            g.setColour(active ? (button == 0 ? Colour::amber.withAlpha(0.12f)
                                             : button == 1 ? ui::soloYellow.withAlpha(0.12f)
                                                           : Colour::danger.withAlpha(0.14f))
                               : juce::Colour(0xff12161b));
            g.fillRoundedRectangle(area, 3.0f);
            g.setColour(active ? (button == 0 ? Colour::amber.withAlpha(0.45f)
                                             : button == 1 ? ui::soloYellow.withAlpha(0.5f)
                                                           : Colour::danger.withAlpha(0.52f))
                               : juce::Colour(0xff2a323c));
            g.drawRoundedRectangle(area, 3.0f, 1.0f);
            g.setColour(active ? (button == 0 ? Colour::amber
                                             : button == 1 ? ui::soloYellow
                                                           : juce::Colour(0xffff8b99))
                               : juce::Colour(0xff687481));
            g.setFont(ui::mono(6.5f));
            g.drawText(button == 0 ? "M" : button == 1 ? "S" : "R", area.toNearestInt(),
                       juce::Justification::centred, false);
        }

        g.setColour(juce::Colour(0xff505b68));
        g.setFont(ui::mono(6.0f));
        g.drawText(ui::dbLabel(track.gain.load()) + " dB", ui::headerWidth - 48, bottomY, 38, 14,
                   juce::Justification::centredRight, false);

        g.setColour(Colour::line);
        g.fillRect(0, static_cast<int>(lane.getBottom()) - 1, static_cast<int>(lane.getRight()),
                   1);

        // Lane background and grid.
        g.setColour(trackSelected ? ui::laneSelectedColour : ui::laneColour);
        g.fillRect(lane);

        for (double beat = 0.0; beat <= beats; beat += 0.25)
        {
            const auto x = static_cast<float>(xForBeat(beat));

            if (x < ui::headerWidth || x > width)
                continue;

            const bool isBar = std::abs(std::fmod(beat, static_cast<double>(beatsPerBar))) < 0.001;
            const bool isBeat = std::abs(beat - std::round(beat)) < 0.001;
            g.setColour(juce::Colours::white.withAlpha(isBar ? 0.075f : isBeat ? 0.05f : 0.022f));
            g.fillRect(x, lane.getY(), 1.0f, lane.getHeight());
        }

        // Clips.
        for (int clipIndex = 0; clipIndex < static_cast<int>(track.clips.size()); ++clipIndex)
        {
            const auto& clip = track.clips[static_cast<size_t>(clipIndex)];

            if (clip.start >= beats)
                continue;

            auto area = clipBounds(trackIndex, clipIndex);

            if (area.getRight() < static_cast<float>(ui::headerWidth))
                continue;

            const bool selected = trackIndex == selectedTrack && clipIndex == selectedClip;
            auto base = clip.colour;
            auto topMix = ui::mix(base, juce::Colour(0xff151a21), 0.7f);
            auto bottomMix = ui::mix(base, juce::Colour(0xff11151b), 0.88f);

            g.setGradientFill(juce::ColourGradient(topMix, area.getX(), area.getY(), bottomMix,
                                                   area.getX(), area.getBottom(), false));
            g.fillRoundedRectangle(area, 5.0f);
            g.setColour(selected ? ui::mix(base, juce::Colours::white, 0.82f)
                                 : ui::mix(base, juce::Colour(0xff252c35), 0.55f));
            g.drawRoundedRectangle(area, 5.0f, selected ? 1.4f : 1.0f);

            juce::Rectangle<float> head(area.getX() + 1.0f, area.getY() + 1.0f,
                                        area.getWidth() - 2.0f, 19.0f);
            g.setColour(juce::Colour(0xff070a0e).withAlpha(0.25f));
            g.fillRect(head);
            g.setColour(ui::mix(base, juce::Colours::transparentBlack, 0.2f));
            g.fillRect(head.getX(), head.getBottom(), head.getWidth(), 1.0f);

            auto headText = head.reduced(7.0f, 0.0f);
            g.setColour(juce::Colour(0xffedf1f4));
            g.setFont(ui::sans(9.0f, true));
            g.drawText(clip.name, headText, juce::Justification::centredLeft, true);

            const auto tagText = clip.isAudio() ? juce::String("AUDIO")
                                                : juce::String(clip.notes.size()) + " NOTES";
            g.setColour(ui::mix(base, juce::Colour(0xffcbd3db), 0.25f));
            g.setFont(ui::mono(5.5f));
            g.drawText(tagText, headText, juce::Justification::centredRight, false);

            auto body = area.withTrimmedTop(20.0f).reduced(4.0f, 2.0f);

            if (!clip.isAudio() && clip.notes.empty())
            {
                g.setColour(juce::Colours::white.withAlpha(0.36f));
                g.setFont(ui::mono(5.5f));
                g.drawText("EMPTY MIDI CLIP", body, juce::Justification::centredLeft, false);
            }
            else if (!clip.isAudio())
            {
                int low = 127;
                int high = 0;

                for (const auto& note : clip.notes)
                {
                    low = juce::jmin(low, note.pitch);
                    high = juce::jmax(high, note.pitch);
                }

                const double span = juce::jmax(7, high - low);

                for (const auto& note : clip.notes)
                {
                    const auto noteX = body.getX()
                                       + static_cast<float>(note.start / juce::jmax(0.01, clip.length))
                                             * body.getWidth();
                    const auto noteW = juce::jmax(
                        1.5f, static_cast<float>(note.length / juce::jmax(0.01, clip.length))
                                  * body.getWidth());
                    const auto noteY = body.getBottom()
                                       - static_cast<float>((note.pitch - low) / span)
                                             * (body.getHeight() - 5.0f)
                                       - 5.0f;

                    if (noteX > body.getRight())
                        continue;

                    g.setColour(juce::Colours::white.withAlpha(0.45f + note.velocity * 0.55f));
                    g.fillRect(noteX, noteY, juce::jmin(noteW, body.getRight() - noteX), 4.0f);
                }
            }
            else if (clip.audioBuffer != nullptr)
            {
                const auto samples = clip.audioBuffer->getNumSamples();
                const auto* data = clip.audioBuffer->getReadPointer(0);
                const int points = juce::jmax(1, static_cast<int>(body.getWidth()));

                for (int point = 0; point < points; ++point)
                {
                    const int sample = static_cast<int>(static_cast<double>(point) / points * samples);

                    if (sample >= samples)
                        break;

                    const float level = std::abs(data[sample]);
                    const auto barHeight = juce::jlimit(1.0f, body.getHeight(), level * body.getHeight());
                    g.setColour(ui::mix(base, juce::Colour(0xfff1f6fa), 0.4f).withAlpha(0.52f));
                    g.fillRect(body.getX() + point, body.getCentreY() - barHeight * 0.5f, 1.0f,
                               barHeight);
                }
            }

            if (selected)
            {
                g.setGradientFill(juce::ColourGradient(juce::Colours::transparentBlack,
                                                       area.getRight() - 8.0f, area.getY(),
                                                       juce::Colours::white.withAlpha(0.14f),
                                                       area.getRight(), area.getY(), false));
                g.fillRect(juce::Rectangle<float>(area.getRight() - 7.0f, area.getY() + 1.0f, 6.0f,
                                                  area.getHeight() - 2.0f));
            }
        }

        if (track.instrument.equalsIgnoreCase("Audio") && track.clips.empty())
        {
            ui::drawIcon(g, Icon::upload,
                         juce::Rectangle<float>(static_cast<float>(ui::headerWidth + 22),
                                                lane.getCentreY() - 7.0f, 14.0f, 14.0f),
                         juce::Colour(0xff52606d), 1.1f);
            g.setColour(juce::Colour(0xff46515e));
            g.setFont(ui::mono(6.5f));
            g.drawText("DROP OR IMPORT AUDIO TO THIS TRACK", ui::headerWidth + 42,
                       static_cast<int>(lane.getCentreY() - 8), 260, 16,
                       juce::Justification::centredLeft, false);
        }
    }

    // Lane playhead.
    g.setColour(Colour::playhead.withAlpha(0.72f));
    g.fillRect(playheadX, static_cast<float>(tracksTop), 1.0f,
               juce::jmax(0.0f, static_cast<float>(height - tracksTop)));

    // Track area below the last row.
    const int usedBottom = tracksTop + static_cast<int>(project.tracks.size()) * ui::rowHeight;

    if (usedBottom < height)
    {
        g.setColour(juce::Colour(0xff0a0d11));
        g.fillRect(0, usedBottom, width, height - usedBottom);
    }

    g.setColour(Colour::line);
    g.fillRect(ui::headerWidth - 1, ui::toolbarHeight, 1, height - ui::toolbarHeight);

    // Footer.
    if (height > footerSpace + tracksTop)
    {
        const int footerY = height - footerSpace;
        g.setColour(juce::Colour(0xff0b0e12));
        g.fillRect(0, footerY, width, footerSpace);
        g.setColour(juce::Colour(0xff1b2129));
        g.fillRect(0, footerY, width, 1);
        g.setColour(juce::Colour(0xff3f4955));
        g.setFont(ui::mono(6.0f));
        g.drawText("END", width - 54, footerY, 40, footerSpace, juce::Justification::centredRight,
                   false);
    }

    // Horizontal scrollbar.
    if (maxScroll > 0.0)
    {
        const auto barY = static_cast<float>(height - 8);
        g.setColour(juce::Colour(0xff0a0d10));
        g.fillRect(static_cast<float>(ui::headerWidth), barY,
                   static_cast<float>(width - ui::headerWidth), 8.0f);
        const auto thumbWidth = juce::jmax(40.0f, static_cast<float>(laneWidth)
                                                     * static_cast<float>(laneWidth / contentWidth));
        const auto thumbX = static_cast<float>(ui::headerWidth)
                            + static_cast<float>((laneWidth - thumbWidth) * (scrollX / maxScroll));
        g.setColour(juce::Colour(0xff313945));
        g.fillRoundedRectangle(thumbX, barY + 1.0f, thumbWidth, 6.0f, 3.0f);
    }
}

void ArrangementView::mouseDown(const juce::MouseEvent& event)
{
    if (event.y < ui::toolbarHeight)
    {
        const int hit = toolbarHit(event.x, event.y);

        if (hit == 8)
        {
            auto& snap = project.snap;
            const auto value = snap.load();
            snap.store(value <= 0.0 ? 0.25 : value == 0.25 ? 0.5 : value == 0.5 ? 1.0 : 0.0);
            repaint();
            return;
        }

        switch (hit)
        {
            case 0: if (canUndo && onUndo) onUndo(); break;
            case 1: if (canRedo && onRedo) onRedo(); break;
            case 2: if (onAddMarker) onAddMarker(); break;
            case 3: if (selectedClip >= 0 && onSplitClip) onSplitClip(); break;
            case 4: if (selectedClip >= 0 && onDuplicateClip) onDuplicateClip(); break;
            case 5: if (selectedClip >= 0 && onDeleteSelectedClip) onDeleteSelectedClip(); break;
            case 6: if (onAddClip) onAddClip(); break;
            case 7: if (onAddTrack) onAddTrack(); break;
            case 9: setPxPerBeat(pxPerBeat - 8.0); break;
            case 10: setPxPerBeat(pxPerBeat + 8.0); break;
            default: break;
        }

        return;
    }

    const int rulerY = ui::toolbarHeight;

    if (event.y < rulerY + ui::rulerHeight)
    {
        if (event.y < rulerY + ui::loopStripHeight)
        {
            dragMode = DragMode::loop;
            loopAnchor = snapValue(beatAtX(event.x));
            project.loopStart.store(loopAnchor);
            project.loopEnd.store(juce::jmin(project.lengthBeats(), loopAnchor + 1.0));
            repaint();
            return;
        }

        const int marker = markerAt(event.x);

        if (marker >= 0 && event.mods.isPopupMenu())
        {
            if (onDeleteMarker)
                onDeleteMarker(marker);

            return;
        }

        if (marker >= 0)
        {
            engine.seek(project.markers[static_cast<size_t>(marker)].beat);
            return;
        }

        dragMode = DragMode::seek;
        engine.seek(beatAtX(event.x));
        return;
    }

    if (event.x < ui::headerWidth)
    {
        const int trackIndex = trackAt(event.y);

        if (trackIndex < 0)
            return;

        const int button = headerButtonAt(trackIndex, event.x, event.y);

        if (button >= 0)
        {
            auto& track = *project.tracks[static_cast<size_t>(trackIndex)];

            if (button == 2 && !track.instrument.equalsIgnoreCase("Audio"))
                return;

            if (onBeforeEdit)
                onBeforeEdit();

            if (button == 0)
                track.mute.store(!track.mute.load());
            else if (button == 1)
                track.solo.store(!track.solo.load());
            else
                track.armed.store(!track.armed.load());

            if (onChanged)
                onChanged();

            repaint();
            return;
        }

        if (onSelectTrack)
            onSelectTrack(trackIndex);

        return;
    }

    const int trackIndex = trackAt(event.y);

    if (trackIndex < 0)
        return;

    const int clipIndex = clipAt(trackIndex, event.x);
    auto& track = *project.tracks[static_cast<size_t>(trackIndex)];

    if (clipIndex >= 0)
    {
        auto& clip = track.clips[static_cast<size_t>(clipIndex)];

        if (onSelectClip)
            onSelectClip(trackIndex, clipIndex);

        if (event.getNumberOfClicks() > 1)
        {
            if (onOpenClip)
                onOpenClip(trackIndex, clipIndex);

            return;
        }

        if (event.mods.isPopupMenu())
        {
            juce::PopupMenu menu;
            menu.addItem(1, "Delete clip \"" + clip.name + "\"");

            juce::Component::SafePointer<ArrangementView> safe(this);
            menu.showMenuAsync(juce::PopupMenu::Options(), [safe, trackIndex, clipIndex](int result)
            {
                if (safe != nullptr && result == 1 && safe->onDeleteClip)
                    safe->onDeleteClip(trackIndex, clipIndex);
            });
            return;
        }

        if (onBeforeEdit)
            onBeforeEdit();

        const auto area = clipBounds(trackIndex, clipIndex);
        const bool nearRight = event.x > area.getRight() - 8.0f;

        dragMode = nearRight ? DragMode::clipResize : DragMode::clipMove;
        dragTrack = trackIndex;
        dragClip = clipIndex;
        dragClipStart = clip.start;
        dragClipLength = clip.length;
        dragStartX = static_cast<double>(event.x);
        return;
    }

    if (onSelectTrack)
        onSelectTrack(trackIndex);

    dragMode = DragMode::seek;
    engine.seek(beatAtX(event.x));
}

void ArrangementView::mouseDrag(const juce::MouseEvent& event)
{
    switch (dragMode)
    {
        case DragMode::seek:
            engine.seek(beatAtX(event.x));
            break;

        case DragMode::loop:
        {
            const auto current = snapValue(beatAtX(event.x));
            project.loopStart.store(juce::jlimit(0.0, project.lengthBeats(), juce::jmin(loopAnchor, current)));
            project.loopEnd.store(juce::jlimit(0.0, project.lengthBeats(),
                                               juce::jmax(loopAnchor, current)));
            project.loopEnabled.store(project.loopEnd.load() - project.loopStart.load() > 0.1);
            repaint();
            break;
        }

        case DragMode::clipMove:
        case DragMode::clipResize:
        {
            if (dragTrack < 0 || dragTrack >= static_cast<int>(project.tracks.size()))
                return;

            auto& track = *project.tracks[static_cast<size_t>(dragTrack)];

            if (dragClip < 0 || dragClip >= static_cast<int>(track.clips.size()))
                return;

            auto& clip = track.clips[static_cast<size_t>(dragClip)];
            const double deltaBeats = (event.x - dragStartX) / juce::jmax(1.0, pxPerBeat);

            if (dragMode == DragMode::clipMove)
                clip.start = juce::jlimit(0.0, project.lengthBeats() - 0.25,
                                          snapValue(dragClipStart + deltaBeats));
            else
                clip.length = juce::jlimit(0.25, project.lengthBeats() - clip.start,
                                           snapValue(dragClipLength + deltaBeats));

            if (onChanged)
                onChanged();

            repaint();
            break;
        }

        case DragMode::none:
            break;
    }
}

void ArrangementView::mouseUp(const juce::MouseEvent&)
{
    dragMode = DragMode::none;
}

void ArrangementView::mouseMove(const juce::MouseEvent& event)
{
    hoverX = static_cast<double>(event.x);

    if (event.y < ui::toolbarHeight)
    {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        return;
    }

    const int trackIndex = trackAt(event.y);

    if (trackIndex >= 0)
    {
        const int clipIndex = clipAt(trackIndex, event.x);

        if (clipIndex >= 0)
        {
            const auto area = clipBounds(trackIndex, clipIndex);
            setMouseCursor(event.x > area.getRight() - 8.0f ? juce::MouseCursor::LeftRightResizeCursor
                                                            : juce::MouseCursor::DraggingHandCursor);
            return;
        }
    }

    setMouseCursor(juce::MouseCursor::NormalCursor);
}

void ArrangementView::mouseExit(const juce::MouseEvent&)
{
    setMouseCursor(juce::MouseCursor::NormalCursor);
}

void ArrangementView::mouseWheelMove(const juce::MouseEvent& event,
                                     const juce::MouseWheelDetails& wheel)
{
    const bool zoom = event.mods.isCommandDown() || event.mods.isCtrlDown();

    if (zoom)
    {
        setPxPerBeat(pxPerBeat + (wheel.deltaY > 0 ? 8.0 : -8.0));
        return;
    }

    scrollX = juce::jmax(0.0, scrollX - wheel.deltaY * 220.0);
    repaint();
}
} // namespace tandem
