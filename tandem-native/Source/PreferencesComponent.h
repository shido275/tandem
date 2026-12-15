#pragma once

#include <JuceHeader.h>
#include "AudioEngine.h"

namespace tandem
{
class PreferencesComponent final : public juce::Component
{
public:
    PreferencesComponent(AudioEngine& engine, Project& project);
    ~PreferencesComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void selectPage(int index);

    AudioEngine& engine;
    Project& project;

    juce::Label heading;
    juce::Label subheading;
    juce::OwnedArray<juce::TextButton> pageButtons;
    juce::OwnedArray<juce::Component> pages;
    int currentPage = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PreferencesComponent)
};
} // namespace tandem
