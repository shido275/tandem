#include "PianoRollComponent.h"
#include "Theme.h"
#include "UiKit.h"

namespace tandem
{
namespace
{
juce::Font mono(float height, bool bold = false)
{
    return juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), height,
                                        bold ? juce::Font::bold : juce::Font::plain));
}

const char* noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

juce::String noteName(int pitch)
{
    return juce::String(noteNames[pitch % 12]) + juce::String(pitch / 12 - 1);
}

bool isBlackKey(int pitch)
{
    const int index = pitch % 12;
    return index == 1 || index == 3 || index == 6 || index == 8 || index == 10;
}
} // namespace

PianoRollComponent::PianoRollComponent(Project& projectToUse) : project(projectToUse)
{
    setWantsKeyboardFocus(true);

    gridBox.addItem("1/4", 1);
    gridBox.addItem("1/8", 2);
    gridBox.addItem("1/16", 3);
    gridBox.setSelectedItemIndex(2, juce::dontSendNotification);
    addAndMakeVisible(gridBox);

    velocityLabel.setText("VELOCITY", juce::dontSendNotification);
    velocityLabel.setFont(mono(8.0f));
    velocityLabel.setColour(juce::Label::textColourId, Colour::muted);
    addAndMakeVisible(velocityLabel);

    velocity.setSliderStyle(juce::Slider::LinearHorizontal);
    velocity.setTextBoxStyle(juce::Slider::TextBoxRight, false, 44, 18);
    velocity.setRange(1.0, 127.0, 1.0);
    velocity.setValue(100.0, juce::dontSendNotification);
    velocity.onValueChange = [this]
    {
        auto* clip = getClip();

        if (clip == nullptr || selectedNote < 0
            || selectedNote >= static_cast<int>(clip->notes.size()))
            return;

        beginEdit();
        {
            const juce::SpinLock::ScopedLockType lock(project.structureLock);
            clip->notes[static_cast<size_t>(selectedNote)].velocity =
                static_cast<float>(velocity.getValue());
        }
        notifyChange();
    };
    addAndMakeVisible(velocity);
}

Clip* PianoRollComponent::getClip() const
{
    if (track == nullptr || clipIndex < 0
        || clipIndex >= static_cast<int>(track->clips.size()))
        return nullptr;

    return &track->clips[static_cast<size_t>(clipIndex)];
}

void PianoRollComponent::setClip(Track* trackToUse, int clipIndexToUse)
{
    track = trackToUse;
    clipIndex = clipIndexToUse;
    selectedNote = -1;

    if (auto* clip = getClip())
    {
        int highest = 0;
        int lowest = 127;

        for (const auto& note : clip->notes)
        {
            highest = juce::jmax(highest, note.pitch);
            lowest = juce::jmin(lowest, note.pitch);
        }

        if (clip->notes.empty())
        {
            highest = 74;
            lowest = 50;
        }

        topPitch = juce::jmin(108, highest + 2);
        topPitch = juce::jmax(topPitch, lowest + visibleRows() - 1);
        topPitch = juce::jmin(108, juce::jmax(24 + visibleRows(), topPitch));
    }

    velocity.setValue(100.0, juce::dontSendNotification);
    repaint();
}

void PianoRollComponent::refresh()
{
    auto* clip = getClip();

    if (clip == nullptr || selectedNote >= static_cast<int>(clip->notes.size()))
        selectedNote = -1;

    repaint();
}

int PianoRollComponent::visibleRows() const
{
    return juce::jmax(12, (getHeight() - toolbarHeight) / rowHeight);
}

double PianoRollComponent::snapUnit() const
{
    const int index = gridBox.getSelectedItemIndex();
    return index == 0 ? 1.0 : index == 1 ? 0.5 : 0.25;
}

double PianoRollComponent::beatForX(double x) const
{
    auto* clip = getClip();
    const double width = juce::jmax(1.0, static_cast<double>(getWidth() - keyboardWidth - 12));
    const double length = clip != nullptr ? clip->length : 8.0;
    return juce::jlimit(0.0, length, (x - keyboardWidth - 6) / width * length);
}

double PianoRollComponent::xForBeat(double beat) const
{
    auto* clip = getClip();
    const double width = juce::jmax(1.0, static_cast<double>(getWidth() - keyboardWidth - 12));
    const double length = clip != nullptr ? juce::jmax(0.01, clip->length) : 8.0;
    return keyboardWidth + 6 + beat / length * width;
}

int PianoRollComponent::pitchForY(double y) const
{
    return juce::jlimit(0, 127, topPitch - static_cast<int>((y - toolbarHeight) / rowHeight));
}

