#include "MainComponent.h"
#include "UiKit.h"

namespace tandem
{
using ui::Icon;

namespace
{
constexpr int headerHeight = 38;
constexpr int contentPadding = 13;

juce::String presetLabel(const juce::String& instrument)
{
    if (instrument.equalsIgnoreCase("Drums"))
        return "Drum Machine";
    if (instrument.equalsIgnoreCase("Bass"))
        return "Sub Bass";
    if (instrument.equalsIgnoreCase("Keys"))
        return "Night Keys";
    if (instrument.equalsIgnoreCase("Lead"))
        return "Glass Lead";
    if (instrument.equalsIgnoreCase("Pad"))
        return "Air Pad";
    return instrument;
}

juce::String gainDbLabel(float gain)
{
    if (gain <= 0.001f)
        return juce::String::fromUTF8("\xe2\x88\x92\xe2\x88\x9e") + " dB";

    const float db = 20.0f * std::log10(gain);
    return (db > 0.001f ? "+" : "") + juce::String(db, 1) + " dB";
}

juce::String eqDbLabel(float value)
{
    return (value > 0.0f ? "+" : "") + juce::String(value, 1) + " dB";
}

juce::String hzLabel(float value)
{
    if (value >= 1000.0f)
        return juce::String(value / 1000.0f, 1) + " kHz";

    return juce::String(juce::roundToInt(value)) + " Hz";
}

juce::String panText(float pan)
{
    if (std::abs(pan) < 0.02f)
        return "CENTER";

    return juce::String(juce::roundToInt(std::abs(pan) * 100.0f)) + (pan < 0.0f ? " L" : " R");
}

float monoWidth(const juce::String& text, float size)
{
    return static_cast<float>(text.length()) * size * 0.6f;
}

const char* const presetInstruments[] = { "Drums", "Bass", "Keys", "Lead", "Pad" };
} // namespace

InspectorPanel::InspectorPanel(Project& projectToUse) : project(projectToUse)
{
    setMouseCursor(juce::MouseCursor::NormalCursor);
}

Track* InspectorPanel::track() const
{
    if (trackIndex < 0 || trackIndex >= static_cast<int>(project.tracks.size()))
        return nullptr;

    return project.tracks[static_cast<size_t>(trackIndex)].get();
}

Clip* InspectorPanel::clip() const
{
    auto* selected = track();

    if (selected == nullptr || clipIndex < 0 || clipIndex >= static_cast<int>(selected->clips.size()))
        return nullptr;

    return &selected->clips[static_cast<size_t>(clipIndex)];
}

void InspectorPanel::setTrack(int index)
{
    trackIndex = juce::jlimit(0, juce::jmax(0, static_cast<int>(project.tracks.size()) - 1), index);
    clipIndex = -1;
    scroll = 0.0f;
    repaint();
}

void InspectorPanel::setClip(int clipTrackIndex, int clipIndexToUse)
{
    clipIndex = clipTrackIndex == trackIndex ? clipIndexToUse : -1;
    repaint();
}

InspectorPanel::Layout InspectorPanel::computeLayout() const
{
    Layout l;
    const int cw = getWidth() - contentPadding * 2;
    auto* selected = track();

    if (selected == nullptr || cw <= 0)
        return l;

    l.colorBar = { 0, 0, 4, 35 };
    const bool muted = selected->mute.load();
    const int statusWidth = muted ? 31 : 25;
    l.status = { cw - statusWidth, 10, statusWidth, 14 };
    l.name = { 13, 11, juce::jmax(40, l.status.getX() - 13 - 8), 19 };

    for (int index = 0; index < 7; ++index)
        l.swatches[index] = { 13 + index * 20, 46, 14, 14 };

    auto addSlider = [&l](Target target, int labelTop, int x, int width, float minValue,
                          float maxValue)
    {
        l.sliders.push_back({ target, { x, labelTop + 13, width, 12 }, minValue, maxValue });
        return labelTop + 25;
    };

    int y = 60;

    if (auto* selectedClip = clip())
    {
        const int cardX = 0;
        const int cardY = y + 15;
        const int innerX = cardX + 11;
        const int innerWidth = cw - 22;
        int cy = cardY + 11;

        cy += 16; // Section heading plus its bottom margin.
        l.clipName = { innerX, cy, innerWidth, 27 };
        cy += 27 + 8;

        const int factWidth = (innerWidth - 12) / 3;

        for (int index = 0; index < 3; ++index)
            l.clipFacts[index] = { innerX + index * (factWidth + 6), cy, factWidth, 32 };

        cy += 32 + 7;
        cy = addSlider(Target::clipGain, cy, innerX, innerWidth, 0.0f, 2.0f);
        cy += 6;

        const int fadeWidth = (innerWidth - 8) / 2;
        const float fadeMax = static_cast<float>(juce::jmax(0.25, selectedClip->length / 2.0));
        l.sliders.push_back({ Target::fadeIn, { innerX, cy + 12, fadeWidth, 12 }, 0.0f, fadeMax });
        l.sliders.push_back(
            { Target::fadeOut, { innerX + fadeWidth + 8, cy + 12, fadeWidth, 12 }, 0.0f, fadeMax });
        cy += 24 + 9;

        l.clipDelete = { innerX, cy, innerWidth, 26 };
        cy += 26 + 10;

        l.clipCard = { cardX, cardY, cw, cy - cardY + 1 };
        y = l.clipCard.getBottom();
    }

    // Voice.
    y += 18;
    l.voiceTop = y;
    const int voiceBody = y + 29;

    if (selected->instrument.equalsIgnoreCase("Audio"))
    {
        l.audioInput = { 0, voiceBody, cw, 23 };
        l.armButton = { 0, voiceBody + 31, cw, 28 };
        y = l.armButton.getBottom();
    }
    else
    {
        l.instrument = { cw - 142, voiceBody, 142, 26 };
        y = voiceBody + 26;
    }

    // Level and space.
    y += 18;
    l.levelTop = y;
    int top = y + 29 + 10;
    top = addSlider(Target::volume, top, 0, cw, 0.0f, 1.0f);
    top += 10;
    top = addSlider(Target::pan, top, 0, cw, -1.0f, 1.0f);
    top += 9;
    l.automationButton = { 0, top, cw, 27 };
    top += 27 + 10;
    top = addSlider(Target::lowpass, top, 0, cw, 180.0f, 18000.0f);
    top += 10;
    top = addSlider(Target::reverb, top, 0, cw, 0.0f, 1.0f);
    y = top;

    // Channel strip.
    y += 18;
    l.stripTop = y;
    top = y + 29;
    const int bandWidth = (cw - 12) / 3;
    const int bandHeight = 47;
    const Target eqTargets[3] = { Target::lowGain, Target::midGain, Target::highGain };

    for (int index = 0; index < 3; ++index)
    {
        l.eqBand[index] = { index * (bandWidth + 6), top, bandWidth, bandHeight };
        l.sliders.push_back({ eqTargets[index],
                              { l.eqBand[index].getX() + 7, top + 32, bandWidth - 14, 10 },
                              -15.0f, 15.0f });
    }

    top += bandHeight + 10;
    top += 10;
    top = addSlider(Target::drive, top, 0, cw, 0.0f, 1.0f);
    top += 10;
    top = addSlider(Target::compressor, top, 0, cw, 0.0f, 1.0f);
    top += 10;
    top = addSlider(Target::delaySend, top, 0, cw, 0.0f, 1.0f);
    y = top;

    // Routing.
    y += 18;
    l.routeTop = y;
    top = y + 29 + 5 + 4 * 24;
    y = top;

    // Footer.
    y += 15;
    l.footerTop = y;
    int fy = y + 5;
    l.moveUp = { 0, fy, 24, 23 };
    l.moveDown = { 28, fy, 24, 23 };
    l.duplicate = { 56, fy, cw - 56, 23 };
    fy += 23 + 6 + 10 + 9;
    l.deleteTrack = { 0, fy, cw, 26 };
    fy += 26 + 10 + 8;
    y = fy;

    l.totalHeight = y;
    return l;
}

float InspectorPanel::maxScrollFor(const Layout& layout) const
{
    const int viewport = juce::jmax(0, getHeight() - headerHeight);
    return static_cast<float>(
        juce::jmax(0, contentPadding + layout.totalHeight + contentPadding - viewport));
}

juce::Rectangle<int> InspectorPanel::sliderArea(const Layout& layout, Target target) const
{
    for (const auto& slider : layout.sliders)
        if (slider.target == target)
            return slider.area;

    return {};
}

void InspectorPanel::paint(juce::Graphics& g)
{
    auto* selected = track();
    const int cw = getWidth() - contentPadding * 2;

    g.fillAll(juce::Colour(0xff0f1217));
    g.setGradientFill(juce::ColourGradient(Colour::accent.withAlpha(0.04f),
                                           static_cast<float>(getWidth()), 0.0f,
                                           juce::Colours::transparentBlack,
                                           static_cast<float>(getWidth()) - 180.0f, 240.0f, false));
    g.fillRect(getLocalBounds());

    g.setColour(Colour::line);
    g.fillRect(0, 0, 1, getHeight());

    // Header.
    g.setColour(juce::Colour(0xff11151a));
    g.fillRect(0, 0, getWidth(), headerHeight);
    g.setColour(Colour::line);
    g.fillRect(0, headerHeight - 1, getWidth(), 1);
    g.setColour(juce::Colour(0xff909ba7));
    g.setFont(ui::mono(7.5f));
    g.drawText("INSPECTOR", 13, 10, 130, 18, juce::Justification::centredLeft, false);
    g.setColour(juce::Colour(0xff4f5a66));
    g.drawText(selected != nullptr ? juce::String(trackIndex + 1).paddedLeft('0', 2) : "--",
               getWidth() - 40, 10, 26, 18, juce::Justification::centredRight, false);

    if (selected == nullptr)
    {
        g.setColour(Colour::muted);
        g.setFont(ui::sans(11.0f));
        g.drawFittedText("Select a track to inspect its channel.", 18, headerHeight + 24,
                         getWidth() - 36, 60, juce::Justification::topLeft, 3);
        return;
    }

    const auto layout = computeLayout();
    const float maxScroll = maxScrollFor(layout);
    scroll = juce::jlimit(0.0f, maxScroll, scroll);

    g.saveState();
    g.reduceClipRegion(0, headerHeight, getWidth(), getHeight() - headerHeight);
    g.addTransform(juce::AffineTransform::translation(static_cast<float>(contentPadding),
                                                     static_cast<float>(headerHeight
                                                                        + contentPadding)
                                                         - scroll));

    auto section = [&](int top, const juce::String& title, const juce::String& tag)
    {
        g.setColour(juce::Colour(0xff1f252e));
        g.fillRect(0, top, cw, 1);
        g.setColour(juce::Colour(0xff778391));
        g.setFont(ui::mono(6.5f));
        g.drawText(title, 0, top + 13, cw - 90, 9, juce::Justification::centredLeft, false);
        g.setColour(juce::Colour(0xff52606c));
        g.setFont(ui::mono(5.5f));
        g.drawText(tag, cw - 90, top + 13, 90, 9, juce::Justification::centredRight, false);
    };

    // Identity.
    g.setColour(selected->colour);
    g.fillRoundedRectangle(layout.colorBar.toFloat(), 3.0f);

    g.setColour(juce::Colour(0xff596572));
    g.setFont(ui::mono(6.0f));
    g.drawText(selected->instrument.equalsIgnoreCase("Audio")
                   ? juce::String("AUDIO CHANNEL")
                   : selected->instrument.toUpperCase() + " INSTRUMENT",
               13, 1, juce::jmax(60, layout.name.getWidth()), 8, juce::Justification::centredLeft,
               true);

    g.setColour(juce::Colour(0xffe0e6ec));
    g.setFont(ui::sans(14.0f, true));
    g.drawText(selected->name, layout.name, juce::Justification::centredLeft, true);

    const bool muted = selected->mute.load();
    g.setColour(muted ? Colour::amber.withAlpha(0.06f) : Colour::accent.withAlpha(0.06f));
    g.fillRoundedRectangle(layout.status.toFloat(), 3.0f);
    g.setColour(muted ? Colour::amber.withAlpha(0.28f) : Colour::accent.withAlpha(0.22f));
    g.drawRoundedRectangle(layout.status.toFloat(), 3.0f, 1.0f);
    g.setColour(muted ? Colour::amber : Colour::accent);
    g.setFont(ui::mono(5.5f));
    g.drawText(muted ? "MUTED" : "LIVE", layout.status, juce::Justification::centred, false);

    // Colour swatches.
    for (int index = 0; index < 7; ++index)
    {
        const auto area = layout.swatches[index].toFloat();
        const bool active = selected->colour == ui::trackColours[index];

        if (active)
        {
            g.setColour(juce::Colours::white.withAlpha(0.55f));
            g.drawEllipse(area.expanded(1.5f), 1.0f);
        }

        g.setColour(ui::trackColours[index].withAlpha(active ? 1.0f : 0.7f));
        g.fillEllipse(area);
    }

    // Selected clip.
    if (auto* selectedClip = clip())
    {
        const auto card = layout.clipCard.toFloat();
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff151a21), 0.0f,
                                               static_cast<float>(layout.clipCard.getY()),
                                               juce::Colour(0xff11151a), 0.0f,
                                               static_cast<float>(layout.clipCard.getBottom()),
                                               false));
        g.fillRoundedRectangle(card, 7.0f);
        g.setColour(juce::Colour(0xff28303a));
        g.drawRoundedRectangle(card, 7.0f, 1.0f);

        const int innerX = layout.clipCard.getX() + 11;
        const int innerRight = layout.clipCard.getRight() - 11;
        g.setColour(juce::Colour(0xff778391));
        g.setFont(ui::mono(6.5f));
        g.drawText("SELECTED CLIP", innerX, layout.clipCard.getY() + 11, 140, 9,
                   juce::Justification::centredLeft, false);
        g.setColour(Colour::accent);
        g.setFont(ui::mono(5.5f));
        g.drawText(selectedClip->isAudio() ? "AUDIO" : "MIDI", innerRight - 60,
                   layout.clipCard.getY() + 11, 60, 9, juce::Justification::centredRight, false);

        g.setColour(juce::Colour(0xff0b0e12));
        g.fillRoundedRectangle(layout.clipName.toFloat(), 4.0f);
        g.setColour(juce::Colour(0xff2a323c));
        g.drawRoundedRectangle(layout.clipName.toFloat(), 4.0f, 1.0f);
        g.setColour(juce::Colour(0xffcbd4dc));
        g.setFont(ui::sans(10.0f));
        g.drawText(selectedClip->name, layout.clipName.reduced(7, 0),
                   juce::Justification::centredLeft, true);

        const juce::String facts[3] = {
            juce::String(selectedClip->start, 2), juce::String(selectedClip->length, 2),
            selectedClip->isAudio()
                ? juce::String(selectedClip->audioBuffer != nullptr ? "LOADED" : "MISSING")
                : juce::String(selectedClip->notes.size())
        };
        const juce::String labels[3] = { "START", "LENGTH",
                                         selectedClip->isAudio() ? "SOURCE" : "NOTES" };

        for (int index = 0; index < 3; ++index)
        {
            const auto box = layout.clipFacts[index];
            g.setColour(juce::Colours::black.withAlpha(0.21f));
            g.fillRoundedRectangle(box.toFloat(), 3.0f);
            g.setColour(juce::Colour(0xff586471));
            g.setFont(ui::mono(5.5f));
            g.drawText(labels[index], box.getX() + 6, box.getY() + 6, box.getWidth() - 10, 8,
                       juce::Justification::centredLeft, false);
            g.setColour(juce::Colour(0xffb1bcc7));
            g.setFont(ui::mono(8.0f));
            g.drawText(facts[index], box.getX() + 6, box.getY() + 17, box.getWidth() - 10, 10,
                       juce::Justification::centredLeft, true);
        }

        const auto deleteArea = layout.clipDelete;
        g.setColour(juce::Colour(0xff2c343d));
        g.drawRoundedRectangle(deleteArea.toFloat(), 4.0f, 1.0f);
        const int totalWidth = 62;
        const int startX = deleteArea.getCentreX() - totalWidth / 2;
        ui::drawIcon(g, Icon::trash,
                     juce::Rectangle<float>(static_cast<float>(startX),
                                            static_cast<float>(deleteArea.getY() + 7), 13.0f,
                                            13.0f),
                     juce::Colour(0xff6c7885), 1.1f);
        g.setColour(juce::Colour(0xff6c7885));
        g.setFont(ui::mono(6.0f));
        g.drawText("DELETE CLIP", startX + 18, deleteArea.getY(), totalWidth - 18,
                   deleteArea.getHeight(), juce::Justification::centredLeft, false);
    }

    auto paintSlider = [&](Target target, int labelOffset = 13)
    {
        const auto area = sliderArea(layout, target);

        if (area.isEmpty())
            return;

        juce::String label;
        juce::String value;
        float normalized = 0.0f;
        bool automated = false;
        bool eqStyle = false;

        switch (target)
        {
            case Target::volume:
                label = "VOLUME";
                value = juce::String(juce::roundToInt(selected->gain.load() * 100.0f)) + "%";
                normalized = juce::jlimit(0.0f, 1.0f, selected->gain.load());
                automated = !selected->volumeAutomation.empty();
                break;

            case Target::pan:
                label = "PAN";
                value = panText(selected->pan.load());
                normalized = juce::jlimit(0.0f, 1.0f, (selected->pan.load() + 1.0f) * 0.5f);
                automated = !selected->panAutomation.empty();
                break;

            case Target::clipGain:
                if (auto* c = clip())
                {
                    label = "CLIP GAIN";
                    value = gainDbLabel(c->gain);
                    normalized = juce::jlimit(0.0f, 1.0f, c->gain / 2.0f);
                }
                break;

            case Target::fadeIn:
                if (auto* c = clip())
                {
                    label = "FADE IN";
                    value = juce::String(c->fadeIn, 2) + " b";
                    normalized = static_cast<float>(
                        juce::jlimit(0.0, 1.0, c->fadeIn / juce::jmax(0.25, c->length / 2.0)));
                }
                break;

            case Target::fadeOut:
                if (auto* c = clip())
                {
                    label = "FADE OUT";
                    value = juce::String(c->fadeOut, 2) + " b";
                    normalized = static_cast<float>(
                        juce::jlimit(0.0, 1.0, c->fadeOut / juce::jmax(0.25, c->length / 2.0)));
                }
                break;

            case Target::lowpass:
                label = "LOW-PASS";
                value = hzLabel(selected->lowpass.load());
                normalized = juce::jlimit(0.0f, 1.0f, (selected->lowpass.load() - 180.0f)
                                                          / (18000.0f - 180.0f));
                break;

            case Target::reverb:
                label = "REVERB SEND";
                value = juce::String(juce::roundToInt(selected->reverbSend.load() * 100.0f)) + "%";
                normalized = juce::jlimit(0.0f, 1.0f, selected->reverbSend.load());
                break;

            case Target::lowGain:
            case Target::midGain:
            case Target::highGain:
            {
                const float gain = target == Target::lowGain ? selected->lowGain.load()
                                   : target == Target::midGain ? selected->midGain.load()
                                                               : selected->highGain.load();
                normalized = juce::jlimit(0.0f, 1.0f, (gain + 15.0f) / 30.0f);
                eqStyle = true;
                break;
            }

            case Target::drive:
                label = "DRIVE / SATURATION";
                value = juce::String(juce::roundToInt(selected->drive.load() * 100.0f)) + "%";
                normalized = juce::jlimit(0.0f, 1.0f, selected->drive.load());
                break;

            case Target::compressor:
                label = "COMPRESSOR";
                value = juce::String(juce::roundToInt(selected->compressor.load() * 100.0f)) + "%";
                normalized = juce::jlimit(0.0f, 1.0f, selected->compressor.load());
                break;

            case Target::delaySend:
                label = "DELAY SEND";
                value = juce::String(juce::roundToInt(selected->delaySend.load() * 100.0f)) + "%";
                normalized = juce::jlimit(0.0f, 1.0f, selected->delaySend.load());
                break;

            default:
                break;
        }

        if (eqStyle)
        {
            g.setColour(juce::Colour(0xff35404b));
            g.fillRoundedRectangle(static_cast<float>(area.getX()),
                                   static_cast<float>(area.getCentreY()) - 1.0f,
                                   static_cast<float>(area.getWidth()), 2.0f, 1.0f);
            const float thumbX = static_cast<float>(area.getX())
                                 + static_cast<float>(area.getWidth()) * normalized;
            g.setColour(Colour::accent);
            g.fillEllipse(thumbX - 3.5f, static_cast<float>(area.getCentreY()) - 3.5f, 7.0f,
                          7.0f);
            return;
        }

        const int labelY = area.getY() - labelOffset;
        g.setColour(juce::Colour(0xff6e7a87));
        g.setFont(ui::mono(5.7f));
        g.drawText(label, area.getX(), labelY, 140, 10, juce::Justification::centredLeft, false);

        if (automated)
        {
            const float labelWidth = monoWidth(label, 5.7f);
            const juce::Rectangle<float> badge(static_cast<float>(area.getX()) + labelWidth + 5.0f,
                                               static_cast<float>(labelY) + 1.0f, 16.0f, 8.0f);
            g.setColour(Colour::accent.withAlpha(0.22f));
            g.drawRoundedRectangle(badge, 2.0f, 1.0f);
            g.setColour(Colour::accent);
            g.setFont(ui::mono(4.6f));
            g.drawText("AUTO", badge, juce::Justification::centred, false);
        }

        g.setColour(juce::Colour(0xffa7b2bd));
        g.setFont(ui::mono(5.7f));
        g.drawText(value, area.getRight() - 110, labelY, 110, 10,
                   juce::Justification::centredRight, false);

        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff38434f), 0.0f,
                                               static_cast<float>(area.getCentreY()),
                                               juce::Colour(0xff222b34),
                                               static_cast<float>(area.getRight()),
                                               static_cast<float>(area.getCentreY()), false));
        g.fillRoundedRectangle(static_cast<float>(area.getX()),
                               static_cast<float>(area.getCentreY()) - 1.5f,
                               static_cast<float>(area.getWidth()), 3.0f, 1.5f);

        const float thumbX = static_cast<float>(area.getX())
                             + static_cast<float>(area.getWidth()) * normalized;
        g.setColour(juce::Colour(0xffd4dbe2));
        g.fillEllipse(thumbX - 4.5f, static_cast<float>(area.getCentreY()) - 4.5f, 9.0f, 9.0f);
        g.setColour(juce::Colour(0xff6f7c88));
        g.drawEllipse(thumbX - 4.5f, static_cast<float>(area.getCentreY()) - 4.5f, 9.0f, 9.0f,
                      1.0f);
    };

    // Clip controls sit inside the card and have their own label spacing.
    if (clip() != nullptr)
    {
        paintSlider(Target::clipGain, 12);
        paintSlider(Target::fadeIn, 12);
        paintSlider(Target::fadeOut, 12);
    }

    // Voice.
    section(layout.voiceTop, "VOICE",
            selected->instrument.equalsIgnoreCase("Audio")
                ? "INPUT"
                : (selected->instrumentPlugin != nullptr ? "PLUG-IN" : "SYNTH"));

    if (selected->instrument.equalsIgnoreCase("Audio"))
    {
        const auto inputRow = layout.audioInput;
        g.setColour(juce::Colour(0xff12161b));
        g.fillRoundedRectangle(inputRow.toFloat(), 4.0f);
        g.setColour(juce::Colour(0xff283039));
        g.drawRoundedRectangle(inputRow.toFloat(), 4.0f, 1.0f);
        g.setColour(juce::Colour(0xff54616e));
        g.fillEllipse(static_cast<float>(inputRow.getX() + 8),
                      static_cast<float>(inputRow.getCentreY()) - 2.5f, 5.0f, 5.0f);
        g.setColour(juce::Colour(0xff98a3ae));
        g.setFont(ui::mono(6.0f));
        g.drawText("MIC / INPUT 1", inputRow.getX() + 19, inputRow.getY(),
                   inputRow.getWidth() - 110, inputRow.getHeight(), juce::Justification::centredLeft,
                   false);
        g.setColour(juce::Colour(0xff596572));
        g.setFont(ui::mono(5.5f));
        g.drawText(selected->armed.load() ? "ARMED" : "STANDBY", inputRow.getRight() - 80,
                   inputRow.getY(), 72, inputRow.getHeight(), juce::Justification::centredRight,
                   false);

        const bool armed = selected->armed.load();
        const auto arm = layout.armButton;
        g.setColour(armed ? juce::Colour(0xfff16a7c).withAlpha(0.10f) : juce::Colour(0xff151a20));
        g.fillRoundedRectangle(arm.toFloat(), 4.0f);
        g.setColour(armed ? juce::Colour(0xfff16a7c).withAlpha(0.45f) : juce::Colour(0xff2b333d));
        g.drawRoundedRectangle(arm.toFloat(), 4.0f, 1.0f);
        const auto armColour = armed ? juce::Colour(0xffff8b99) : juce::Colour(0xff818d99);
        const auto armText = armed ? juce::String("DISARM TRACK") : juce::String("ARM FOR RECORDING");
        const float textWidth = monoWidth(armText, 6.0f);
        const float startX = static_cast<float>(arm.getCentreX()) - (textWidth + 18.0f) * 0.5f;
        ui::drawIcon(g, Icon::record,
                     juce::Rectangle<float>(startX, static_cast<float>(arm.getY() + 8), 12.0f,
                                            12.0f),
                     armColour, 1.2f);
        g.setColour(armColour);
        g.setFont(ui::mono(6.0f));
        g.drawText(armText, static_cast<int>(startX + 18.0f), arm.getY(),
                   arm.getWidth() - static_cast<int>(startX) - 18, arm.getHeight(),
                   juce::Justification::centredLeft, false);
    }
    else
    {
        g.setColour(juce::Colour(0xff7a8693));
        g.setFont(ui::mono(6.0f));
        g.drawText("INSTRUMENT", 0, layout.instrument.getY(), 100, layout.instrument.getHeight(),
                   juce::Justification::centredLeft, false);
        g.setColour(juce::Colour(0xff14191f));
        g.fillRoundedRectangle(layout.instrument.toFloat(), 4.0f);
        g.setColour(juce::Colour(0xff2a323c));
        g.drawRoundedRectangle(layout.instrument.toFloat(), 4.0f, 1.0f);
        const bool hosted = selected->instrumentPlugin != nullptr;
        const auto instrumentText = hosted && selected->instrumentPluginName.isNotEmpty()
                                        ? selected->instrumentPluginName
                                        : presetLabel(selected->instrument);
        g.setColour(hosted ? Colour::accent : juce::Colour(0xffb0bbc6));
        g.setFont(ui::mono(7.0f));
        g.drawText(instrumentText, layout.instrument.reduced(8, 0),
                   juce::Justification::centredLeft, true);
        ui::drawIcon(g, Icon::chevronDown,
                     juce::Rectangle<float>(static_cast<float>(layout.instrument.getRight() - 17),
                                            static_cast<float>(layout.instrument.getY() + 9), 8.0f,
                                            8.0f),
                     juce::Colour(0xff5f6b77), 1.0f);
    }

    // Level and space.
    section(layout.levelTop, "LEVEL & SPACE", "POST");
    paintSlider(Target::volume);
    paintSlider(Target::pan);

    const auto automationArea = layout.automationButton;
    g.setColour(Colour::accent.withAlpha(0.035f));
    g.fillRoundedRectangle(automationArea.toFloat(), 4.0f);
    g.setColour(Colour::accent.withAlpha(0.18f));
    g.drawRoundedRectangle(automationArea.toFloat(), 4.0f, 1.0f);
    ui::drawIcon(g, Icon::automation,
                 juce::Rectangle<float>(static_cast<float>(automationArea.getX() + 7),
                                        static_cast<float>(automationArea.getY() + 7), 13.0f,
                                        13.0f),
                 juce::Colour(0xff7ca99f), 1.1f);
    g.setColour(juce::Colour(0xff7ca99f));
    g.setFont(ui::mono(5.7f));
    g.drawText("EDIT AUTOMATION", automationArea.getX() + 25, automationArea.getY(),
               automationArea.getWidth() - 80, automationArea.getHeight(),
               juce::Justification::centredLeft, false);
    g.setColour(juce::Colour(0xff4e5c67));
    g.setFont(ui::mono(5.0f));
    g.drawText(juce::String(selected->volumeAutomation.size() + selected->panAutomation.size())
                   + " POINTS",
               automationArea.getRight() - 62, automationArea.getY(), 55,
               automationArea.getHeight(), juce::Justification::centredRight, false);

    paintSlider(Target::lowpass);
    paintSlider(Target::reverb);

    // Channel strip.
    section(layout.stripTop, "CHANNEL STRIP", "INSERT");

    const juce::String eqLabels[3] = { "LOW", "MID", "HIGH" };
    const float eqValues[3] = { selected->lowGain.load(), selected->midGain.load(),
                                selected->highGain.load() };

    for (int index = 0; index < 3; ++index)
    {
        const auto band = layout.eqBand[index];
        g.setColour(juce::Colours::black.withAlpha(0.15f));
        g.fillRoundedRectangle(band.toFloat(), 4.0f);
        g.setColour(juce::Colour(0xff252d36));
        g.drawRoundedRectangle(band.toFloat(), 4.0f, 1.0f);
        g.setColour(juce::Colour(0xff677481));
        g.setFont(ui::mono(5.0f));
        g.drawText(eqLabels[index], band.getX() + 7, band.getY() + 7, band.getWidth() - 14, 8,
                   juce::Justification::centredLeft, false);
        g.setColour(juce::Colour(0xffa7b3be));
        g.setFont(ui::mono(7.0f));
        g.drawText(eqDbLabel(eqValues[index]), band.getX() + 7, band.getY() + 18,
                   band.getWidth() - 14, 10, juce::Justification::centredLeft, false);
    }

    paintSlider(Target::lowGain);
    paintSlider(Target::midGain);
    paintSlider(Target::highGain);
    paintSlider(Target::drive);
    paintSlider(Target::compressor);
    paintSlider(Target::delaySend);

    // Routing.
    section(layout.routeTop, "ROUTING", "FLOW");

    struct RouteRow
    {
        const char* source;
        const char* destination;
        bool send;
    };

    const RouteRow routes[4] = {
        { selected->instrument.equalsIgnoreCase("Audio")
              ? "INPUT 1"
              : (selected->instrumentPlugin != nullptr ? "PLUG-IN" : "SYNTH VOICE"),
          "DRIVE", false },
        { "DRIVE", "EQ / COMP", false },
        { "SEND A", "PLATE REVERB", true },
        { "SEND B", "TAPE DELAY", true }
    };

    const auto arrow = juce::String::fromUTF8("\xe2\x86\x92");

    for (int index = 0; index < 4; ++index)
    {
        const juce::Rectangle<int> row(0, layout.routeTop + 29 + 5 + index * 24, cw, 19);
        const bool send = routes[index].send;
        g.setColour(juce::Colours::black.withAlpha(0.14f));
        g.fillRoundedRectangle(row.toFloat(), 3.0f);
        g.setColour(send ? Colour::accent.withAlpha(0.12f) : juce::Colour(0xff202731));
        g.drawRoundedRectangle(row.toFloat(), 3.0f, 1.0f);

        g.setColour(juce::Colour(0xff778390));
        g.setFont(ui::mono(5.5f));
        g.drawText(routes[index].source, row.getX() + 7, row.getY(), 100, row.getHeight(),
                   juce::Justification::centredLeft, true);
        g.setColour(juce::Colour(0xff47525e));
        g.drawText(arrow, row.getX(), row.getY(), row.getWidth(), row.getHeight(),
                   juce::Justification::centred, false);
        g.setColour(send ? Colour::accent : juce::Colour(0xff9aa5b0));
        g.drawText(routes[index].destination, row.getRight() - 117, row.getY(), 110,
                   row.getHeight(), juce::Justification::centredRight, true);
    }

    // Footer.
    g.setColour(juce::Colour(0xff1f252e));
    g.fillRect(0, layout.footerTop, cw, 1);

    const bool canUp = trackIndex > 0;
    const bool canDown = trackIndex < static_cast<int>(project.tracks.size()) - 1;

    auto paintMoveButton = [&](juce::Rectangle<int> area, const juce::String& glyph, bool enabled)
    {
        g.setColour(juce::Colour(0xff12171d));
        g.fillRoundedRectangle(area.toFloat(), 3.0f);
        g.setColour(juce::Colour(0xff29323b));
        g.drawRoundedRectangle(area.toFloat(), 3.0f, 1.0f);
        g.setColour(enabled ? juce::Colour(0xff74818d) : juce::Colour(0xff74818d).withAlpha(0.28f));
        g.setFont(ui::mono(10.0f));
        g.drawText(glyph, area, juce::Justification::centred, false);
    };

    paintMoveButton(layout.moveUp, juce::String::fromUTF8("\xe2\x86\x91"), canUp);
    paintMoveButton(layout.moveDown, juce::String::fromUTF8("\xe2\x86\x93"), canDown);

    g.setColour(juce::Colour(0xff12171d));
    g.fillRoundedRectangle(layout.duplicate.toFloat(), 3.0f);
    g.setColour(juce::Colour(0xff29323b));
    g.drawRoundedRectangle(layout.duplicate.toFloat(), 3.0f, 1.0f);
    const juce::String duplicateText = "DUPLICATE TRACK";
    const float duplicateWidth = monoWidth(duplicateText, 5.2f);
    const float duplicateX = static_cast<float>(layout.duplicate.getCentreX())
                             - (duplicateWidth + 17.0f) * 0.5f;
    ui::drawIcon(g, Icon::copy,
                 juce::Rectangle<float>(duplicateX, static_cast<float>(layout.duplicate.getY() + 6),
                                        12.0f, 12.0f),
                 juce::Colour(0xff7e8b97), 1.1f);
    g.setColour(juce::Colour(0xff7e8b97));
    g.setFont(ui::mono(5.2f));
    g.drawText(duplicateText, static_cast<int>(duplicateX + 17.0f), layout.duplicate.getY(),
               layout.duplicate.getWidth() - static_cast<int>(duplicateX) - 17,
               layout.duplicate.getHeight(), juce::Justification::centredLeft, false);

    const auto deleteTrack = layout.deleteTrack;
    g.setColour(juce::Colour(0xff2c343d));
    g.drawRoundedRectangle(deleteTrack.toFloat(), 4.0f, 1.0f);
    const int deleteWidth = 78;
    const int deleteX = deleteTrack.getCentreX() - deleteWidth / 2;
    ui::drawIcon(g, Icon::trash,
                 juce::Rectangle<float>(static_cast<float>(deleteX),
                                        static_cast<float>(deleteTrack.getY() + 7), 13.0f, 13.0f),
                 juce::Colour(0xff6c7885), 1.1f);
    g.setColour(juce::Colour(0xff6c7885));
    g.setFont(ui::mono(6.0f));
    g.drawText("DELETE TRACK", deleteX + 18, deleteTrack.getY(), deleteWidth - 18,
               deleteTrack.getHeight(), juce::Justification::centredLeft, false);

    const int versionY = deleteTrack.getBottom() + 10;
    g.setColour(juce::Colour(0xff3e4854));
    g.setFont(ui::mono(5.5f));
    g.drawText("TANDEM ENGINE 1.1", 0, versionY, cw, 9, juce::Justification::centred, false);

    g.restoreState();

    // Scrollbar.
    if (maxScroll > 0.5f)
    {
        const int viewport = getHeight() - headerHeight;
        const float total = 13.0f + layout.totalHeight + 13.0f;
        const float thumbHeight = juce::jmax(28.0f, viewport * (viewport / total));
        const float thumbY = headerHeight
                             + (scroll / maxScroll) * (viewport - thumbHeight);
        g.setColour(juce::Colour(0xff2c353f));
        g.fillRoundedRectangle(static_cast<float>(getWidth() - 6), thumbY, 4.0f, thumbHeight, 2.0f);
    }
}

