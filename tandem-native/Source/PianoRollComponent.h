#pragma once

#include <JuceHeader.h>
#include "Model.h"

namespace tandem
{
class PianoRollComponent final : public juce::Component
{
public:
    explicit PianoRollComponent(Project& project);

    void setClip(Track* track, int clipIndex);
    void refresh();

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;
    void mouseWheelMove(const juce::MouseEvent& event,
                        const juce::MouseWheelDetails& wheel) override;
    bool keyPressed(const juce::KeyPress& key) override;

    std::function<void()> onBeforeEdit;
    std::function<void()> onChanged;

private:
    Project& project;
    Track* track = nullptr;
    int clipIndex = -1;
    int selectedNote = -1;
    int topPitch = 84;
    int dragMode = 0; // 1 = move, 2 = resize
    double dragAnchorBeat = 0.0;
    int dragAnchorPitch = 0;
    Note dragOriginal;

    juce::ComboBox gridBox;
    juce::Slider velocity;
    juce::Label velocityLabel;

    static constexpr int toolbarHeight = 40;
    static constexpr int keyboardWidth = 60;
    static constexpr int rowHeight = 18;

    Clip* getClip() const;
    int visibleRows() const;
    double snapUnit() const;
    double beatForX(double x) const;
    double xForBeat(double beat) const;
    int pitchForY(double y) const;
    int yForPitch(int pitch) const;
    int noteAt(int x, int y) const;
    void beginEdit();
    void notifyChange();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PianoRollComponent)
};
} // namespace tandem
