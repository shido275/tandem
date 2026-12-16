#pragma once

#include <JuceHeader.h>

namespace tandem
{
class ClapPluginFormat final : public juce::AudioPluginFormat
{
public:
    ClapPluginFormat() = default;
    ~ClapPluginFormat() override = default;

    juce::String getName() const override { return "CLAP"; }

    void findAllTypesForFile(juce::OwnedArray<juce::PluginDescription>& results,
                             const juce::String& fileOrIdentifier) override;

    bool fileMightContainThisPluginType(const juce::String& fileOrIdentifier) override;
    juce::String getNameOfPluginFromIdentifier(const juce::String& fileOrIdentifier) override;
    bool pluginNeedsRescanning(const juce::PluginDescription& description) override;
    bool doesPluginStillExist(const juce::PluginDescription& description) override;
    bool canScanForPlugins() const override { return true; }
    bool isTrivialToScan() const override { return false; }

    juce::StringArray searchPathsForPlugins(const juce::FileSearchPath& directoriesToSearch,
                                            bool recursive,
                                            bool allowPluginsWhichRequireAsynchronousInstantiation) override;

    juce::FileSearchPath getDefaultLocationsToSearch() override;

    bool requiresUnblockedMessageThreadDuringCreation(const juce::PluginDescription&) const override
    {
        return false;
    }

protected:
    void createPluginInstance(const juce::PluginDescription& description,
                              double initialSampleRate,
                              int initialBufferSize,
                              PluginCreationCallback callback) override;
};
} // namespace tandem
