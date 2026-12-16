#pragma once

#include <JuceHeader.h>
#include "Model.h"

namespace tandem
{
namespace ProjectImport
{
// Import project files from other DAWs. Tandem's own JSON format is handled by
// ProjectIO, not here.
bool isSupported(const juce::File& file);
bool load(Project& project, const juce::File& file, juce::String& error);

// File chooser pattern for every project file Tandem can open.
juce::String fileChooserPattern();
} // namespace ProjectImport
} // namespace tandem
