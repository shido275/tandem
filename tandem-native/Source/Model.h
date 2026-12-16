#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <map>
#include <memory>
#include <vector>

namespace tandem
{
constexpr int maxTracks = 16;

struct Note
{
    int pitch = 60;
    double start = 0.0;
    double length = 1.0;
    float velocity = 0.8f;
};

struct AutomationPoint
{
    double beat = 0.0;
    float value = 0.5f;
};

struct Marker
{
    juce::String name;
    double beat = 0.0;
    int id = -1;
};

// Song information and project notes, in the style of a DAW project info page.
struct ProjectMetadata
{
    juce::String artist;
    juce::String album;
    juce::String genre;
    juce::String year;
    juce::String musicalKey;
    juce::String copyright;
    juce::String notes;
    juce::String lyrics;
    juce::String musicBrainzId;
    juce::String musicBrainzType;
    juce::String musicBrainzUrl;
};

enum class ModDeviceType { lfo, envelope, random, step, macro };
enum class ModTarget { volume, pan, lowpass, drive };

struct ModDevice
{
    juce::String name;
    ModDeviceType type = ModDeviceType::lfo;
    bool enabled = true;
    float rate = 0.5f;
    float depth = 1.0f;
    float phase = 0.0f;
    float macro = 0.5f;
    int steps = 8;
    juce::String shape { "sine" };
    std::vector<float> stepValues { 0.8f, 0.2f, -0.4f, 0.5f, -0.8f, 0.1f, 0.6f, -0.2f };
};

struct ModRoute
{
    int device = 0;
    ModTarget target = ModTarget::volume;
    float amount = 0.5f;
};

struct ModRack
{
    bool bypass = false;
    std::vector<ModDevice> devices;
    std::vector<ModRoute> routes;
};

inline float evaluateModDevice(const ModDevice& device, double seconds)
{
    if (!device.enabled)
        return 0.0f;

    const double rate = juce::jmax(0.01, static_cast<double>(device.rate));
    float value = 0.0f;

    switch (device.type)
    {
        case ModDeviceType::lfo:
        {
            const double phase = std::fmod(seconds * rate + device.phase, 1.0);

            if (device.shape == "triangle")
                value = static_cast<float>(1.0 - 4.0 * std::abs(phase - 0.5));
            else if (device.shape == "saw")
                value = static_cast<float>(phase * 2.0 - 1.0);
            else if (device.shape == "square")
                value = phase < 0.5 ? 1.0f : -1.0f;
            else
                value = static_cast<float>(std::sin(phase * juce::MathConstants<double>::twoPi));

            break;
        }

        case ModDeviceType::envelope:
        {
            const double phase = std::fmod(seconds * rate, 1.0);
            value = phase < 0.08 ? static_cast<float>(phase / 0.08)
                                 : static_cast<float>(std::exp(-(phase - 0.08) * 6.0));
            break;
        }

        case ModDeviceType::random:
        {
            const double step = std::floor(seconds * rate);
            const double hash = std::sin(step * 12.9898) * 43758.5453;
            value = static_cast<float>((hash - std::floor(hash)) * 2.0 - 1.0);
            break;
        }

        case ModDeviceType::step:
        {
            const int count = juce::jlimit(2, 16, device.steps);
            const int index = static_cast<int>(std::floor(seconds * rate)) % count;
            value = device.stepValues.empty()
                        ? 0.0f
                        : device.stepValues[static_cast<size_t>(juce::jlimit(
                              0, static_cast<int>(device.stepValues.size()) - 1, index))];
            break;
        }

        case ModDeviceType::macro:
            value = device.macro * 2.0f - 1.0f;
            break;
    }

    return value * device.depth;
}

inline bool rackRoutesTo(const ModRack& rack, ModTarget target)
{
    for (const auto& route : rack.routes)
    {
        if (route.target != target || route.device < 0
            || route.device >= static_cast<int>(rack.devices.size()))
            continue;

        if (rack.devices[static_cast<size_t>(route.device)].enabled)
            return true;
    }

    return false;
}

inline void evaluateModRack(const ModRack& rack, double seconds, float& volume, float& pan,
                            float& lowpass, float& drive)
{
    volume = 0.0f;
    pan = 0.0f;
    lowpass = 0.0f;
    drive = 0.0f;

    if (rack.bypass)
        return;

    for (const auto& route : rack.routes)
    {
        if (route.device < 0 || route.device >= static_cast<int>(rack.devices.size()))
            continue;

        const float value = evaluateModDevice(rack.devices[static_cast<size_t>(route.device)],
                                              seconds)
                            * route.amount;

        switch (route.target)
        {
            case ModTarget::volume: volume += value; break;
            case ModTarget::pan: pan += value; break;
            case ModTarget::lowpass: lowpass += value; break;
            case ModTarget::drive: drive += value; break;
        }
    }

    volume = juce::jlimit(-1.0f, 1.0f, volume);
    pan = juce::jlimit(-1.0f, 1.0f, pan);
    lowpass = juce::jlimit(-1.0f, 1.0f, lowpass);
    drive = juce::jlimit(-1.0f, 1.0f, drive);
}

struct Clip
{
    // Stable identity for ARA audio sources. It survives saves and clip moves.
    juce::String id;
    juce::String name;
    double start = 0.0;
    double length = 4.0;
    juce::Colour colour;
    float gain = 1.0f;
    double fadeIn = 0.0;
    double fadeOut = 0.0;
    double snapOffset = 0.0;
    bool selected = false;
    std::vector<Note> notes;

