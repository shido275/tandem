#pragma once

#include <JuceHeader.h>
#include "Model.h"

namespace tandem
{
namespace ProjectIO
{
juce::var toVar(const Project& project);
juce::String toJson(const Project& project);

// Replaces the project contents from a JSON snapshot. The caller must rebuild
// any component that holds a Track reference after this call.
bool applyJson(Project& project, const juce::String& json, juce::String& error);

bool save(Project& project, const juce::File& file, juce::String& error);
bool load(Project& project, const juce::File& file, juce::String& error);

std::shared_ptr<juce::AudioBuffer<float>> decodeAudioFile(const juce::File& file,
                                                          double* sampleRate = nullptr);

juce::File recordingsFolder();
juce::File defaultProjectFile();
} // namespace ProjectIO
} // namespace tandem
