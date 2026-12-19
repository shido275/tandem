#include "PluginHost.h"
#include "AraPluginInstance.h"
#include "ClapPluginFormat.h"
#include <cstdlib>

namespace tandem
{
namespace
{
bool formatNameIsSupported(const juce::String& name)
{
    return name.containsIgnoreCase("VST3") || name.containsIgnoreCase("AudioUnit")
           || name.containsIgnoreCase("CLAP");
}

juce::String normalisePluginName(const juce::String& name)
{
    juce::String result;

    for (auto character : name.toLowerCase())
        if (juce::CharacterFunctions::isLetterOrDigit(character))
            result << character;

    return result;
}

juce::Array<juce::File> findAaxPluginBundles()
{
    juce::Array<juce::File> roots;

   #if JUCE_MAC
    roots.add(juce::File("/Library/Application Support/Avid/Audio/Plug-Ins"));
    roots.add(juce::File::getSpecialLocation(juce::File::userHomeDirectory)
                  .getChildFile("Library/Application Support/Avid/Audio/Plug-Ins"));
   #elif JUCE_WINDOWS
    roots.add(juce::File("C:\\Program Files\\Common Files\\Avid\\Audio\\Plug-Ins"));
    roots.add(juce::File("C:\\Program Files (x86)\\Common Files\\Avid\\Audio\\Plug-Ins"));
   #endif

    if (const char* customPaths = std::getenv("TANDEM_AAX_PATH"))
    {
   #if JUCE_WINDOWS
        const juce::String separators(";");
   #else
        const juce::String separators(":");
   #endif
        juce::StringArray entries;
        entries.addTokens(juce::String::fromUTF8(customPaths), separators, "\"");
        entries.removeEmptyStrings();

        for (const auto& entry : entries)
            roots.add(juce::File(entry));
    }

    juce::Array<juce::File> bundles;

    for (const auto& root : roots)
    {
        if (!root.isDirectory())
            continue;

        for (const auto& child : root.findChildFiles(juce::File::findFilesAndDirectories, false))
            if (child.getFileName().endsWithIgnoreCase(".aaxplugin"))
                bundles.addIfNotAlreadyThere(child);
    }

    return bundles;
}

juce::Array<PluginHost::AaxCompanion> matchAaxCompanions(
    const juce::Array<juce::PluginDescription>& types)
{
    juce::Array<PluginHost::AaxCompanion> companions;
    juce::StringArray normalised;
    normalised.ensureStorageAllocated(types.size());

    for (const auto& type : types)
        normalised.add(normalisePluginName(type.name));

    for (const auto& bundle : findAaxPluginBundles())
    {
        const auto aaxName = bundle.getFileNameWithoutExtension();
        const auto wanted = normalisePluginName(aaxName);

        if (wanted.isEmpty())
            continue;

        int bestIndex = -1;
        int bestScore = 0;

        for (int index = 0; index < types.size(); ++index)
        {
            const auto& candidate = normalised.getReference(index);

            if (candidate.isEmpty())
                continue;

            int score = 0;

            if (candidate == wanted)
                score = 1000;
            else if (candidate.contains(wanted) || wanted.contains(candidate))
                score = 500 - std::abs(candidate.length() - wanted.length());

            if (score > bestScore)
            {
                bestScore = score;
                bestIndex = index;
            }
        }

        if (bestIndex >= 0)
            companions.add({ aaxName, types.getReference(bestIndex) });
    }

    return companions;
}

void configureLayout(juce::AudioPluginInstance& instance, bool forInstrument)
{
    // Keep only the main bus so a track always deals with a stereo pair.
    {
        auto layout = instance.getBusesLayout();
        bool changed = false;

        for (int index = 1; index < layout.inputBuses.size(); ++index)
        {
            if (!layout.inputBuses.getReference(index).isDisabled())
            {
                layout.inputBuses.getReference(index) = juce::AudioChannelSet::disabled();
                changed = true;
            }
        }

        for (int index = 1; index < layout.outputBuses.size(); ++index)
        {
            if (!layout.outputBuses.getReference(index).isDisabled())
            {
                layout.outputBuses.getReference(index) = juce::AudioChannelSet::disabled();
                changed = true;
            }
        }

        if (changed)
            instance.setBusesLayout(layout);
    }

    auto target = instance.getBusesLayout();
    bool changed = false;

    if (instance.getBusCount(false) > 0
        && target.outputBuses.getReference(0) != juce::AudioChannelSet::stereo())
    {
        target.outputBuses.getReference(0) = juce::AudioChannelSet::stereo();
        changed = true;
    }

    if (instance.getBusCount(true) > 0)
    {
        if (forInstrument)
        {
            if (!target.inputBuses.getReference(0).isDisabled())
            {
                target.inputBuses.getReference(0) = juce::AudioChannelSet::disabled();
                changed = true;
            }
        }
        else if (target.inputBuses.getReference(0) != juce::AudioChannelSet::stereo())
        {
            target.inputBuses.getReference(0) = juce::AudioChannelSet::stereo();
            changed = true;
        }
    }

    if (changed && !instance.setBusesLayout(target))
    {
        // Some plug-ins only accept a stereo output and reject a disabled input.
        auto fallback = instance.getBusesLayout();

        if (instance.getBusCount(false) > 0
            && fallback.outputBuses.getReference(0) != juce::AudioChannelSet::stereo())
        {
            fallback.outputBuses.getReference(0) = juce::AudioChannelSet::stereo();
            instance.setBusesLayout(fallback);
        }
    }
}
} // namespace

PluginHost::PluginHost()
{
    juce::addDefaultFormatsToManager(formatManager);
    formatManager.addFormat(std::make_unique<ClapPluginFormat>());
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

juce::Array<PluginHost::AaxCompanion> PluginHost::getAaxCompanions() const
{
    const juce::ScopedLock lock(listLock);
    return aaxCompanions;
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

        if (!formatNameIsSupported(format->getName()))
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
    const auto companions = matchAaxCompanions(types);

    {
        const juce::ScopedLock lock(host.listLock);
        host.plugins = types;
        host.aaxCompanions = companions;
        host.status = types.isEmpty() ? "No VST3, AU, CLAP or ARA plug-ins were found."
                                      : juce::String(types.size()) + " plug-ins found.";
    }

    host.scanning.store(false);
}

bool PluginHost::loadPlugin(Track& track,
                            const juce::PluginDescription& description,
                            bool forInstrument,
                            double sampleRate,
                            int blockSize,
                            juce::String& error,
                            bool useAra,
                            double bpm,
                            int beatsPerBar,
                            const juce::String& trackName)
{
    if (forInstrument)
        useAra = false;

    juce::AudioPluginFormat* format = nullptr;

    for (int index = 0; index < formatManager.getNumFormats(); ++index)
        if (formatManager.getFormat(index)->getName() == description.pluginFormatName)
            format = formatManager.getFormat(index);

    if (format == nullptr)
    {
        error = "The plug-in format is not available.";
        return false;
    }

    if (useAra)
    {
        if (!description.hasARAExtension)
        {
            error = "This plug-in does not provide an ARA interface.";
            return false;
        }

        bool hasAudioClip = false;

        for (const auto& clip : track.clips)
            if (clip.isAudio() && clip.audioBuffer != nullptr)
                hasAudioClip = true;

        if (!hasAudioClip)
        {
            error = "An ARA plug-in needs an audio clip on this track. Import or record audio "
                    "first.";
            return false;
        }
    }

    auto created = formatManager.createPluginInstance(description, sampleRate, blockSize, error);

    if (created == nullptr)
    {
        error = error.isNotEmpty() ? error : "The plug-in could not be loaded.";
        return false;
    }

    std::shared_ptr<juce::AudioPluginInstance> instance;

    if (useAra)
    {
        instance = AraPluginInstance::create(std::move(created),
                                             trackName.isNotEmpty() ? trackName : track.name,
                                             track.clips, bpm, beatsPerBar, sampleRate, blockSize,
                                             error);

        if (instance == nullptr)
            return false;
    }
    else
    {
        instance = std::move(created);
    }

    configureLayout(*instance, forInstrument);
    instance->setRateAndBufferSizeDetails(sampleRate, blockSize);
    instance->prepareToPlay(sampleRate, blockSize);

    unloadPlugin(track, forInstrument);

    if (forInstrument)
    {
        track.instrumentPlugin = std::move(instance);
        track.instrumentPluginPath = description.fileOrIdentifier;
        track.instrumentPluginIdentifier = description.createIdentifierString();
        track.instrumentPluginName = description.name;
        track.instrumentPluginAra = useAra;
    }
    else
    {
        track.plugin = std::move(instance);
        track.pluginPath = description.fileOrIdentifier;
        track.pluginIdentifier = description.createIdentifierString();
        track.pluginName = description.name;
        track.pluginAra = useAra;
    }

    return true;
}

void PluginHost::unloadPlugin(Track& track, bool forInstrument)
{
    auto& instance = forInstrument ? track.instrumentPlugin : track.plugin;

    if (instance != nullptr)
    {
        instance->releaseResources();
        instance.reset();
    }

    if (forInstrument)
    {
        track.instrumentPluginPath.clear();
        track.instrumentPluginIdentifier.clear();
        track.instrumentPluginName.clear();
        track.instrumentPluginState.clear();
        track.instrumentPluginAra = false;
    }
    else
    {
        track.pluginPath.clear();
        track.pluginIdentifier.clear();
        track.pluginName.clear();
        track.pluginState.clear();
        track.pluginAra = false;
    }
}

void PluginHost::unloadAll(Track& track)
{
    unloadPlugin(track, true);
    unloadPlugin(track, false);
}

void PluginHost::refreshAraInstances(Project& project, double sampleRate, int blockSize)
{
    const double bpm = project.bpm.load();
    const int beatsPerBar = project.beatsPerBar.load();

    for (auto& track : project.tracks)
    {
        if (track == nullptr)
            continue;

        auto refresh = [&](const std::shared_ptr<juce::AudioPluginInstance>& instance)
        {
            if (auto* ara = dynamic_cast<AraPluginInstance*>(instance.get()))
                ara->updateForProject(track->clips, bpm, beatsPerBar, sampleRate, blockSize);
        };

        refresh(track->instrumentPlugin);
        refresh(track->plugin);
    }
}

juce::String PluginHost::captureState(juce::AudioPluginInstance& instance)
{
    juce::MemoryBlock block;
    instance.getStateInformation(block);
    return block.getSize() > 0 ? juce::Base64::toBase64(block.getData(), block.getSize())
                               : juce::String();
}

bool PluginHost::restoreState(juce::AudioPluginInstance& instance, const juce::String& state)
{
    if (state.isEmpty())
        return false;

    juce::MemoryOutputStream decoded;

    if (!juce::Base64::convertFromBase64(decoded, state) || decoded.getDataSize() == 0)
        return false;

    instance.setStateInformation(decoded.getData(), static_cast<int>(decoded.getDataSize()));
    return true;
}
} // namespace tandem
