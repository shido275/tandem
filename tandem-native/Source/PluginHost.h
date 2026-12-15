#pragma once

#include <JuceHeader.h>
#include "Model.h"

namespace tandem
{
class PluginHost
{
public:
    PluginHost();
    ~PluginHost();

    void startScan();
    bool isScanning() const { return scanning.load(); }
    juce::String getStatus() const;

    juce::Array<juce::PluginDescription> getPlugins() const;

    bool loadPlugin(Track& track,
                    const juce::PluginDescription& description,
                    double sampleRate,
                    int blockSize,
                    juce::String& error);
    void unloadPlugin(Track& track);

    juce::AudioPluginFormatManager& getFormatManager() { return formatManager; }

private:
    class Scanner final : public juce::Thread
    {
    public:
        explicit Scanner(PluginHost& owner) : juce::Thread("Tandem plug-in scan"), host(owner) {}
        void run() override;

    private:
        PluginHost& host;
    };

    friend class Scanner;

    juce::AudioPluginFormatManager formatManager;
    mutable juce::CriticalSection listLock;
    juce::Array<juce::PluginDescription> plugins;
    juce::String status;
    std::atomic<bool> scanning { false };
    std::unique_ptr<Scanner> scanner;
};
} // namespace tandem
