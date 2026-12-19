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

    /** An installed AAX plug-in that has a matching VST3, AU or CLAP version.

        AAX itself can only run inside Avid hosts, so Tandem offers the installed
        compatible version of the same plug-in instead.
    */
    struct AaxCompanion
    {
        juce::String aaxName;
        juce::PluginDescription description;
    };

    juce::Array<AaxCompanion> getAaxCompanions() const;

    bool loadPlugin(Track& track,
                    const juce::PluginDescription& description,
                    bool forInstrument,
                    double sampleRate,
                    int blockSize,
                    juce::String& error,
                    bool useAra = false,
                    double bpm = 120.0,
                    int beatsPerBar = 4,
                    const juce::String& trackName = {});
    void unloadPlugin(Track& track, bool forInstrument);
    void unloadAll(Track& track);

    /** Rebuilds ARA documents when clips, tempo or meter changed. */
    void refreshAraInstances(Project& project, double sampleRate, int blockSize);

    static juce::String captureState(juce::AudioPluginInstance& instance);
    static bool restoreState(juce::AudioPluginInstance& instance, const juce::String& state);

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
    juce::Array<AaxCompanion> aaxCompanions;
    juce::String status;
    std::atomic<bool> scanning { false };
    std::unique_ptr<Scanner> scanner;
};
} // namespace tandem
