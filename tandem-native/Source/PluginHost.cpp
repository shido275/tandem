#include "PluginHost.h"

namespace tandem
{
PluginHost::PluginHost()
{
    juce::addDefaultFormatsToManager(formatManager);
    status = "Plug-in scan has not run.";
}

PluginHost::~PluginHost()
{
    if (scanner != nullptr)
    {
        scanner->signalThreadShouldExit();
        scanner->stopThread(3000);
    }
}

void PluginHost::startScan()
{
    if (scanning.exchange(true))
        return;

    {
        const juce::ScopedLock lock(listLock);
        status = "Scanning plug-ins...";
    }

    if (scanner != nullptr && scanner->isThreadRunning())
        scanner->stopThread(3000);

    scanner = std::make_unique<Scanner>(*this);
    scanner->startThread();
}

juce::String PluginHost::getStatus() const
{
    const juce::ScopedLock lock(listLock);
    return status;
}

juce::Array<juce::PluginDescription> PluginHost::getPlugins() const
{
    const juce::ScopedLock lock(listLock);
    return plugins;
}

void PluginHost::Scanner::run()
{
    juce::KnownPluginList known;
    juce::String scanName;

    for (int index = 0; index < host.formatManager.getNumFormats(); ++index)
    {
        auto* format = host.formatManager.getFormat(index);

        if (format == nullptr)
            continue;

        const auto name = format->getName();

        if (!name.containsIgnoreCase("VST3") && !name.containsIgnoreCase("AudioUnit"))
            continue;

        const auto paths = format->getDefaultLocationsToSearch();

        if (paths.getNumPaths() == 0)
            continue;

        juce::PluginDirectoryScanner directoryScanner(known, *format, paths, true, juce::File(), false);
        juce::String pluginBeingScanned;

        while (!threadShouldExit()
               && directoryScanner.scanNextFile(true, pluginBeingScanned))
        {
            const juce::ScopedLock lock(host.listLock);
            host.status = "Scanning " + pluginBeingScanned + "...";
        }
    }

    const auto types = known.getTypes();

    {
        const juce::ScopedLock lock(host.listLock);
        host.plugins = types;
        host.status = types.isEmpty() ? "No VST3 or AU plug-ins were found."
                                      : juce::String(types.size()) + " plug-ins found.";
    }

    host.scanning.store(false);
}

bool PluginHost::loadPlugin(Track& track,
                            const juce::PluginDescription& description,
                            double sampleRate,
                            int blockSize,
                            juce::String& error)
{
    juce::AudioPluginFormat* format = nullptr;

    for (int index = 0; index < formatManager.getNumFormats(); ++index)
        if (formatManager.getFormat(index)->getName() == description.pluginFormatName)
            format = formatManager.getFormat(index);

    if (format == nullptr)
    {
        error = "The plug-in format is not available.";
        return false;
    }

    auto instance = formatManager.createPluginInstance(description, sampleRate, blockSize, error);

    if (instance == nullptr)
    {
        error = error.isNotEmpty() ? error : "The plug-in could not be loaded.";
        return false;
    }

    instance->enableAllBuses();
    instance->setRateAndBufferSizeDetails(sampleRate, blockSize);
    instance->prepareToPlay(sampleRate, blockSize);

    unloadPlugin(track);
    track.plugin = std::move(instance);
    track.pluginPath = description.fileOrIdentifier;
    return true;
}

void PluginHost::unloadPlugin(Track& track)
{
    if (track.plugin != nullptr)
    {
        track.plugin->releaseResources();
        track.plugin.reset();
    }

    track.pluginPath.clear();
}
} // namespace tandem
