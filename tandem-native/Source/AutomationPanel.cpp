#include "MainComponent.h"
#include "UiKit.h"

namespace tandem
{
namespace
{
constexpr int toolbarHeight = 40;
constexpr int laneRulerHeight = 24;
constexpr int metaWidth = 160;
constexpr int graphRightPadding = 10;
}

AutomationPanel::AutomationPanel(Project& projectToUse) : project(projectToUse)
{
}

Track* AutomationPanel::getTrack() const
{
    if (trackIndex < 0 || trackIndex >= static_cast<int>(project.tracks.size()))
        return nullptr;

    return project.tracks[static_cast<size_t>(trackIndex)].get();
}

std::vector<AutomationPoint>& AutomationPanel::pointsFor(int lane) const
{
    auto* track = getTrack();

    if (lane == 1)
        return track->panAutomation;

    return track->volumeAutomation;
}

void AutomationPanel::setTrack(int index)
{
    trackIndex = juce::jlimit(0, juce::jmax(0, static_cast<int>(project.tracks.size()) - 1), index);
    selectedLane = -1;
    selectedPoint = -1;
    repaint();
}

void AutomationPanel::refreshTracks()
{
    setTrack(trackIndex);
}

void AutomationPanel::refresh()
{
    repaint();
}

juce::Rectangle<int> AutomationPanel::rulerArea() const
{
    return { metaWidth, toolbarHeight, getWidth() - metaWidth - graphRightPadding,
             laneRulerHeight };
}

juce::Rectangle<int> AutomationPanel::metaArea(int lane) const
{
    const int start = toolbarHeight + laneRulerHeight;
    const int height = juce::jmax(60, (getHeight() - start) / 2);
    return { 0, start + lane * height, metaWidth, height };
}

juce::Rectangle<int> AutomationPanel::graphArea(int lane) const
{
    const auto meta = metaArea(lane);
    return { metaWidth, meta.getY() + 7, getWidth() - metaWidth - graphRightPadding,
             meta.getHeight() - 14 };
}

double AutomationPanel::beatForX(int lane, double x) const
{
    auto area = graphArea(lane);
    return juce::jlimit(0.0, project.lengthBeats(),
                        (x - area.getX()) / juce::jmax(1.0, static_cast<double>(area.getWidth()))
                            * project.lengthBeats());
}

double AutomationPanel::xForBeat(int lane, double beat) const
{
    auto area = graphArea(lane);
    return area.getX()
           + beat / juce::jmax(0.001, project.lengthBeats()) * static_cast<double>(area.getWidth());
}

float AutomationPanel::valueForY(int lane, double y) const
{
    auto area = graphArea(lane);
    const double normalized = 1.0 - juce::jlimit(0.0, 1.0,
                                                 (y - area.getY())
                                                     / juce::jmax(1.0, static_cast<double>(area.getHeight())));

    if (lane == 1)
        return static_cast<float>(normalized * 2.0 - 1.0);

    return static_cast<float>(normalized * 1.2);
}

float AutomationPanel::yForValue(int lane, float value) const
{
    auto area = graphArea(lane);
    const double normalized = lane == 1 ? (value + 1.0) * 0.5 : value / 1.2;
    return static_cast<float>(area.getBottom()
                              - juce::jlimit(0.0, 1.0, normalized) * area.getHeight());
}

int AutomationPanel::pointAt(int lane, int x, int y) const
{
    const auto& list = pointsFor(lane);

    for (int index = 0; index < static_cast<int>(list.size()); ++index)
    {
        const auto px = xForBeat(lane, list[static_cast<size_t>(index)].beat);
        const auto py = yForValue(lane, list[static_cast<size_t>(index)].value);

        if (juce::Point<float>(static_cast<float>(x), static_cast<float>(y)).getDistanceFrom(
                juce::Point<float>(static_cast<float>(px), static_cast<float>(py))) < 9.0f)
            return index;
    }

    return -1;
}

void AutomationPanel::notifyChange()
{
    if (onChanged)
        onChanged();

    repaint();
}

void AutomationPanel::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff0c0f13));

    g.setColour(juce::Colour(0xff101419));
    g.fillRect(0, 0, getWidth(), toolbarHeight);
    g.setColour(juce::Colour(0xff20262e));
    g.fillRect(0, toolbarHeight - 1, getWidth(), 1);

    auto* track = getTrack();

    ui::drawIcon(g, ui::Icon::automation, juce::Rectangle<float>(12.0f, 13.0f, 14.0f, 14.0f),
                 Colour::accent.withAlpha(0.8f), 1.2f);
    g.setColour(juce::Colour(0xff929da8));
    g.setFont(ui::mono(7.0f));
    g.drawText("AUTOMATION", 32, 11, 90, 18, juce::Justification::centredLeft, false);

    if (track != nullptr)
    {
        g.setColour(juce::Colour(0xff505c68));
        g.setFont(ui::mono(5.5f));
        g.drawText(track->name.toUpperCase() + " \xc2\xb7 " + juce::String(project.bars.load())
                       + " BARS",
                   96, 11, 150, 18, juce::Justification::centredLeft, true);
    }

    g.setColour(juce::Colour(0xff4d5965));
    g.setFont(ui::sans(8.5f));
    g.drawText("Click a lane to add points. Drag points to shape the curve. Right-click a point to remove it.",
               250, 11, juce::jmax(0, getWidth() - 560), 18, juce::Justification::centredLeft, true);

    // Snap and mixer buttons on the right.
    const bool snapOn = project.snap.load() > 0.0;
    juce::Rectangle<int> snapArea(getWidth() - 196, 10, 74, 21);
    juce::Rectangle<int> mixerArea(getWidth() - 112, 10, 98, 21);

    g.setColour(juce::Colour(0xff12161b));
    g.fillRoundedRectangle(snapArea.toFloat(), 3.0f);
    g.setColour(snapOn ? Colour::accent.withAlpha(0.28f) : juce::Colour(0xff29323b));
    g.drawRoundedRectangle(snapArea.toFloat(), 3.0f, 1.0f);
    ui::drawIcon(g, ui::Icon::magnet,
                 juce::Rectangle<float>(static_cast<float>(snapArea.getX() + 7),
                                        static_cast<float>(snapArea.getY() + 5), 11.0f, 11.0f),
                 snapOn ? Colour::accent : juce::Colour(0xff6f7a86), 1.0f);
    g.setColour(snapOn ? Colour::accent : juce::Colour(0xff6f7a86));
    g.setFont(ui::mono(5.5f));
    g.drawText(snapOn ? "SNAP ON" : "SNAP OFF", snapArea.getX() + 22, snapArea.getY(),
               snapArea.getWidth() - 24, snapArea.getHeight(), juce::Justification::centredLeft,
               false);

    g.setColour(juce::Colour(0xff12161b));
    g.fillRoundedRectangle(mixerArea.toFloat(), 3.0f);
    g.setColour(juce::Colour(0xff29323b));
    g.drawRoundedRectangle(mixerArea.toFloat(), 3.0f, 1.0f);
    ui::drawIcon(g, ui::Icon::mixer,
                 juce::Rectangle<float>(static_cast<float>(mixerArea.getX() + 8),
                                        static_cast<float>(mixerArea.getY() + 5), 11.0f, 11.0f),
                 juce::Colour(0xff6f7a86), 1.0f);
    g.setColour(juce::Colour(0xff6f7a86));
    g.setFont(ui::mono(5.5f));
    g.drawText("MIXER", mixerArea.getX() + 23, mixerArea.getY(), 40, mixerArea.getHeight(),
               juce::Justification::centredLeft, false);

    // Ruler row.
    g.setColour(juce::Colour(0xff0d1115));
    g.fillRect(0, toolbarHeight, getWidth(), laneRulerHeight);
    g.setColour(juce::Colour(0xff1c222a));
    g.fillRect(0, toolbarHeight + laneRulerHeight - 1, getWidth(), 1);
    g.fillRect(metaWidth - 1, toolbarHeight, 1, laneRulerHeight);
    g.setColour(juce::Colour(0xff4e5965));
    g.setFont(ui::mono(5.3f));
    g.drawText("TRACK / PARAMETER", 12, toolbarHeight + 7, 140, 12,
               juce::Justification::centredLeft, false);

    const auto ruler = rulerArea();
    const int bars = project.bars.load();

    for (int bar = 0; bar < bars; ++bar)
    {
        const auto x = static_cast<float>(ruler.getX()
                                          + bar / static_cast<double>(bars) * ruler.getWidth());
        g.setColour(juce::Colours::white.withAlpha(0.1f));
        g.fillRect(x, static_cast<float>(toolbarHeight + 6), 1.0f, static_cast<float>(laneRulerHeight - 12));
        g.setColour(juce::Colour(0xff52606c));
        g.setFont(ui::mono(5.5f));
        g.drawText(juce::String(bar + 1), static_cast<int>(x) + 4, toolbarHeight + 7, 20, 10,
                   juce::Justification::centredLeft, false);
    }

    if (track == nullptr)
        return;

    const char* laneNames[2] = { "VOLUME", "PAN" };
    const char* laneCodes[2] = { "VOL", "PAN" };

    for (int lane = 0; lane < 2; ++lane)
    {
        const auto meta = metaArea(lane);
        const auto graph = graphArea(lane);
        const auto& list = pointsFor(lane);
        const bool pan = lane == 1;

        g.setColour(juce::Colour(0xff0f1318));
        g.fillRect(meta);
        g.setColour(juce::Colour(0xff20262e));
        g.fillRect(meta.getRight() - 1, meta.getY(), 1, meta.getHeight());
        g.setColour(juce::Colour(0xff1c222a));
        g.fillRect(0, meta.getBottom() - 1, getWidth(), 1);

        auto bar = juce::Rectangle<float>(static_cast<float>(meta.getX() + 10),
                                          static_cast<float>(meta.getY() + 16), 3.0f, 21.0f);
        g.setColour(pan ? ui::accentBlue : Colour::accent);
        g.fillRoundedRectangle(bar, 1.5f);

        g.setColour(juce::Colour(0xffaab5c0));
        g.setFont(ui::mono(6.5f));
        g.drawText(laneNames[lane], meta.getX() + 20, meta.getY() + 14, 90, 12,
                   juce::Justification::centredLeft, false);
        g.setColour(list.empty() ? juce::Colour(0xff4b5763) : juce::Colour(0xff6f9c92));
        g.setFont(ui::mono(4.8f));
        g.drawText((list.empty() ? juce::String("NO POINTS \xc2\xb7 CLICK TO ADD")
                                 : juce::String(list.size()) + " POINTS"),
                   meta.getX() + 20, meta.getY() + 27, 130, 10,
                   juce::Justification::centredLeft, false);

        const auto current = list.empty() ? (pan ? track->pan.load() : track->gain.load())
                                          : list.back().value;
        g.setColour(juce::Colour(0xff4e5a66));
        g.setFont(ui::mono(4.8f));
        g.drawText("CURRENT", meta.getX() + 20, meta.getY() + 51, 60, 10,
                   juce::Justification::centredLeft, false);
        g.setColour(juce::Colour(0xff9eabb6));
        g.setFont(ui::mono(6.5f));
        g.drawText(pan ? ui::panLabel(current)
                       : juce::String(juce::roundToInt(current * 100.0f)) + "%",
                   meta.getX() + 70, meta.getY() + 49, 80, 12,
                   juce::Justification::centredRight, false);

        g.setColour(list.empty() ? juce::Colour(0xff3a444f) : juce::Colour(0xff586470));
        g.setFont(ui::mono(4.8f));
        g.drawText("CLEAR", meta.getX() + 20, meta.getBottom() - 22, 50, 12,
                   juce::Justification::centredLeft, false);

        g.setColour(juce::Colour(0xff11161c));
        g.fillRoundedRectangle(graph.toFloat(), 4.0f);
        g.setColour(juce::Colour(0xff29323c));
        g.drawRoundedRectangle(graph.toFloat(), 4.0f, 1.0f);

        for (int step = 1; step < 8; ++step)
        {
            const auto x = static_cast<float>(graph.getX())
                           + graph.getWidth() * step / 8.0f;
            g.setColour(juce::Colours::white.withAlpha(step % 4 == 0 ? 0.065f : 0.025f));
            g.fillRect(x, static_cast<float>(graph.getY()), 1.0f, static_cast<float>(graph.getHeight()));
        }

        for (int step = 1; step < 4; ++step)
        {
            const auto y = static_cast<float>(graph.getY()) + graph.getHeight() * step / 4.0f;
            g.setColour(juce::Colours::white.withAlpha(0.026f));
            g.fillRect(static_cast<float>(graph.getX()), y, static_cast<float>(graph.getWidth()), 1.0f);
        }

        if (pan)
        {
            g.setColour(ui::accentBlue.withAlpha(0.13f));
            g.fillRect(static_cast<float>(graph.getX()),
                       static_cast<float>(graph.getCentreY()), static_cast<float>(graph.getWidth()),
                       1.0f);
        }

        juce::Path path;
        bool started = false;

        for (const auto& point : list)
        {
            const juce::Point<float> position(static_cast<float>(xForBeat(lane, point.beat)),
                                              yForValue(lane, point.value));

            if (!started)
            {
                path.startNewSubPath(position);
                started = true;
            }
            else
            {
                path.lineTo(position);
            }
        }

        if (started)
        {
            g.setColour(pan ? ui::accentBlue : Colour::accent);
            g.strokePath(path, juce::PathStrokeType(1.5f));
        }

        for (int index = 0; index < static_cast<int>(list.size()); ++index)
        {
            const auto& point = list[static_cast<size_t>(index)];
            juce::Rectangle<float> dot(13.0f, 13.0f);
            dot.setCentre({ static_cast<float>(xForBeat(lane, point.beat)),
                            yForValue(lane, point.value) });
            const bool selected = lane == selectedLane && index == selectedPoint;
            g.setColour(juce::Colour(0xff1c2a2a));
            g.fillEllipse(dot);
            g.setColour(selected ? juce::Colours::white : juce::Colour(0xffd6e5e1));
            g.drawEllipse(dot, selected ? 1.6f : 1.0f);
            g.setColour(pan ? ui::accentBlue : Colour::accent);
            g.fillEllipse(dot.reduced(4.0f));
        }

        const auto playheadX = static_cast<float>(xForBeat(lane, 0.0));
        juce::ignoreUnused(playheadX);

        g.setColour(Colour::playhead.withAlpha(0.7f));
        g.fillRect(static_cast<float>(graph.getX()), static_cast<float>(graph.getY()), 0.0f,
                   static_cast<float>(graph.getHeight()));
    }
}