void InspectorPanel::setTargetValue(Target target, float value)
{
    auto* selected = track();

    if (selected == nullptr)
        return;

    switch (target)
    {
        case Target::volume:
            selected->gain.store(juce::jlimit(0.0f, 1.0f, value));
            break;

        case Target::pan:
            selected->pan.store(juce::jlimit(-1.0f, 1.0f, value));
            break;

        case Target::clipGain:
            if (auto* c = clip())
                c->gain = juce::jlimit(0.0f, 2.0f, value);
            break;

        case Target::fadeIn:
            if (auto* c = clip())
            {
                c->fadeIn = juce::jlimit(0.0, juce::jmax(0.25, c->length / 2.0),
                                         static_cast<double>(value));
                c->fadeOut = juce::jmin(c->fadeOut, juce::jmax(0.0, c->length - c->fadeIn));
            }
            break;

        case Target::fadeOut:
            if (auto* c = clip())
            {
                c->fadeOut = juce::jlimit(0.0, juce::jmax(0.25, c->length / 2.0),
                                          static_cast<double>(value));
                c->fadeIn = juce::jmin(c->fadeIn, juce::jmax(0.0, c->length - c->fadeOut));
            }
            break;

        case Target::lowpass:
            selected->lowpass.store(juce::jlimit(180.0f, 18000.0f, value));
            break;

        case Target::reverb:
            selected->reverbSend.store(juce::jlimit(0.0f, 1.0f, value));
            break;

        case Target::lowGain:
            selected->lowGain.store(juce::jlimit(-15.0f, 15.0f, value));
            break;

        case Target::midGain:
            selected->midGain.store(juce::jlimit(-15.0f, 15.0f, value));
            break;

        case Target::highGain:
            selected->highGain.store(juce::jlimit(-15.0f, 15.0f, value));
            break;

        case Target::drive:
            selected->drive.store(juce::jlimit(0.0f, 1.0f, value));
            break;

        case Target::compressor:
            selected->compressor.store(juce::jlimit(0.0f, 1.0f, value));
            break;

        case Target::delaySend:
            selected->delaySend.store(juce::jlimit(0.0f, 1.0f, value));
            break;

        default:
            return;
    }

    if (onChanged)
        onChanged();

    repaint();
}