int PianoRollComponent::yForPitch(int pitch) const
{
    return toolbarHeight + (topPitch - pitch) * rowHeight;
}

void PianoRollComponent::paint(juce::Graphics& g)
{
    g.fillAll(Colour::bg);

    g.setColour(juce::Colour(0xff101419));
    g.fillRect(0, 0, getWidth(), toolbarHeight);
    g.setColour(juce::Colour(0xff20262e));
    g.fillRect(0, toolbarHeight - 1, getWidth(), 1);

    auto* clip = getClip();

    if (clip == nullptr || track == nullptr)
    {
        auto area = getLocalBounds().withTrimmedTop(toolbarHeight);
        juce::Rectangle<float> tile(static_cast<float>(area.getCentreX()) - 20.0f,
                                    static_cast<float>(area.getCentreY()) - 56.0f, 40.0f, 40.0f);
        g.setColour(juce::Colour(0xff13181e));
        g.fillRoundedRectangle(tile, 9.0f);
        g.setColour(juce::Colour(0xff2b333d));
        g.drawRoundedRectangle(tile, 9.0f, 1.0f);
        ui::drawIcon(g, ui::Icon::piano, tile.reduced(11.0f), juce::Colour(0xff6f7b87), 1.2f);
        g.setColour(juce::Colour(0xffe4eaef));
        g.setFont(ui::sans(16.0f, true));
        g.drawText("Nothing in the editor", area.getX(), area.getCentreY() + 2, area.getWidth(), 22,
                   juce::Justification::centred, false);
        g.setColour(juce::Colour(0xff6d7884));
        g.setFont(ui::sans(10.0f));
        g.drawText("Double-click any MIDI clip in the arrangement to open its piano roll.",
                   area.getX(), area.getCentreY() + 26, area.getWidth(), 18,
                   juce::Justification::centred, false);
        g.setColour(juce::Colour(0xff56626e));
        g.setFont(ui::mono(6.0f));
        g.drawText("DOUBLE-CLICK  add notes   ·   DRAG  move notes   ·   DEL  remove",
                   area.getX(), area.getCentreY() + 52, area.getWidth(), 14,
                   juce::Justification::centred, false);
        return;
    }

    ui::drawIcon(g, ui::Icon::piano, juce::Rectangle<float>(12.0f, 13.0f, 14.0f, 14.0f),
                 Colour::accent.withAlpha(0.8f), 1.2f);
    g.setColour(juce::Colour(0xff929da8));
    g.setFont(ui::mono(7.0f));
    g.drawText("PIANO ROLL", 32, 11, 74, 18, juce::Justification::centredLeft, false);

    g.setColour(juce::Colour(0xff505c68));
    g.setFont(ui::mono(5.5f));
    g.drawText(juce::String(clip->notes.size()) + " NOTES", 104, 11, 66, 18,
               juce::Justification::centredLeft, false);

    juce::Rectangle<float> nameField(176.0f, 9.0f, 160.0f, 23.0f);
    g.setColour(juce::Colour(0xff0b0e12));
    g.fillRoundedRectangle(nameField, 4.0f);
    g.setColour(juce::Colour(0xff2a323c));
    g.drawRoundedRectangle(nameField, 4.0f, 1.0f);
    g.setColour(juce::Colour(0xffcbd4dc));
    g.setFont(ui::sans(9.5f));
    g.drawText(clip->name, nameField.reduced(7.0f, 0.0f), juce::Justification::centredLeft, true);

    g.setColour(juce::Colour(0xff4d5965));
    g.setFont(ui::sans(8.5f));
    g.drawText("Double-click the grid to add a note", 350, 11, 260, 18,
               juce::Justification::centredLeft, true);

    const int rows = visibleRows();

    // Keyboard and rows.
    for (int row = 0; row < rows; ++row)
    {
        const int pitch = topPitch - row;
        const int y = toolbarHeight + row * rowHeight;
        const bool black = isBlackKey(pitch);

        if (black)
            g.setColour(Colour::panel.darker(0.3f));
        else
            g.setColour(juce::Colour(0xffcfd7df));

        g.fillRect(0, y, keyboardWidth - 14, rowHeight);
        g.setColour(black ? juce::Colour(0xff14191f) : juce::Colour(0xffdde3e9));
        g.fillRect(keyboardWidth - 14, y, 14, rowHeight);
        g.setColour(black ? Colour::bg.brighter(0.08f) : Colour::panelHigh);
        g.fillRect(keyboardWidth, y, getWidth() - keyboardWidth, rowHeight);

        if (black)
        {
            g.setColour(juce::Colours::black.withAlpha(0.16f));
            g.fillRect(keyboardWidth, y, getWidth() - keyboardWidth, rowHeight);
            g.setColour(juce::Colour(0xff1a2028));
            g.fillRect(0, y, keyboardWidth - 14, rowHeight);
        }

        g.setColour(Colour::lineSoft);
        g.fillRect(0, y + rowHeight - 1, keyboardWidth, 1);
        g.fillRect(keyboardWidth, y + rowHeight - 1, getWidth() - keyboardWidth, 1);

        if (pitch % 12 == 0)
        {
            g.setColour(black ? Colour::muted : juce::Colour(0xff3b4652));
            g.setFont(mono(7.0f));
            g.drawText(noteName(pitch), 4, y, keyboardWidth - 18, rowHeight,
                       juce::Justification::centredLeft);
        }
    }

    // Beat grid.
    const double length = juce::jmax(0.01, clip->length);
    const double step = project.beatsPerBar.load() == 4 ? 1.0 : 1.0;

    for (double beat = 0.0; beat <= length + 0.001; beat += step)
    {
        const float x = static_cast<float>(xForBeat(beat));
        const bool barLine = std::fmod(beat, static_cast<double>(project.beatsPerBar.load())) < 0.001;
        g.setColour(barLine ? Colour::line : Colour::lineSoft);
        g.fillRect(x, static_cast<float>(toolbarHeight), 1.0f,
                   static_cast<float>(getHeight() - toolbarHeight));

        if (barLine)
        {
            g.setColour(Colour::dim);
            g.setFont(mono(7.5f));
            g.drawText(juce::String(static_cast<int>(beat / project.beatsPerBar.load()) + 1),
                       static_cast<int>(x) + 3, static_cast<int>(toolbarHeight) + 2, 20, 10,
                       juce::Justification::centredLeft, false);
        }
    }

    // Clip end.
    g.setColour(Colour::line);
    g.fillRect(static_cast<float>(xForBeat(length)) - 1.0f, static_cast<float>(toolbarHeight), 1.0f,
               static_cast<float>(getHeight() - toolbarHeight));

    // Notes.
    for (int index = 0; index < static_cast<int>(clip->notes.size()); ++index)
    {
        const auto& note = clip->notes[static_cast<size_t>(index)];
        const int y = yForPitch(note.pitch);

        if (y < toolbarHeight || y > getHeight())
            continue;

        const float x = static_cast<float>(xForBeat(note.start));
        const float right = static_cast<float>(xForBeat(note.start + note.length));
        juce::Rectangle<float> area(x, static_cast<float>(y) + 1.0f, juce::jmax(3.0f, right - x),
                                    static_cast<float>(rowHeight) - 2.0f);

        const bool selected = index == selectedNote;
        g.setColour(track->colour.withAlpha(selected ? 0.95f : 0.55f + note.velocity / 260.0f));
        g.fillRoundedRectangle(area, 2.0f);
        g.setColour(selected ? juce::Colours::white : track->colour.withAlpha(0.9f));
        g.drawRoundedRectangle(area, 2.0f, selected ? 1.5f : 1.0f);

        if (area.getWidth() > 34.0f)
        {
            g.setColour(juce::Colours::white.withAlpha(0.75f));
            g.setFont(mono(7.0f));
            g.drawText(noteName(note.pitch), area.toNearestInt().reduced(4, 0),
                       juce::Justification::centredLeft, false);
        }
    }
}