void AutomationPanel::mouseDown(const juce::MouseEvent& event)
{
    if (event.y < toolbarHeight)
    {
        juce::Rectangle<int> snapArea(getWidth() - 196, 10, 74, 21);
        juce::Rectangle<int> mixerArea(getWidth() - 112, 10, 98, 21);

        if (snapArea.contains(event.getPosition()))
        {
            project.snap.store(project.snap.load() > 0.0 ? 0.0 : 0.25);
            repaint();
            return;
        }

        if (mixerArea.contains(event.getPosition()) && onOpenMixer)
            onOpenMixer();

        return;
    }

    auto* track = getTrack();

    if (track == nullptr)
        return;

    for (int lane = 0; lane < 2; ++lane)
    {
        if (metaArea(lane).contains(event.getPosition()))
        {
            const auto meta = metaArea(lane);
            juce::Rectangle<int> clearArea(meta.getX() + 20, meta.getBottom() - 24, 60, 18);

            if (clearArea.contains(event.getPosition()) && !pointsFor(lane).empty())
            {
                if (onBeforeEdit)
                    onBeforeEdit();

                {
                    const juce::SpinLock::ScopedLockType lock(project.structureLock);
                    pointsFor(lane).clear();
                }

                selectedLane = -1;
                selectedPoint = -1;
                notifyChange();
            }

            return;
        }

        if (!graphArea(lane).contains(event.getPosition()))
            continue;

        const int hit = pointAt(lane, event.x, event.y);

        if (event.mods.isPopupMenu())
        {
            if (hit >= 0)
            {
                if (onBeforeEdit)
                    onBeforeEdit();

                {
                    const juce::SpinLock::ScopedLockType lock(project.structureLock);
                    auto& list = pointsFor(lane);
                    list.erase(list.begin() + hit);
                }

                selectedLane = -1;
                selectedPoint = -1;
                notifyChange();
            }

            return;
        }

        if (hit >= 0)
        {
            selectedLane = lane;
            selectedPoint = hit;
            dragLane = lane;

            if (onBeforeEdit)
                onBeforeEdit();

            repaint();
            return;
        }

        if (onBeforeEdit)
            onBeforeEdit();

        const double beat = std::round(beatForX(lane, event.x) * 4.0) / 4.0;
        const float value = valueForY(lane, event.y);

        {
            const juce::SpinLock::ScopedLockType lock(project.structureLock);
            auto& list = pointsFor(lane);
            list.push_back({ beat, value });
            std::sort(list.begin(), list.end(),
                      [](const AutomationPoint& a, const AutomationPoint& b)
                      { return a.beat < b.beat; });

            selectedLane = lane;
            selectedPoint = -1;
            dragLane = lane;

            for (int index = 0; index < static_cast<int>(list.size()); ++index)
                if (std::abs(list[static_cast<size_t>(index)].beat - beat) < 0.0001)
                    selectedPoint = index;
        }

        notifyChange();
        return;
    }
}