void InspectorPanel::nudgeInstrument(int direction)
{
    auto* selected = track();

    if (selected == nullptr || selected->instrument.equalsIgnoreCase("Audio")
        || selected->instrumentPlugin != nullptr)
        return;

    int current = 2;

    for (int index = 0; index < 5; ++index)
        if (selected->instrument.equalsIgnoreCase(presetInstruments[index]))
            current = index;

    const int next = (current + (direction >= 0 ? 1 : 4)) % 5;

    if (onBeforeEdit)
        onBeforeEdit();

    selected->instrument = presetInstruments[next];

    if (onChanged)
        onChanged();

    repaint();
}

void InspectorPanel::mouseDown(const juce::MouseEvent& event)
{
    auto* selected = track();

    if (selected == nullptr || event.y < headerHeight)
        return;

    const auto layout = computeLayout();
    const int cx = event.x - contentPadding;
    const int cy = event.y - headerHeight - contentPadding + juce::roundToInt(scroll);
    auto inside = [&](juce::Rectangle<int> area, int padding = 0)
    {
        return area.expanded(padding).contains(cx, cy);
    };

    for (int index = 0; index < 7; ++index)
    {
        if (!inside(layout.swatches[index], 3))
            continue;

        if (onBeforeEdit)
            onBeforeEdit();

        selected->colour = ui::trackColours[index];

        for (auto& clip : selected->clips)
            clip.colour = selected->colour;

        if (onChanged)
            onChanged();

        repaint();
        return;
    }

    if (inside(layout.status))
    {
        if (onBeforeEdit)
            onBeforeEdit();

        selected->mute.store(!selected->mute.load());

        if (onChanged)
            onChanged();

        repaint();
        return;
    }

    if (inside(layout.name))
    {
        if (onRenameTrack)
            onRenameTrack();

        return;
    }

    if (clip() != nullptr && inside(layout.clipDelete))
    {
        if (onDeleteClip)
            onDeleteClip(clipIndex);

        return;
    }

    if (inside(layout.automationButton))
    {
        if (onOpenAutomation)
            onOpenAutomation();

        return;
    }

    if (inside(layout.instrument))
    {
        if (selected->instrumentPlugin != nullptr)
        {
            if (onPluginRequested)
                onPluginRequested(getTrackIndex());

            return;
        }

        if (event.mods.isPopupMenu())
        {
            juce::PopupMenu menu;

            for (int index = 0; index < 5; ++index)
                menu.addItem(index + 1, presetLabel(presetInstruments[index]), true,
                             selected->instrument.equalsIgnoreCase(presetInstruments[index]));

            juce::Component::SafePointer<InspectorPanel> safe(this);
            menu.showMenuAsync(juce::PopupMenu::Options(), [safe](int result)
            {
                if (safe == nullptr || result <= 0)
                    return;

                auto* currentTrack = safe->track();

                if (currentTrack == nullptr)
                    return;

                if (safe->onBeforeEdit)
                    safe->onBeforeEdit();

                currentTrack->instrument = presetInstruments[result - 1];

                if (safe->onChanged)
                    safe->onChanged();

                safe->repaint();
            });
        }
        else
        {
            nudgeInstrument(1);
        }

        return;
    }

    if (inside(layout.armButton))
    {
        if (onBeforeEdit)
            onBeforeEdit();

        selected->armed.store(!selected->armed.load());

        if (onChanged)
            onChanged();

        repaint();
        return;
    }

    if (inside(layout.moveUp))
    {
        if (trackIndex > 0 && onMoveTrack)
            onMoveTrack(-1);

        return;
    }

    if (inside(layout.moveDown))
    {
        if (trackIndex < static_cast<int>(project.tracks.size()) - 1 && onMoveTrack)
            onMoveTrack(1);

        return;
    }

    if (inside(layout.duplicate))
    {
        if (onDuplicateTrack)
            onDuplicateTrack();

        return;
    }

    if (inside(layout.deleteTrack))
    {
        if (onDeleteTrack)
            onDeleteTrack();

        return;
    }

    for (const auto& slider : layout.sliders)
    {
        if (!slider.area.expanded(0, 5).contains(cx, cy))
            continue;

        drag = slider.target;
        dragArea = slider.area;
        dragMin = slider.minValue;
        dragMax = slider.maxValue;

        if (onBeforeEdit)
            onBeforeEdit();

        const float normalized = juce::jlimit(
            0.0f, 1.0f,
            static_cast<float>(cx - dragArea.getX()) / static_cast<float>(juce::jmax(1, dragArea.getWidth())));
        setTargetValue(drag, dragMin + normalized * (dragMax - dragMin));
        return;
    }
}

void InspectorPanel::mouseDrag(const juce::MouseEvent& event)
{
    if (drag == Target::none || dragArea.getWidth() <= 0)
        return;

    const int cx = event.x - contentPadding;
    const float normalized = juce::jlimit(
        0.0f, 1.0f,
        static_cast<float>(cx - dragArea.getX()) / static_cast<float>(dragArea.getWidth()));
    setTargetValue(drag, dragMin + normalized * (dragMax - dragMin));
}

void InspectorPanel::mouseUp(const juce::MouseEvent&)
{
    drag = Target::none;
}

void InspectorPanel::mouseMove(const juce::MouseEvent&)
{
    setMouseCursor(juce::MouseCursor::NormalCursor);
}

void InspectorPanel::mouseExit(const juce::MouseEvent&)
{
    setMouseCursor(juce::MouseCursor::NormalCursor);
}

void InspectorPanel::mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    const auto layout = computeLayout();
    const float maxScroll = maxScrollFor(layout);
    scroll = juce::jlimit(0.0f, maxScroll, scroll - wheel.deltaY * 180.0f);
    repaint();
}
} // namespace tandem
