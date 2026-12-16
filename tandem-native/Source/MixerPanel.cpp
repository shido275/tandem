#include "MainComponent.h"
#include "UiKit.h"

namespace tandem
{
using ui::Icon;

namespace
{
constexpr int topLineHeight = 31;
constexpr int masterWidth = 105;
constexpr int addWidth = 82;
}

MixerPanel::MixerPanel(Project& projectToUse) : project(projectToUse)
{
}

void MixerPanel::rebuild()
{
    repaint();
}

void MixerPanel::setSelectedTrack(int index)
{
    selectedTrack = index;
    repaint();
}

juce::Rectangle<int> MixerPanel::stripBounds(int index) const
{
    return { index * stripWidth, topLineHeight, stripWidth, getHeight() - topLineHeight };
}

juce::Rectangle<int> MixerPanel::panBounds(int index) const
{
    auto strip = stripBounds(index);
    return { strip.getX() + 8, strip.getY() + 52, strip.getWidth() - 16, 10 };
}

juce::Rectangle<int> MixerPanel::faderBounds(int index) const
{
    auto strip = stripBounds(index);
    return { strip.getX() + 8, strip.getY() + 76, strip.getWidth() - 16,
             juce::jmax(54, strip.getHeight() - 76 - 52) };
}

juce::Rectangle<int> MixerPanel::masterFaderBounds() const
{
    return { getWidth() - masterWidth + 26, topLineHeight + 34, 26,
             juce::jmax(54, getHeight() - topLineHeight - 34 - 62) };
}

juce::Rectangle<int> MixerPanel::addTrackBounds() const
{
    const int count = static_cast<int>(project.tracks.size());
    const int x = count * stripWidth + 7;
    const int right = getWidth() - masterWidth - 7;

    if (right - x < addWidth)
        return {};

    return { x, topLineHeight + 7, addWidth, getHeight() - topLineHeight - 14 };
}

int MixerPanel::trackAtPoint(int x, int y) const
{
    if (y < topLineHeight)
        return -1;

    if (x >= getWidth() - masterWidth)
        return -1;

    const int index = x / stripWidth;
    return index < static_cast<int>(project.tracks.size()) ? index : -1;
}

juce::Rectangle<int> MixerPanel::insertTagBounds(int trackIndex, int tagIndex) const
{
    const auto strip = stripBounds(trackIndex);
    const int tagStart = strip.getCentreX() - 36;
    return { tagStart + tagIndex * 25, strip.getBottom() - 44, 22, 12 };
}

int MixerPanel::buttonAtPoint(int trackIndex, int x, int y) const
{
    if (trackIndex < 0 || trackIndex >= static_cast<int>(project.tracks.size()))
        return -1;

    const auto strip = stripBounds(trackIndex);
    const bool isAudio = project.tracks[static_cast<size_t>(trackIndex)]->instrument.equalsIgnoreCase("Audio");
    const int count = isAudio ? 3 : 2;
    const int buttonY = strip.getBottom() - 31;
    const int startX = strip.getCentreX() - (count * 22 + (count - 1) * 3) / 2;

    if (y < buttonY || y > buttonY + 18)
        return -1;

    for (int index = 0; index < count; ++index)
        if (x >= startX + index * 25 && x < startX + index * 25 + 22)
            return index;

    return -1;
}

void MixerPanel::paint(juce::Graphics& g)
{
    const int width = getWidth();
    const int height = getHeight();
    const int count = static_cast<int>(project.tracks.size());

    g.fillAll(juce::Colour(0xff0b0e12));

    // Top line.
    g.setColour(juce::Colour(0xff0e1216));
    g.fillRect(0, 0, width, topLineHeight);
    g.setColour(juce::Colour(0xff1b2129));
    g.fillRect(0, topLineHeight - 1, width, 1);

    ui::drawIcon(g, Icon::mixer, juce::Rectangle<float>(13.0f, 9.0f, 15.0f, 15.0f),
                 Colour::accent.withAlpha(0.8f), 1.2f);
    g.setColour(juce::Colour(0xff9ca7b2));
    g.setFont(ui::mono(7.0f));
    g.drawText("CONSOLE", 35, 6, 70, 20, juce::Justification::centredLeft, false);
    g.setColour(juce::Colour(0xff4f5b67));
    g.setFont(ui::mono(6.0f));
    g.drawText(juce::String(count) + " CHANNELS \xc2\xb7 MASTER BUS", 92, 6, 220, 20,
               juce::Justification::centredLeft, false);

    g.setColour(juce::Colour(0xff4c5763));
    g.setFont(ui::mono(5.5f));
    g.drawText("POST-FADER METERS", width - 236, 6, 120, 20, juce::Justification::centredRight,
               false);
    g.setColour(Colour::accent);
    g.fillEllipse(static_cast<float>(width - 112), 14.0f, 3.0f, 3.0f);
    g.setColour(juce::Colour(0xff4c5763));
    g.drawText("LIMITER ON", width - 104, 6, 76, 20, juce::Justification::centredLeft, false);

    // Channel strips.
    for (int index = 0; index < count; ++index)
    {
        auto& track = *project.tracks[static_cast<size_t>(index)];
        auto strip = stripBounds(index);

        if (strip.getX() > width - masterWidth)
            break;

        const bool selected = index == selectedTrack;
        g.setColour(selected ? juce::Colour(0xff161b22) : juce::Colour(0xff101419));
        g.fillRect(strip);
        g.setColour(juce::Colour(0xff1b2129));
        g.fillRect(strip.getRight() - 1, strip.getY(), 1, strip.getHeight());

        g.setColour(track.colour.withAlpha(selected ? 1.0f : 0.72f));
        g.fillRect(strip.getX(), strip.getY(), strip.getWidth(), 2);

        // Heading.
        const auto heading = strip.withHeight(22).withTrimmedTop(6);
        g.setColour(juce::Colour(0xff45515e));
        g.setFont(ui::mono(5.5f));
        g.drawText(juce::String(index + 1).paddedLeft('0', 2), strip.getX() + 8,
                   heading.getY(), 18, 18, juce::Justification::centredLeft, false);
        g.setColour(juce::Colour(0xffb9c3cd));
        g.setFont(ui::sans(8.5f, true));
        g.drawText(track.name, strip.getX() + 26, heading.getY(), strip.getWidth() - 54, 18,
                   juce::Justification::centredLeft, true);
        g.setColour(juce::Colour(0xff4c5865));
        g.setFont(ui::mono(4.7f));
        g.drawText(track.instrument.equalsIgnoreCase("Audio") ? "AUD"
                                                              : track.instrument.toUpperCase(),
                   strip.getRight() - 30, heading.getY() + 2, 24, 14,
                   juce::Justification::centredRight, true);

        // Pan.
        const auto pan = panBounds(index);
        g.setColour(juce::Colour(0xff576370));
        g.setFont(ui::mono(4.8f));
        g.drawText("PAN", strip.getX() + 8, pan.getY() - 12, 40, 10,
                   juce::Justification::centredLeft, false);
        g.setColour(juce::Colour(0xff687481));
        g.drawText(ui::panLabel(track.pan.load()), strip.getX() + 8, pan.getY() - 12,
                   strip.getWidth() - 16, 10, juce::Justification::centredRight, false);

        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff28313b), 0.0f,
                                               static_cast<float>(pan.getCentreY()),
                                               juce::Colour(0xff4b5763),
                                               static_cast<float>(pan.getCentreX()),
                                               static_cast<float>(pan.getCentreY()), false));
        g.fillRoundedRectangle(static_cast<float>(pan.getX()),
                               static_cast<float>(pan.getCentreY()) - 1.0f,
                               static_cast<float>(pan.getWidth()), 2.0f, 1.0f);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff4b5763), 0.0f,
                                               static_cast<float>(pan.getCentreY()),
                                               juce::Colour(0xff28313b),
                                               static_cast<float>(pan.getRight()),
                                               static_cast<float>(pan.getCentreY()), false));
        g.fillRect(juce::Rectangle<float>(static_cast<float>(pan.getCentreX()),
                                          static_cast<float>(pan.getCentreY()) - 1.0f,
                                          static_cast<float>(pan.getWidth()) * 0.5f, 2.0f));

        const float panX = static_cast<float>(pan.getX())
                           + static_cast<float>(pan.getWidth()) * (track.pan.load() + 1.0f) * 0.5f;
        g.setColour(juce::Colour(0xffc4cdd5));
        g.fillRoundedRectangle(panX - 3.5f, static_cast<float>(pan.getCentreY()) - 4.5f, 7.0f, 9.0f,
                               2.0f);
        g.setColour(juce::Colour(0xff67727e));
        g.drawRoundedRectangle(panX - 3.5f, static_cast<float>(pan.getCentreY()) - 4.5f, 7.0f, 9.0f,
                               2.0f, 1.0f);

        // Fader, scale and meter.
        const auto fader = faderBounds(index);
        const float trackX = static_cast<float>(fader.getX() + 28);
        const float trackTop = static_cast<float>(fader.getY() + 4);
        const float trackBottom = static_cast<float>(fader.getBottom() - 4);

        g.setColour(juce::Colour(0xff3f4a56));
        g.setFont(ui::mono(4.4f));
        const char* scaleLabels[5] = { "+6", "0", "-12", "-24", "-48" };

        for (int label = 0; label < 5; ++label)
            g.drawText(scaleLabels[label], fader.getX(), fader.getY() + label * 24, 24, 10,
                       juce::Justification::centredRight, false);

        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff46525e), trackX, trackTop,
                                               juce::Colour(0xff27313a), trackX, trackBottom, false));
        g.fillRoundedRectangle(trackX - 1.5f, trackTop, 3.0f, trackBottom - trackTop, 1.5f);

        const float gain = juce::jlimit(0.0f, 1.0f, track.gain.load());
        const float thumbY = trackBottom - (trackBottom - trackTop) * gain;
        juce::Rectangle<float> thumb(trackX - 9.0f, thumbY - 5.0f, 18.0f, 10.0f);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xffe0e6eb), thumb.getX(), thumb.getY(),
                                               juce::Colour(0xffa9b3bd), thumb.getX(),
                                               thumb.getBottom(), false));
        g.fillRoundedRectangle(thumb, 2.0f);
        g.setColour(juce::Colour(0xff697581));
        g.drawRoundedRectangle(thumb, 2.0f, 1.0f);
        g.setColour(juce::Colours::white.withAlpha(0.6f));
        g.fillRect(thumb.getX() + 2.0f, thumb.getY() + 1.0f, thumb.getWidth() - 4.0f, 1.0f);

        juce::Rectangle<float> meter(trackX + 14.0f, trackTop, 7.0f, trackBottom - trackTop);
        g.setColour(juce::Colour(0xff07090b));
        g.fillRoundedRectangle(meter, 2.0f);
        g.setColour(juce::Colour(0xff232b34));
        g.drawRoundedRectangle(meter, 2.0f, 1.0f);

        const float level = juce::jlimit(0.0f, 1.0f, std::sqrt(track.peak.load()));

        if (level > 0.005f)
        {
            auto fill = meter.reduced(1.0f);
            const float fillHeight = fill.getHeight() * level;
            juce::Rectangle<float> fillArea(fill.getX(), fill.getBottom() - fillHeight,
                                            fill.getWidth(), fillHeight);
            g.setGradientFill(juce::ColourGradient(juce::Colour(0xfff08570), 0.0f, fill.getY(),
                                                   juce::Colour(0xff55cfa9), 0.0f, fill.getBottom(),
                                                   false));
            g.fillRect(fillArea);
        }

        g.setColour(juce::Colour(0xff65717e));
        g.setFont(ui::mono(5.2f));
        g.drawText(ui::dbLabel(track.gain.load()), strip.getRight() - 28, fader.getBottom() - 14,
                   22, 12, juce::Justification::centredRight, false);

        // Insert tags.
        const int insertY = strip.getBottom() - 44;
        g.setColour(juce::Colour(0xff1d242c));
        g.fillRect(strip.getX() + 8, insertY - 5, strip.getWidth() - 16, 1);

        const bool hasInstrument = track.instrumentPlugin != nullptr
                                   || track.instrumentPluginPath.isNotEmpty();
        const bool hasFx = track.plugin != nullptr || track.pluginPath.isNotEmpty();
        const bool hasAuto = !track.volumeAutomation.empty() || !track.panAutomation.empty();
        auto paintTag = [&](const juce::Rectangle<int>& bounds, const juce::String& text, bool on,
                            bool autoTag)
        {
            juce::Rectangle<float> area = bounds.toFloat();
            g.setColour(on ? (autoTag ? ui::accentBlue.withAlpha(0.2f)
                                      : Colour::accent.withAlpha(0.2f))
                           : juce::Colour(0xff252d36));
            g.fillRoundedRectangle(area, 2.0f);
            g.setColour(on ? (autoTag ? ui::accentBlue.withAlpha(0.24f)
                                      : Colour::accent.withAlpha(0.24f))
                           : juce::Colour(0xff252d36));
            g.drawRoundedRectangle(area, 2.0f, 1.0f);
            g.setColour(on ? (autoTag ? juce::Colour(0xffa8c8ff) : juce::Colour(0xff8fd0c0))
                           : juce::Colour(0xff8a98a6));
            g.setFont(ui::mono(6.0f));
            g.drawText(text, area, juce::Justification::centred, false);
        };

        paintTag(insertTagBounds(index, 0), "INS", hasInstrument, false);
        paintTag(insertTagBounds(index, 1), "FX", hasFx, false);
        paintTag(insertTagBounds(index, 2), "AUTO", hasAuto, true);

        // Buttons.
        const bool isAudio = track.instrument.equalsIgnoreCase("Audio");
        const int buttonCount = isAudio ? 3 : 2;
        const int buttonY = strip.getBottom() - 31;
        const int buttonStart = strip.getCentreX() - (buttonCount * 22 + (buttonCount - 1) * 3) / 2;

        for (int button = 0; button < buttonCount; ++button)
        {
            const bool active = button == 0 ? track.mute.load()
                                            : button == 1 ? track.solo.load() : track.armed.load();
            juce::Rectangle<float> area(static_cast<float>(buttonStart + button * 25),
                                        static_cast<float>(buttonY), 22.0f, 18.0f);
            g.setColour(active ? (button == 0 ? Colour::amber.withAlpha(0.11f)
                                             : button == 1 ? ui::soloYellow.withAlpha(0.1f)
                                                           : Colour::danger.withAlpha(0.12f))
                               : juce::Colour(0xff11151a));
            g.fillRoundedRectangle(area, 3.0f);
            g.setColour(active ? (button == 0 ? Colour::amber.withAlpha(0.45f)
                                             : button == 1 ? ui::soloYellow.withAlpha(0.48f)
                                                           : Colour::danger.withAlpha(0.48f))
                               : juce::Colour(0xff2a323c));
            g.drawRoundedRectangle(area, 3.0f, 1.0f);
            g.setColour(active ? (button == 0 ? Colour::amber
                                             : button == 1 ? ui::soloYellow
                                                           : juce::Colour(0xffff8b99))
                               : juce::Colour(0xff5f6b77));
            g.setFont(ui::mono(6.5f));
            g.drawText(button == 0 ? "M" : button == 1 ? "S" : "R", area.toNearestInt(),
                       juce::Justification::centred, false);
        }
    }

    // Add channel tile.
    auto addArea = addTrackBounds();

    if (!addArea.isEmpty())
    {
        g.setColour(juce::Colours::white.withAlpha(0.012f));
        g.fillRoundedRectangle(addArea.toFloat(), 5.0f);
        juce::Path dashed;
        dashed.addRoundedRectangle(addArea.toFloat().reduced(0.5f), 5.0f);
        juce::PathStrokeType stroke(1.0f);
        const float dashes[] = { 4.0f, 4.0f };
        juce::Path dashedPath;
        stroke.createDashedStroke(dashedPath, dashed, dashes, 2);
        g.setColour(juce::Colour(0xff2a333d));
        g.fillPath(dashedPath);
        juce::Rectangle<float> circle(static_cast<float>(addArea.getCentreX() - 12),
                                      static_cast<float>(addArea.getCentreY() - 34), 25.0f, 25.0f);
        g.setColour(juce::Colour(0xff2b343e));
        g.drawEllipse(circle, 1.0f);
        ui::drawIcon(g, Icon::plus, circle.reduced(6.0f), juce::Colour(0xff4d5966), 1.2f);
        g.setColour(juce::Colour(0xff4d5966));
        g.setFont(ui::mono(5.5f));
        g.drawText("ADD TRACK", addArea.getX(), addArea.getCentreY() - 2, addArea.getWidth(), 14,
                   juce::Justification::centred, false);
    }

    // Master strip.
    juce::Rectangle<int> master(width - masterWidth, topLineHeight, masterWidth,
                                height - topLineHeight);
    g.setGradientFill(juce::ColourGradient(Colour::accent.withAlpha(0.025f), 0.0f,
                                           static_cast<float>(master.getY()),
                                           juce::Colours::transparentBlack, 0.0f,
                                           static_cast<float>(master.getY() + 100), false));
    g.setColour(juce::Colour(0xff13171d));
    g.fillRect(master);
    g.setGradientFill(juce::ColourGradient(Colour::accent.withAlpha(0.025f), 0.0f,
                                           static_cast<float>(master.getY()),
                                           juce::Colours::transparentBlack, 0.0f,
                                           static_cast<float>(master.getY() + 100), false));
    g.fillRect(master);
    g.setColour(juce::Colour(0xff2a323c));
    g.fillRect(master.getX(), master.getY(), 1, master.getHeight());

    g.setColour(juce::Colour(0xffa9b3be));
    g.setFont(ui::mono(6.5f));
    g.drawText("MASTER", master.getX() + 8, master.getY() + 7, 60, 18,
               juce::Justification::centredLeft, false);
    g.setColour(Colour::accent);
    g.fillEllipse(static_cast<float>(master.getRight() - 16), static_cast<float>(master.getY() + 14),
                  4.0f, 4.0f);

    const auto masterFader = masterFaderBounds();
    const float masterX = static_cast<float>(masterFader.getX() + 10);
    const float masterTop = static_cast<float>(masterFader.getY());
    const float masterBottom = static_cast<float>(masterFader.getBottom());

    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff46525e), masterX, masterTop,
                                           juce::Colour(0xff27313a), masterX, masterBottom, false));
    g.fillRoundedRectangle(masterX - 1.5f, masterTop, 3.0f, masterBottom - masterTop, 1.5f);

    const float masterGain = juce::jlimit(0.0f, 1.0f, project.masterGain.load());
    const float masterThumbY = masterBottom - (masterBottom - masterTop) * masterGain;
    juce::Rectangle<float> masterThumb(masterX - 9.0f, masterThumbY - 5.0f, 18.0f, 10.0f);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xffe0e6eb), masterThumb.getX(),
                                           masterThumb.getY(), juce::Colour(0xffa9b3bd),
                                           masterThumb.getX(), masterThumb.getBottom(), false));
    g.fillRoundedRectangle(masterThumb, 2.0f);
    g.setColour(juce::Colour(0xff697581));
    g.drawRoundedRectangle(masterThumb, 2.0f, 1.0f);

    juce::Rectangle<float> masterMeter(masterX + 14.0f, masterTop, 11.0f,
                                       masterBottom - masterTop);
    g.setColour(juce::Colour(0xff07090b));
    g.fillRoundedRectangle(masterMeter, 2.0f);
    g.setColour(juce::Colour(0xff232b34));
    g.drawRoundedRectangle(masterMeter, 2.0f, 1.0f);
    const float masterLevel = juce::jlimit(0.0f, 1.0f, std::sqrt(project.masterPeak.load()));

    if (masterLevel > 0.005f)
    {
        auto fill = masterMeter.reduced(1.5f);
        const float fillHeight = fill.getHeight() * masterLevel;
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xfff08570), 0.0f, fill.getY(),
                                               juce::Colour(0xff55cfa9), 0.0f, fill.getBottom(),
                                               false));
        g.fillRect(juce::Rectangle<float>(fill.getX(), fill.getBottom() - fillHeight,
                                          fill.getWidth(), fillHeight));
    }

    g.setColour(juce::Colour(0xff7d8995));
    g.setFont(ui::mono(6.0f));
    g.drawText(ui::dbLabel(project.masterGain.load()) + " dB", master.getX(),
               master.getBottom() - 46, master.getWidth(), 12, juce::Justification::centred,
               false);
    g.setColour(juce::Colour(0xff4a5561));
    g.setFont(ui::mono(4.5f));
    g.drawText("L", master.getX() + 40, master.getBottom() - 32, 10, 10,
               juce::Justification::centred, false);
    g.drawText("R", master.getRight() - 16, master.getBottom() - 32, 10, 10,
               juce::Justification::centred, false);

    g.setColour(juce::Colour(0xff252d36));
    g.fillRect(master.getX() + 8, master.getBottom() - 24, master.getWidth() - 16, 1);
    ui::drawIcon(g, Icon::headphones,
                 juce::Rectangle<float>(static_cast<float>(master.getX() + 28),
                                        static_cast<float>(master.getBottom() - 20), 13.0f, 13.0f),
                 juce::Colour(0xff56626e), 1.1f);
    g.setColour(juce::Colour(0xff56626e));
    g.setFont(ui::mono(5.0f));
    g.drawText("MAIN OUT", master.getX() + 45, master.getBottom() - 20, 60, 14,
               juce::Justification::centredLeft, false);
}