void PianoRollComponent::resized()
{
    gridBox.setBounds(getWidth() - 96, 9, 84, 22);
    velocity.setBounds(getWidth() - 240, 9, 136, 22);
    velocityLabel.setBounds(getWidth() - 306, 12, 62, 16);
}

void PianoRollComponent::beginEdit()
{
    if (onBeforeEdit)
        onBeforeEdit();
}

void PianoRollComponent::notifyChange()
{
    if (onChanged)
        onChanged();

    repaint();
}

int PianoRollComponent::noteAt(int x, int y) const
{
    auto* clip = getClip();

    if (clip == nullptr || y < toolbarHeight)
        return -1;

    for (int index = static_cast<int>(clip->notes.size()) - 1; index >= 0; --index)
    {
        const auto& note = clip->notes[static_cast<size_t>(index)];
        const int noteY = yForPitch(note.pitch);
        const float left = static_cast<float>(xForBeat(note.start));
        const float right = static_cast<float>(xForBeat(note.start + note.length));

        if (y >= noteY && y < noteY + rowHeight && x >= left && x <= right)
            return index;
    }

    return -1;
}

void PianoRollComponent::mouseDown(const juce::MouseEvent& event)
{
    auto* clip = getClip();

    if (clip == nullptr || event.y < toolbarHeight)
        return;

    grabKeyboardFocus();

    const int hit = noteAt(event.x, event.y);

    if (event.mods.isPopupMenu())
    {
        if (hit >= 0)
        {
            beginEdit();
            {
                const juce::SpinLock::ScopedLockType lock(project.structureLock);
                clip->notes.erase(clip->notes.begin() + hit);
                selectedNote = -1;
            }
            notifyChange();
        }

        return;
    }

    selectedNote = hit;

    if (hit >= 0)
    {
        const auto& note = clip->notes[static_cast<size_t>(hit)];
        const float right = static_cast<float>(xForBeat(note.start + note.length));
        dragMode = std::abs(event.x - right) < 7.0f ? 2 : 1;
        dragAnchorBeat = beatForX(static_cast<double>(event.x));
        dragAnchorPitch = pitchForY(static_cast<double>(event.y));
        dragOriginal = note;
        velocity.setValue(note.velocity, juce::dontSendNotification);
        beginEdit();
    }
    else
    {
        beginEdit();
        const double rawBeat = beatForX(static_cast<double>(event.x));
        {
            const juce::SpinLock::ScopedLockType lock(project.structureLock);
            const double start = juce::jmax(0.0, std::floor(rawBeat / snapUnit()) * snapUnit());
            const int pitch = pitchForY(static_cast<double>(event.y));
            const double length = juce::jmin(snapUnit(), clip->length - start);
            clip->notes.push_back({ pitch, start, juce::jmax(0.05, length), 100.0f });
            selectedNote = static_cast<int>(clip->notes.size()) - 1;
            dragOriginal = clip->notes[static_cast<size_t>(selectedNote)];
        }
        dragMode = 2;
        dragAnchorBeat = rawBeat;
        velocity.setValue(100.0, juce::dontSendNotification);
    }

    notifyChange();
}