    // Audio clips point at a file and hold the decoded buffer while loaded.
    juce::File audioFile;
    std::shared_ptr<juce::AudioBuffer<float>> audioBuffer;
    double audioSampleRate = 44100.0;

    bool isAudio() const { return audioFile != juce::File(); }
};

struct Track
{
    juce::String name;
    juce::String instrument;
    juce::Colour colour;
    std::vector<Clip> clips;

    std::atomic<float> gain { 0.8f };
    std::atomic<float> pan { 0.0f };
    std::atomic<bool> mute { false };
    std::atomic<bool> solo { false };
    std::atomic<bool> selected { false };
    std::atomic<bool> armed { false };
    std::atomic<float> peak { 0.0f };
    std::atomic<float> lowpass { 18000.0f };
    std::atomic<float> reverbSend { 0.0f };
    std::atomic<float> lowGain { 0.0f };
    std::atomic<float> midGain { 0.0f };
    std::atomic<float> highGain { 0.0f };
    std::atomic<float> drive { 0.0f };
    std::atomic<float> compressor { 0.0f };
    std::atomic<float> delaySend { 0.0f };

    std::vector<AutomationPoint> volumeAutomation;
    std::vector<AutomationPoint> panAutomation;
    ModRack modRack;

    // Hosted effect insert slot. pluginPath/plugin are kept for old projects.
    juce::String pluginPath;
    juce::String pluginIdentifier;
    juce::String pluginName;
    juce::String pluginState;
    bool pluginAra = false;
    std::shared_ptr<juce::AudioPluginInstance> plugin;

    // Hosted instrument slot. When loaded, this replaces the built-in synth.
    juce::String instrumentPluginPath;
    juce::String instrumentPluginIdentifier;
    juce::String instrumentPluginName;
    juce::String instrumentPluginState;
    bool instrumentPluginAra = false;
    std::shared_ptr<juce::AudioPluginInstance> instrumentPlugin;

    // Script data stored with GetSetMediaTrackInfo_String (P_EXT:...).
    std::map<juce::String, juce::String> extState;
};

class Project
{
public:
    Project() { buildDemo(); }

    juce::String name { "Night Transit" };
    ProjectMetadata metadata;
    std::atomic<double> bpm { 112.0 };
    std::atomic<int> beatsPerBar { 4 };
    std::atomic<int> bars { 8 };
    std::atomic<bool> metronome { false };
    std::atomic<bool> loopEnabled { true };
    std::atomic<double> loopStart { 0.0 };
    std::atomic<double> loopEnd { 32.0 };
    std::atomic<double> timeSelStart { 0.0 };
    std::atomic<double> timeSelEnd { 0.0 };
    std::atomic<double> snap { 0.25 };
    std::atomic<float> metronomeLevel { 0.7f };
    std::atomic<int> clickSound { 0 };
    std::atomic<float> masterGain { 0.82f };
    std::atomic<float> masterPeak { 0.0f };
    std::vector<std::unique_ptr<Track>> tracks;
    std::vector<Marker> markers;
    juce::File projectFile;

