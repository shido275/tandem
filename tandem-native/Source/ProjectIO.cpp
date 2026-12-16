#include "ProjectIO.h"
#include "ProjectImport.h"
#include "PluginHost.h"

namespace tandem
{
namespace ProjectIO
{
namespace
{
juce::var pointToVar(const AutomationPoint& point)
{
    auto* object = new juce::DynamicObject();
    object->setProperty("beat", point.beat);
    object->setProperty("value", point.value);
    return juce::var(object);
}

void readPoints(const juce::var& value, std::vector<AutomationPoint>& points)
{
    points.clear();

    if (auto* array = value.getArray())
        for (const auto& item : *array)
            if (auto* object = item.getDynamicObject())
                points.push_back({ static_cast<double>(object->getProperty("beat")),
                                   static_cast<float>(object->getProperty("value")) });

    std::sort(points.begin(), points.end(),
              [](const AutomationPoint& a, const AutomationPoint& b) { return a.beat < b.beat; });
}

juce::var notesToVar(const std::vector<Note>& notes)
{
    juce::Array<juce::var> array;

    for (const auto& note : notes)
    {
        auto* object = new juce::DynamicObject();
        object->setProperty("pitch", note.pitch);
        object->setProperty("start", note.start);
        object->setProperty("length", note.length);
        object->setProperty("velocity", note.velocity);
        array.add(juce::var(object));
    }

    return array;
}

void readNotes(const juce::var& value, std::vector<Note>& notes)
{
    notes.clear();

    if (auto* array = value.getArray())
        for (const auto& item : *array)
            if (auto* object = item.getDynamicObject())
                notes.push_back({ static_cast<int>(object->getProperty("pitch")),
                                  static_cast<double>(object->getProperty("start")),
                                  static_cast<double>(object->getProperty("length")),
                                  static_cast<float>(object->getProperty("velocity")) });
}

juce::var modRackToVar(const ModRack& rack)
{
    auto* object = new juce::DynamicObject();
    object->setProperty("bypass", rack.bypass);

    juce::Array<juce::var> devices;

    for (const auto& device : rack.devices)
    {
        auto* item = new juce::DynamicObject();
        item->setProperty("name", device.name);
        item->setProperty("type", static_cast<int>(device.type));
        item->setProperty("enabled", device.enabled);
        item->setProperty("rate", device.rate);
        item->setProperty("depth", device.depth);
        item->setProperty("phase", device.phase);
        item->setProperty("macro", device.macro);
        item->setProperty("steps", device.steps);
        item->setProperty("shape", device.shape);

        juce::Array<juce::var> values;
        for (auto value : device.stepValues)
            values.add(value);
        item->setProperty("stepValues", values);
        devices.add(juce::var(item));
    }

    object->setProperty("devices", devices);

    juce::Array<juce::var> routes;

    for (const auto& route : rack.routes)
    {
        auto* item = new juce::DynamicObject();
        item->setProperty("device", route.device);
        item->setProperty("target", static_cast<int>(route.target));
        item->setProperty("amount", route.amount);
        routes.add(juce::var(item));
    }

    object->setProperty("routes", routes);
    return juce::var(object);
}

juce::var stringMapToVar(const std::map<juce::String, juce::String>& map)
{
    juce::Array<juce::var> array;

    for (const auto& entry : map)
    {
        auto* object = new juce::DynamicObject();
        object->setProperty("key", entry.first);
        object->setProperty("value", entry.second);
        array.add(juce::var(object));
    }

    return array;
}

void readStringMap(const juce::var& value, std::map<juce::String, juce::String>& map)
{
    map.clear();

    if (auto* array = value.getArray())
        for (const auto& item : *array)
            if (auto* object = item.getDynamicObject())
            {
                const auto key = object->getProperty("key").toString();

                if (key.isNotEmpty())
                    map[key] = object->getProperty("value").toString();
            }
}

juce::var extStateToVar(const std::map<juce::String, std::map<juce::String, juce::String>>& extState)
{
    juce::Array<juce::var> array;

    for (const auto& section : extState)
        for (const auto& entry : section.second)
        {
            auto* object = new juce::DynamicObject();
            object->setProperty("section", section.first);
            object->setProperty("key", entry.first);
            object->setProperty("value", entry.second);
            array.add(juce::var(object));
        }

    return array;
}

void readExtState(const juce::var& value,
                  std::map<juce::String, std::map<juce::String, juce::String>>& extState)
{
    extState.clear();

    if (auto* array = value.getArray())
        for (const auto& item : *array)
            if (auto* object = item.getDynamicObject())
            {
                const auto section = object->getProperty("section").toString();
                const auto key = object->getProperty("key").toString();

                if (section.isNotEmpty() && key.isNotEmpty())
                    extState[section][key] = object->getProperty("value").toString();
            }
}

void readModRack(const juce::var& value, ModRack& rack)
{
    rack = ModRack();
    auto* object = value.getDynamicObject();

    if (object == nullptr)
        return;

    rack.bypass = static_cast<bool>(object->getProperty("bypass"));

    if (auto* devices = object->getProperty("devices").getArray())
    {
        for (const auto& item : *devices)
        {
            auto* deviceObject = item.getDynamicObject();

            if (deviceObject == nullptr)
                continue;

            ModDevice device;
            device.name = deviceObject->getProperty("name").toString();
            device.type = static_cast<ModDeviceType>(
                juce::jlimit(0, 4, static_cast<int>(deviceObject->getProperty("type"))));
            device.enabled = static_cast<bool>(deviceObject->getProperty("enabled"));
            device.rate = static_cast<float>(deviceObject->getProperty("rate"));
            device.depth = static_cast<float>(deviceObject->getProperty("depth"));
            device.phase = static_cast<float>(deviceObject->getProperty("phase"));
            device.macro = static_cast<float>(deviceObject->getProperty("macro"));
            device.steps = juce::jlimit(2, 16, static_cast<int>(deviceObject->getProperty("steps")));
            device.shape = deviceObject->getProperty("shape").toString();

            if (device.shape.isEmpty())
                device.shape = "sine";

            if (auto* values = deviceObject->getProperty("stepValues").getArray())
            {
                device.stepValues.clear();

                for (const auto& entry : *values)
                    device.stepValues.push_back(static_cast<float>(entry));
            }

            if (device.stepValues.empty())
                device.stepValues = { 0.8f, 0.2f, -0.4f, 0.5f, -0.8f, 0.1f, 0.6f, -0.2f };

            rack.devices.push_back(std::move(device));
        }
    }

    if (auto* routes = object->getProperty("routes").getArray())
    {
        for (const auto& item : *routes)
        {
            auto* routeObject = item.getDynamicObject();

            if (routeObject == nullptr)
                continue;

            ModRoute route;
            route.device = static_cast<int>(routeObject->getProperty("device"));
            route.target = static_cast<ModTarget>(
                juce::jlimit(0, 3, static_cast<int>(routeObject->getProperty("target"))));
            route.amount = static_cast<float>(routeObject->getProperty("amount"));
            rack.routes.push_back(route);
        }
    }
}

std::shared_ptr<juce::AudioBuffer<float>> loadClipAudio(const juce::String& path)
{
    if (path.isEmpty())
        return {};

    return decodeAudioFile(juce::File(path));
}
} // namespace

juce::var toVar(const Project& project)
{
    const juce::SpinLock::ScopedLockType lock(project.structureLock);

    auto* root = new juce::DynamicObject();
    root->setProperty("name", project.name);
    root->setProperty("bpm", project.bpm.load());
    root->setProperty("beatsPerBar", project.beatsPerBar.load());
    root->setProperty("bars", project.bars.load());
    root->setProperty("metronome", project.metronome.load());
    root->setProperty("metronomeLevel", project.metronomeLevel.load());
    root->setProperty("loopEnabled", project.loopEnabled.load());
    root->setProperty("loopStart", project.loopStart.load());
    root->setProperty("loopEnd", project.loopEnd.load());
    root->setProperty("timeSelStart", project.timeSelStart.load());
    root->setProperty("timeSelEnd", project.timeSelEnd.load());
    root->setProperty("snap", project.snap.load());
    root->setProperty("clickSound", project.clickSound.load());
    root->setProperty("masterGain", project.masterGain.load());
    root->setProperty("artist", project.metadata.artist);
    root->setProperty("album", project.metadata.album);
    root->setProperty("genre", project.metadata.genre);
    root->setProperty("year", project.metadata.year);
    root->setProperty("musicalKey", project.metadata.musicalKey);
    root->setProperty("copyright", project.metadata.copyright);
    root->setProperty("notes", project.metadata.notes);
    root->setProperty("lyrics", project.metadata.lyrics);
    root->setProperty("musicBrainzId", project.metadata.musicBrainzId);
    root->setProperty("musicBrainzType", project.metadata.musicBrainzType);
    root->setProperty("musicBrainzUrl", project.metadata.musicBrainzUrl);

    juce::Array<juce::var> markers;

    for (const auto& marker : project.markers)
    {
        auto* object = new juce::DynamicObject();
        object->setProperty("name", marker.name);
        object->setProperty("beat", marker.beat);
        object->setProperty("id", marker.id);
        markers.add(juce::var(object));
    }

    root->setProperty("markers", markers);
    root->setProperty("extState", extStateToVar(project.extState));

    juce::Array<juce::var> tracks;

    for (const auto& track : project.tracks)
    {
        auto* object = new juce::DynamicObject();
        object->setProperty("name", track->name);
        object->setProperty("instrument", track->instrument);
        object->setProperty("colour", track->colour.toString());
        object->setProperty("gain", track->gain.load());
        object->setProperty("pan", track->pan.load());
        object->setProperty("mute", track->mute.load());
        object->setProperty("solo", track->solo.load());
        object->setProperty("armed", track->armed.load());
        object->setProperty("lowpass", track->lowpass.load());
        object->setProperty("reverbSend", track->reverbSend.load());
        object->setProperty("lowGain", track->lowGain.load());
        object->setProperty("midGain", track->midGain.load());
        object->setProperty("highGain", track->highGain.load());
        object->setProperty("drive", track->drive.load());
        object->setProperty("compressor", track->compressor.load());
        object->setProperty("delaySend", track->delaySend.load());
        object->setProperty("pluginPath", track->pluginPath);
        object->setProperty("pluginIdentifier", track->pluginIdentifier);
        object->setProperty("pluginName", track->pluginName);
        object->setProperty("pluginAra", track->pluginAra);
        object->setProperty("pluginState",
                            track->plugin != nullptr ? PluginHost::captureState(*track->plugin)
                                                     : track->pluginState);
        object->setProperty("instrumentPluginPath", track->instrumentPluginPath);
        object->setProperty("instrumentPluginIdentifier", track->instrumentPluginIdentifier);
        object->setProperty("instrumentPluginName", track->instrumentPluginName);
        object->setProperty("instrumentPluginAra", track->instrumentPluginAra);
        object->setProperty("instrumentPluginState",
                            track->instrumentPlugin != nullptr
                                ? PluginHost::captureState(*track->instrumentPlugin)
                                : track->instrumentPluginState);
        object->setProperty("modRack", modRackToVar(track->modRack));
        object->setProperty("extState", stringMapToVar(track->extState));

        juce::Array<juce::var> volumePoints;
        for (const auto& point : track->volumeAutomation)
            volumePoints.add(pointToVar(point));
        object->setProperty("volumeAutomation", volumePoints);

        juce::Array<juce::var> panPoints;
        for (const auto& point : track->panAutomation)
            panPoints.add(pointToVar(point));
        object->setProperty("panAutomation", panPoints);

        juce::Array<juce::var> clips;

        for (const auto& clip : track->clips)
        {
            auto* clipObject = new juce::DynamicObject();
            clipObject->setProperty("id", clip.id);
            clipObject->setProperty("name", clip.name);
            clipObject->setProperty("start", clip.start);
            clipObject->setProperty("length", clip.length);
            clipObject->setProperty("colour", clip.colour.toString());
            clipObject->setProperty("gain", clip.gain);
            clipObject->setProperty("fadeIn", clip.fadeIn);
            clipObject->setProperty("fadeOut", clip.fadeOut);
            clipObject->setProperty("snapOffset", clip.snapOffset);
            clipObject->setProperty("audioFile", clip.audioFile.getFullPathName());
            clipObject->setProperty("audioSampleRate", clip.audioSampleRate);
            clipObject->setProperty("notes", notesToVar(clip.notes));
            clips.add(juce::var(clipObject));
        }

        object->setProperty("clips", clips);
        tracks.add(juce::var(object));
    }

    root->setProperty("tracks", tracks);
    return juce::var(root);
}

juce::String toJson(const Project& project)
{
    return juce::JSON::toString(toVar(project));
}

bool applyJson(Project& project, const juce::String& json, juce::String& error)
{
    auto parsed = juce::JSON::parse(json);

    if (auto* root = parsed.getDynamicObject())
    {
        const juce::SpinLock::ScopedLockType lock(project.structureLock);

        project.name = root->getProperty("name").toString();
        project.bpm.store(static_cast<double>(root->getProperty("bpm")));
        project.beatsPerBar.store(static_cast<int>(root->getProperty("beatsPerBar")));
        project.bars.store(static_cast<int>(root->getProperty("bars")));
        project.metronome.store(static_cast<bool>(root->getProperty("metronome")));
        project.metronomeLevel.store(static_cast<float>(root->getProperty("metronomeLevel")));

        if (root->hasProperty("loopEnabled"))
            project.loopEnabled.store(static_cast<bool>(root->getProperty("loopEnabled")));

        if (root->hasProperty("loopStart"))
            project.loopStart.store(static_cast<double>(root->getProperty("loopStart")));

        if (root->hasProperty("loopEnd"))
            project.loopEnd.store(static_cast<double>(root->getProperty("loopEnd")));

        if (root->hasProperty("timeSelStart"))
            project.timeSelStart.store(static_cast<double>(root->getProperty("timeSelStart")));

        if (root->hasProperty("timeSelEnd"))
            project.timeSelEnd.store(static_cast<double>(root->getProperty("timeSelEnd")));

        if (root->hasProperty("snap"))
            project.snap.store(static_cast<double>(root->getProperty("snap")));
        project.clickSound.store(static_cast<int>(root->getProperty("clickSound")));
        project.masterGain.store(static_cast<float>(root->getProperty("masterGain")));
        project.metadata = {};
        project.metadata.artist = root->getProperty("artist").toString();
        project.metadata.album = root->getProperty("album").toString();
        project.metadata.genre = root->getProperty("genre").toString();
        project.metadata.year = root->getProperty("year").toString();
        project.metadata.musicalKey = root->getProperty("musicalKey").toString();
        project.metadata.copyright = root->getProperty("copyright").toString();
        project.metadata.notes = root->getProperty("notes").toString();
        project.metadata.lyrics = root->getProperty("lyrics").toString();
        project.metadata.musicBrainzId = root->getProperty("musicBrainzId").toString();
        project.metadata.musicBrainzType = root->getProperty("musicBrainzType").toString();
        project.metadata.musicBrainzUrl = root->getProperty("musicBrainzUrl").toString();

        readExtState(root->getProperty("extState"), project.extState);
        project.markers.clear();
        if (auto* markers = root->getProperty("markers").getArray())
            for (const auto& item : *markers)
                if (auto* marker = item.getDynamicObject())
                {
                    Marker loadedMarker { marker->getProperty("name").toString(),
                                          static_cast<double>(marker->getProperty("beat")) };

                    if (marker->hasProperty("id"))
                    {
                        const int id = static_cast<int>(marker->getProperty("id"));

                        if (id >= 0)
                            loadedMarker.id = id;
                    }

                    project.markers.push_back(std::move(loadedMarker));
                }
        project.ensureMarkerIds();

        std::vector<std::unique_ptr<Track>> rebuilt;

        if (auto* tracks = root->getProperty("tracks").getArray())
        {
            for (const auto& item : *tracks)
            {
                auto* object = item.getDynamicObject();

                if (object == nullptr)
                    continue;

                auto track = std::make_unique<Track>();
                track->name = object->getProperty("name").toString();
                track->instrument = object->getProperty("instrument").toString();
                track->colour = juce::Colour::fromString(object->getProperty("colour").toString());
                track->gain.store(static_cast<float>(object->getProperty("gain")));
                track->pan.store(static_cast<float>(object->getProperty("pan")));
                track->mute.store(static_cast<bool>(object->getProperty("mute")));
                track->solo.store(static_cast<bool>(object->getProperty("solo")));
                track->armed.store(static_cast<bool>(object->getProperty("armed")));
                auto readFloat = [&](const char* key, std::atomic<float>& target)
                {
                    if (object->hasProperty(key))
                        target.store(static_cast<float>(object->getProperty(key)));
                };
                readFloat("lowpass", track->lowpass);
                readFloat("reverbSend", track->reverbSend);
                readFloat("lowGain", track->lowGain);
                readFloat("midGain", track->midGain);
                readFloat("highGain", track->highGain);
                readFloat("drive", track->drive);
                readFloat("compressor", track->compressor);
                readFloat("delaySend", track->delaySend);
                track->pluginPath = object->getProperty("pluginPath").toString();
                track->pluginIdentifier = object->getProperty("pluginIdentifier").toString();
                track->pluginName = object->getProperty("pluginName").toString();
                track->pluginState = object->getProperty("pluginState").toString();
                track->pluginAra = static_cast<bool>(object->getProperty("pluginAra"));
                track->instrumentPluginPath =
                    object->getProperty("instrumentPluginPath").toString();
                track->instrumentPluginIdentifier =
                    object->getProperty("instrumentPluginIdentifier").toString();
                track->instrumentPluginName =
                    object->getProperty("instrumentPluginName").toString();
                track->instrumentPluginState =
                    object->getProperty("instrumentPluginState").toString();
                track->instrumentPluginAra =
                    static_cast<bool>(object->getProperty("instrumentPluginAra"));
                readPoints(object->getProperty("volumeAutomation"), track->volumeAutomation);
                readPoints(object->getProperty("panAutomation"), track->panAutomation);

                if (object->hasProperty("modRack"))
                    readModRack(object->getProperty("modRack"), track->modRack);

                if (object->hasProperty("extState"))
                    readStringMap(object->getProperty("extState"), track->extState);

                if (auto* clips = object->getProperty("clips").getArray())
                {
                    for (const auto& clipItem : *clips)
                    {
                        auto* clipObject = clipItem.getDynamicObject();

                        if (clipObject == nullptr)
                            continue;

                        Clip clip;
                        clip.id = clipObject->getProperty("id").toString();
                        clip.name = clipObject->getProperty("name").toString();
                        clip.start = static_cast<double>(clipObject->getProperty("start"));
                        clip.length = static_cast<double>(clipObject->getProperty("length"));
                        clip.colour = juce::Colour::fromString(
                            clipObject->getProperty("colour").toString());
                        if (clipObject->hasProperty("gain"))
                            clip.gain = static_cast<float>(clipObject->getProperty("gain"));
                        if (clipObject->hasProperty("fadeIn"))
                            clip.fadeIn = static_cast<double>(clipObject->getProperty("fadeIn"));
                        if (clipObject->hasProperty("fadeOut"))
                            clip.fadeOut = static_cast<double>(clipObject->getProperty("fadeOut"));
                        if (clipObject->hasProperty("snapOffset"))
                            clip.snapOffset = static_cast<double>(clipObject->getProperty("snapOffset"));
                        readNotes(clipObject->getProperty("notes"), clip.notes);

                        const auto audioPath = clipObject->getProperty("audioFile").toString();

                        if (audioPath.isNotEmpty())
                        {
                            clip.audioFile = juce::File(audioPath);
                            clip.audioBuffer = loadClipAudio(audioPath);
                            clip.audioSampleRate = static_cast<double>(
                                clipObject->getProperty("audioSampleRate"));

                            if (clip.audioSampleRate <= 0.0)
                                clip.audioSampleRate = 44100.0;
                        }

                        if (clip.id.isEmpty())
                            clip.id = "clip-" + juce::Uuid().toString();

                        track->clips.push_back(std::move(clip));
                    }
                }

                rebuilt.push_back(std::move(track));
            }
        }

        project.tracks = std::move(rebuilt);
        return true;
    }

    error = "The project file is not valid JSON.";
    return false;
}

bool save(Project& project, const juce::File& file, juce::String& error)
{
    if (file == juce::File())
    {
        error = "Choose a project file.";
        return false;
    }

    const auto parent = file.getParentDirectory();
    auto result = parent.createDirectory();

    if (result.failed())
    {
        error = result.getErrorMessage();
        return false;
    }

    if (!file.replaceWithText(toJson(project)))
    {
        error = "The project file could not be written.";
        return false;
    }

    project.projectFile = file;
    return true;
}

bool load(Project& project, const juce::File& file, juce::String& error)
{
    if (!file.existsAsFile())
    {
        error = "The project file does not exist.";
        return false;
    }

    if (ProjectImport::isSupported(file))
        return ProjectImport::load(project, file, error);

    if (!applyJson(project, file.loadFileAsString(), error))
        return false;

    project.projectFile = file;
    return true;
}

std::shared_ptr<juce::AudioBuffer<float>> decodeAudioFile(const juce::File& file, double* sampleRate)
{
    if (!file.existsAsFile())
        return {};

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));

    if (reader == nullptr || reader->lengthInSamples <= 0)
        return {};

    if (sampleRate != nullptr)
        *sampleRate = reader->sampleRate;

    const int channels = juce::jlimit(1, 2, static_cast<int>(reader->numChannels));
    auto buffer = std::make_shared<juce::AudioBuffer<float>>(channels,
                                                             static_cast<int>(reader->lengthInSamples));
    reader->read(buffer.get(), 0, static_cast<int>(reader->lengthInSamples), 0, true, true);
    return buffer;
}

juce::File recordingsFolder()
{
    auto folder = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                      .getChildFile("Tandem")
                      .getChildFile("Audio");
    folder.createDirectory();
    return folder;
}

juce::File defaultProjectFile()
{
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
        .getChildFile("Tandem")
        .getChildFile("Night Transit.tandemproj");
}
} // namespace ProjectIO
} // namespace tandem