void PianoRollComponent::mouseDrag(const juce::MouseEvent& event)
{
    auto* clip = getClip();

    if (clip == nullptr || selectedNote < 0
        || selectedNote >= static_cast<int>(clip->notes.size()))
        return;

    const double beat = beatForX(static_cast<double>(event.x));
    const int pitch = pitchForY(static_cast<double>(event.y));

    {
        const juce::SpinLock::ScopedLockType lock(project.structureLock);
        auto& note = clip->notes[static_cast<size_t>(selectedNote)];

        if (dragMode == 1)
        {
            const double deltaBeat = beat - dragAnchorBeat;
            const int deltaPitch = pitch - dragAnchorPitch;
            note.start = juce::jlimit(0.0, clip->length - 0.05,
                                      std::round((dragOriginal.start + deltaBeat) / snapUnit())
                                          * snapUnit());
            note.pitch = juce::jlimit(0, 127, dragOriginal.pitch + deltaPitch);
        }
        else
        {
            note.length = juce::jlimit(0.05, clip->length - note.start,
                                       std::round((beat - note.start) / snapUnit()) * snapUnit());
        }
    }

    notifyChange();
}

void PianoRollComponent::mouseUp(const juce::MouseEvent&)
{
    dragMode = 0;
}

void PianoRollComponent::mouseWheelMove(const juce::MouseEvent&,
                                        const juce::MouseWheelDetails& wheel)
{
    if (std::abs(wheel.deltaY) < 0.001f)
        return;

    topPitch = juce::jlimit(24 + visibleRows(), 112,
                            topPitch + (wheel.deltaY > 0.0f ? 3 : -3));
    repaint();
}

bool PianoRollComponent::keyPressed(const juce::KeyPress& key)
{
    auto* clip = getClip();

    if (clip == nullptr)
        return false;

    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
    {
        if (selectedNote >= 0 && selectedNote < static_cast<int>(clip->notes.size()))
        {
            beginEdit();
            {
                const juce::SpinLock::ScopedLockType lock(project.structureLock);
                clip->notes.erase(clip->notes.begin() + selectedNote);
                selectedNote = -1;
            }
            notifyChange();
            return true;
        }
    }

    if (key == juce::KeyPress::upKey || key == juce::KeyPress::downKey)
    {
        const int direction = key == juce::KeyPress::upKey ? 1 : -1;

        if (selectedNote >= 0 && selectedNote < static_cast<int>(clip->notes.size()))
        {
            beginEdit();
            {
                const juce::SpinLock::ScopedLockType lock(project.structureLock);
                auto& note = clip->notes[static_cast<size_t>(selectedNote)];
                note.pitch = juce::jlimit(0, 127, note.pitch + direction);
            }
            notifyChange();
            return true;
        }
    }

    return false;
}
} // namespace tandem