    // Script data stored with SetProjExtState: section -> key -> value.
    std::map<juce::String, std::map<juce::String, juce::String>> extState;

    // Guards clip, note, automation and marker vectors against edits during playback.
    juce::SpinLock structureLock;

    double lengthBeats() const { return static_cast<double>(bars.load() * beatsPerBar.load()); }

    bool anyTrackSoloed() const
    {
        for (auto& track : tracks)
            if (track->solo.load())
                return true;
        return false;
    }

    int armedTrackIndex() const
    {
        for (int index = 0; index < static_cast<int>(tracks.size()); ++index)
            if (tracks[static_cast<size_t>(index)]->armed.load())
                return index;
        return -1;
    }

    int trackIndexFor(const Track* track) const
    {
        for (int index = 0; index < static_cast<int>(tracks.size()); ++index)
            if (tracks[static_cast<size_t>(index)].get() == track)
                return index;
        return -1;
    }

    // Marker IDs stay stable when other markers are deleted. Markers loaded
    // or created without an ID get the lowest free non-negative ID.
    void ensureMarkerIds()
    {
        for (size_t index = 0; index < markers.size(); ++index)
        {
            bool needsId = markers[index].id < 0;

            if (!needsId)
                for (size_t previous = 0; previous < index; ++previous)
                    if (markers[previous].id == markers[index].id)
                    {
                        needsId = true;
                        break;
                    }

            if (!needsId)
                continue;

            int candidate = 0;
            bool used = true;

            while (used)
            {
                used = false;

                for (size_t other = 0; other < markers.size(); ++other)
                    if (other != index && markers[other].id == candidate)
                    {
                        used = true;
                        break;
                    }

                if (used)
                    ++candidate;
            }

            markers[index].id = candidate;
        }
    }

    int nextMarkerId() const
    {
        int next = 0;

        for (const auto& marker : markers)
            if (marker.id >= next)
                next = marker.id + 1;

        return next;
    }

    void clearTracks()
    {
        tracks.clear();
    }

    // Replaces the open session with the built-in demo song.
    void resetToDemo()
    {
        Project demo;
        name = demo.name;
        metadata = demo.metadata;
        bpm.store(demo.bpm.load());
        beatsPerBar.store(demo.beatsPerBar.load());
        bars.store(demo.bars.load());
        metronome.store(demo.metronome.load());
        loopEnabled.store(demo.loopEnabled.load());
        loopStart.store(demo.loopStart.load());
        loopEnd.store(demo.loopEnd.load());
        timeSelStart.store(demo.timeSelStart.load());
        timeSelEnd.store(demo.timeSelEnd.load());
        snap.store(demo.snap.load());
        metronomeLevel.store(demo.metronomeLevel.load());
        clickSound.store(demo.clickSound.load());
        masterGain.store(demo.masterGain.load());
        masterPeak.store(0.0f);
        markers = demo.markers;
        extState.clear();
        tracks = std::move(demo.tracks);
        projectFile = juce::File();
    }

private:
    static void addChord(Clip& clip,
                         double start,
                         double length,
                         std::initializer_list<int> pitches,
                         float velocity = 0.6f)
    {
        for (auto pitch : pitches)
            clip.notes.push_back({ pitch, start, length, velocity });
    }