void AutomationPanel::mouseDrag(const juce::MouseEvent& event)
{
    auto* track = getTrack();

    if (track == nullptr || dragLane < 0 || selectedPoint < 0)
        return;

    const double beat = juce::jlimit(0.0, project.lengthBeats(), beatForX(dragLane, event.x));
    const float value = valueForY(dragLane, event.y);

    {
        const juce::SpinLock::ScopedLockType lock(project.structureLock);
        auto& list = pointsFor(dragLane);

        if (selectedPoint >= static_cast<int>(list.size()))
            return;

        list[static_cast<size_t>(selectedPoint)].beat = beat;
        list[static_cast<size_t>(selectedPoint)].value = value;
    }

    notifyChange();
}

void AutomationPanel::mouseUp(const juce::MouseEvent&)
{
    if (dragLane < 0 || selectedPoint < 0)
    {
        dragLane = -1;
        return;
    }

    {
        const juce::SpinLock::ScopedLockType lock(project.structureLock);
        auto& list = pointsFor(dragLane);
        const auto savedBeat = list[static_cast<size_t>(selectedPoint)].beat;
        std::sort(list.begin(), list.end(),
                  [](const AutomationPoint& a, const AutomationPoint& b)
                  { return a.beat < b.beat; });

        for (int index = 0; index < static_cast<int>(list.size()); ++index)
            if (std::abs(list[static_cast<size_t>(index)].beat - savedBeat) < 0.0001)
                selectedPoint = index;
    }

    dragLane = -1;
    repaint();
}
} // namespace tandem