void MixerPanel::mouseDown(const juce::MouseEvent& event)
{
    if (event.y < topLineHeight)
        return;

    if (addTrackBounds().contains(event.getPosition()))
    {
        if (onAddTrack)
            onAddTrack();

        return;
    }

    if (event.x >= getWidth() - masterWidth)
    {
        auto area = masterFaderBounds();

        if (area.expanded(10, 0).contains(event.getPosition()))
        {
            drag = Drag::master;
            dragArea = area;
            dragValue = project.masterGain.load();

            if (onBeforeEdit)
                onBeforeEdit();

            const auto normalized = juce::jlimit(
                0.0f, 1.0f,
                (static_cast<float>(area.getBottom()) - static_cast<float>(event.y))
                    / static_cast<float>(area.getHeight()));
            project.masterGain.store(normalized);

            if (onChanged)
                onChanged();

            repaint();
        }

        return;
    }

    const int index = trackAtPoint(event.x, event.y);

    if (index < 0)
        return;

    if (onSelectTrack)
        onSelectTrack(index);

    const auto insertTags = insertTagBounds(index, 0)
                                .getUnion(insertTagBounds(index, 1))
                                .expanded(2, 4);

    if (insertTags.contains(event.getPosition()))
    {
        if (onFxRequested)
            onFxRequested(index);

        return;
    }

    const int button = buttonAtPoint(index, event.x, event.y);

    if (button >= 0)
    {
        auto& track = *project.tracks[static_cast<size_t>(index)];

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

    if (panBounds(index).expanded(0, 5).contains(event.getPosition()))
    {
        drag = Drag::pan;
        dragArea = panBounds(index);
        dragTrack = index;

        if (onBeforeEdit)
            onBeforeEdit();

        const auto ratio = juce::jlimit(0.0f, 1.0f,
                                        (event.x - static_cast<float>(dragArea.getX()))
                                            / static_cast<float>(dragArea.getWidth()));
        project.tracks[static_cast<size_t>(index)]->pan.store(ratio * 2.0f - 1.0f);

        if (onChanged)
            onChanged();

        repaint();
        return;
    }

    if (faderBounds(index).contains(event.getPosition()))
    {
        drag = Drag::fader;
        dragArea = faderBounds(index);
        dragTrack = index;

        if (onBeforeEdit)
            onBeforeEdit();

        const auto ratio = juce::jlimit(0.0f, 1.0f,
                                        (static_cast<float>(dragArea.getBottom())
                                         - static_cast<float>(event.y))
                                            / static_cast<float>(dragArea.getHeight()));
        project.tracks[static_cast<size_t>(index)]->gain.store(ratio);

        if (onChanged)
            onChanged();

        repaint();
    }
}

void MixerPanel::mouseDrag(const juce::MouseEvent& event)
{
    if (drag == Drag::none)
        return;

    if (drag == Drag::master)
    {
        const auto ratio = juce::jlimit(
            0.0f, 1.0f,
            (static_cast<float>(dragArea.getBottom()) - static_cast<float>(event.y))
                / static_cast<float>(dragArea.getHeight()));
        project.masterGain.store(ratio);

        if (onChanged)
            onChanged();

        repaint();
        return;
    }

    if (dragTrack < 0 || dragTrack >= static_cast<int>(project.tracks.size()))
        return;

    auto& track = *project.tracks[static_cast<size_t>(dragTrack)];

    if (drag == Drag::fader)
    {
        const auto ratio = juce::jlimit(
            0.0f, 1.0f,
            (static_cast<float>(dragArea.getBottom()) - static_cast<float>(event.y))
                / static_cast<float>(dragArea.getHeight()));
        track.gain.store(ratio);
    }
    else if (drag == Drag::pan)
    {
        const auto ratio = juce::jlimit(0.0f, 1.0f,
                                        (event.x - static_cast<float>(dragArea.getX()))
                                            / static_cast<float>(dragArea.getWidth()));
        track.pan.store(ratio * 2.0f - 1.0f);
    }

    if (onChanged)
        onChanged();

    repaint();
}

void MixerPanel::mouseUp(const juce::MouseEvent&)
{
    drag = Drag::none;
}

void MixerPanel::mouseMove(const juce::MouseEvent& event)
{
    juce::ignoreUnused(event);
    setMouseCursor(juce::MouseCursor::NormalCursor);
}

void MixerPanel::mouseExit(const juce::MouseEvent&)
{
    setMouseCursor(juce::MouseCursor::NormalCursor);
}
} // namespace tandem