    void buildDemo()
    {
        auto addTrack = [this](const juce::String& name,
                               const juce::String& instrument,
                               juce::Colour colour,
                               float gain,
                               std::vector<Clip> clips,
                               float lowpass = 18000.0f,
                               float reverbSend = 0.0f,
                               float compressor = 0.1f,
                               float delaySend = 0.0f)
        {
            auto track = std::make_unique<Track>();
            track->name = name;
            track->instrument = instrument;
            track->colour = colour;
            track->gain.store(gain);
            track->clips = std::move(clips);
            track->lowpass.store(lowpass);
            track->reverbSend.store(reverbSend);
            track->compressor.store(compressor);
            track->delaySend.store(delaySend);
            tracks.push_back(std::move(track));
        };

        auto note = [](int pitch, double start, double length, float velocity)
        {
            return Note { pitch, start, length, velocity };
        };

        // Drums: a two-bar groove, copied across the session.
        std::vector<Note> drumPattern;
        drumPattern.push_back(note(36, 0.0, 0.25, 118.0f / 127.0f));
        drumPattern.push_back(note(36, 1.5, 0.25, 92.0f / 127.0f));
        drumPattern.push_back(note(36, 2.5, 0.25, 104.0f / 127.0f));
        drumPattern.push_back(note(38, 1.0, 0.25, 112.0f / 127.0f));
        drumPattern.push_back(note(38, 3.0, 0.25, 108.0f / 127.0f));
        drumPattern.push_back(note(38, 5.0, 0.25, 114.0f / 127.0f));
        drumPattern.push_back(note(38, 7.0, 0.25, 110.0f / 127.0f));
        drumPattern.push_back(note(39, 3.0, 0.25, 70.0f / 127.0f));
        drumPattern.push_back(note(39, 7.0, 0.25, 76.0f / 127.0f));
        drumPattern.push_back(note(46, 3.5, 0.5, 82.0f / 127.0f));
        drumPattern.push_back(note(46, 7.5, 0.5, 88.0f / 127.0f));

        for (int step = 0; step < 16; ++step)
        {
            const double position = step * 0.5;
            drumPattern.push_back(note(42, position, 0.12,
                                       (step % 2 == 0 ? 82.0f : 54.0f) / 127.0f));
        }

        {
            std::vector<Clip> clips;

            for (int bar = 0; bar < 4; ++bar)
            {
                Clip clip;
                clip.name = "Pocket 01";
                clip.start = bar * 8.0;
                clip.length = 8.0;
                clip.colour = juce::Colour(0xfff0a35f);
                clip.notes = drumPattern;
                clips.push_back(clip);
            }

            addTrack("Drum Machine", "Drums", juce::Colour(0xfff0a35f), 0.8f, std::move(clips),
                     18000.0f, 0.04f, 0.28f);
        }

        // Chords: Am, F, C, G, two passes.
        const int chordRoots[4] = { 33, 29, 36, 31 };
        const int chordNotes[4][3] = { { 57, 60, 64 }, { 53, 57, 60 }, { 60, 64, 67 }, { 55, 59, 62 } };
        const char* chordNames[4] = { "Am", "F", "C", "G" };
        const int bassPattern[8] = { 0, 0, 12, 0, 7, 0, 12, 0 };

        std::vector<Clip> bassClips;
        std::vector<Clip> keyClips;
        std::vector<Clip> padClips;

        for (int cycle = 0; cycle < 2; ++cycle)
        {
            for (int index = 0; index < 4; ++index)
            {
                const double start = (cycle * 4 + index) * 4.0;
                const auto name = juce::String(chordNames[index]);

                {
                    Clip clip;
                    clip.name = name + " bass";
                    clip.start = start;
                    clip.length = 4.0;
                    clip.colour = juce::Colour(0xff68c9a6);

                    for (int step = 0; step < 8; ++step)
                        clip.notes.push_back(note(chordRoots[index] + bassPattern[step], step * 0.5,
                                                  0.36, (step % 2 == 0 ? 112.0f : 86.0f) / 127.0f));

                    bassClips.push_back(clip);
                }

                {
                    Clip clip;
                    clip.name = name + " keys";
                    clip.start = start;
                    clip.length = 4.0;
                    clip.colour = juce::Colour(0xff7ea2ff);
                    addChord(clip, 0.0, 3.65,
                             { chordNotes[index][0], chordNotes[index][1], chordNotes[index][2] },
                             72.0f / 127.0f);
                    clip.notes.push_back(note(chordNotes[index][0] + 12, 0.0, 3.65,
                                              60.0f / 127.0f));
                    keyClips.push_back(clip);
                }

                {
                    Clip clip;
                    clip.name = name + " air";
                    clip.start = start;
                    clip.length = 4.0;
                    clip.colour = juce::Colour(0xffb18cf2);
                    clip.notes.push_back(note(chordNotes[index][0] - 12, 0.0, 3.9, 58.0f / 127.0f));
                    clip.notes.push_back(note(chordNotes[index][1] - 12, 0.0, 3.9, 48.0f / 127.0f));
                    clip.notes.push_back(note(chordNotes[index][2], 0.0, 3.9, 42.0f / 127.0f));
                    padClips.push_back(clip);
                }
            }
        }

        addTrack("Sub Bass", "Bass", juce::Colour(0xff68c9a6), 0.72f, std::move(bassClips),
                 900.0f, 0.03f);

        {
            addTrack("Night Keys", "Keys", juce::Colour(0xff7ea2ff), 0.58f, std::move(keyClips),
                     4200.0f, 0.2f);

            auto& keys = *tracks.back();
            keys.volumeAutomation = { { 0.0, 0.55f }, { 8.0, 0.78f }, { 16.0, 0.95f }, { 30.0, 0.6f } };
            keys.panAutomation = { { 0.0, -0.18f }, { 16.0, 0.22f }, { 32.0, 0.0f } };
        }

        // Lead motif: sparse, glassy, A minor pentatonic.
        struct MotifNote { int pitch; double start; double length; float velocity; };
        const MotifNote melody[] = {
            { 69, 0.0, 0.5, 98.0f / 127.0f },   { 72, 0.75, 0.25, 82.0f / 127.0f },
            { 76, 1.5, 0.9, 104.0f / 127.0f },  { 74, 3.0, 0.5, 90.0f / 127.0f },
            { 72, 3.5, 0.5, 82.0f / 127.0f },   { 69, 4.5, 0.5, 92.0f / 127.0f },
            { 72, 5.25, 0.25, 78.0f / 127.0f }, { 76, 5.75, 1.25, 100.0f / 127.0f },
            { 79, 7.5, 0.35, 78.0f / 127.0f }
        };

        {
            std::vector<Clip> clips;

            for (int bar = 0; bar < 4; ++bar)
            {
                Clip clip;
                clip.name = bar % 2 == 0 ? "Window motif" : "Window motif B";
                clip.start = bar * 8.0;
                clip.length = 8.0;
                clip.colour = juce::Colour(0xfff37996);

                for (int index = 0; index < 9; ++index)
                {
                    const auto& entry = melody[index];
                    const int pitch = entry.pitch + (bar == 2 && index > 4 ? 2 : 0);
                    clip.notes.push_back(note(pitch, entry.start, entry.length, entry.velocity));
                }

                clips.push_back(clip);
            }

            addTrack("Glass Lead", "Lead", juce::Colour(0xfff37996), 0.46f, std::move(clips),
                     6400.0f, 0.28f, 0.1f, 0.18f);
        }

        addTrack("Air Pad", "Pad", juce::Colour(0xffb18cf2), 0.32f, std::move(padClips),
                 1500.0f, 0.52f);

        {
            auto track = std::make_unique<Track>();
            track->name = "Audio 1";
            track->instrument = "Audio";
            track->colour = juce::Colour(0xff93a0ad);
            track->gain.store(0.8f);
            track->reverbSend.store(0.08f);
            track->compressor.store(0.1f);
            tracks.push_back(std::move(track));
        }

        markers.push_back({ "Intro", 0.0 });
        markers.push_back({ "Groove", 8.0 });
        markers.push_back({ "Lift", 24.0 });

        metadata.artist = "Tandem";
        metadata.album = "Demo Sessions";
        metadata.genre = "Electronic";
        metadata.year = "2026";
        metadata.musicalKey = "D minor";
        metadata.copyright = juce::String::fromUTF8("\xc2\xa9 Tandem Audio");
        metadata.notes = "Built-in demo song.\nUse Song Information for the project data, "
                         "or match a song or album with MusicBrainz.";
    }
};
} // namespace tandem
