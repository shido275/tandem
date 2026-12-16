#include "AudioEngine.h"
#include "AraPluginInstance.h"
#include "ProjectIO.h"

namespace tandem
{
namespace
{
int instrumentIndex(const juce::String& name)
{
    if (name == "Drums") return 0;
    if (name == "Bass") return 1;
    if (name == "Keys") return 2;
    if (name == "Lead") return 3;
    if (name == "Pad") return 4;
    return 2;
}

double noiseSample(double seconds, int seed)
{
    return std::sin(seconds * 51231.0 + seed * 12.9898) * std::sin(seconds * 1731.0 + seed * 4.1);
}

double oscillator(int instrument, double phase, double seconds, double frequency)
{
    switch (instrument)
    {
        case 1: // bass
            return std::sin(phase) + 0.32 * std::sin(phase * 2.0);
        case 2: // keys
            return std::sin(phase) + 0.16 * std::sin(phase * 2.0) + 0.06 * std::sin(phase * 3.0);
        case 3: // lead
            return std::sin(phase + 0.15 * std::sin(seconds * 34.0))
                 + 0.14 * std::sin(phase * 2.0);
        case 4: // pad
            return 0.55 * (std::sin(phase) + 0.4 * std::sin(phase * 2.01)
                           + 0.22 * std::sin(phase * 3.0));
        default:
            juce::ignoreUnused(frequency);
            return std::sin(phase);
    }
}

double drumVoice(int pitch, double seconds, int seed)
{
    if (pitch == 36)
    {
        const double sweep = 48.0 + 110.0 * std::exp(-seconds * 28.0);
        return std::sin(juce::MathConstants<double>::twoPi * sweep * seconds)
               * std::exp(-seconds * 7.5);
    }

    if (pitch == 38 || pitch == 39)
    {
        const double body = std::sin(juce::MathConstants<double>::twoPi * 185.0 * seconds) * 0.45;
        return (body + noiseSample(seconds, seed) * 0.7) * std::exp(-seconds * 17.0);
    }

    if (pitch == 46)
        return noiseSample(seconds, seed) * std::exp(-seconds * 7.0) * 0.6;

    return noiseSample(seconds, seed) * std::exp(-seconds * 55.0) * 0.5;
}

double readSample(const juce::AudioBuffer<float>& buffer, int channel, double position)
{
    const int index = static_cast<int>(std::floor(position));

    if (index < 0 || index >= buffer.getNumSamples())
        return 0.0;

    const int next = juce::jmin(index + 1, buffer.getNumSamples() - 1);
    const double fraction = position - index;
    const double a = buffer.getSample(juce::jmin(channel, buffer.getNumChannels() - 1), index);
    const double b = buffer.getSample(juce::jmin(channel, buffer.getNumChannels() - 1), next);
    return a + (b - a) * fraction;
}
} // namespace

AudioEngine::AudioEngine(Project& projectToUse)
    : project(projectToUse)
{
    recordThread.startThread();
    preparePlugins();
}

AudioEngine::~AudioEngine()
{
    shutdown();
    recordThread.stopThread(3000);
}

float AudioEngine::automationValue(const std::vector<AutomationPoint>& points,
                                   double beat,
                                   float fallback)
{
    if (points.empty())
        return fallback;

    if (beat <= points.front().beat)
        return points.front().value;

    if (beat >= points.back().beat)
        return points.back().value;

    for (size_t index = 1; index < points.size(); ++index)
    {
        if (beat <= points[index].beat)
        {
            const auto& a = points[index - 1];
            const auto& b = points[index];
            const double span = juce::jmax(0.0001, b.beat - a.beat);
            const double t = (beat - a.beat) / span;
            return static_cast<float>(a.value + (b.value - a.value) * t);
        }
    }

    return points.back().value;
}

juce::String AudioEngine::openDefaultDevice()
{
    lastError = deviceManager.initialiseWithDefaultDevices(2, 2);

    if (lastError.isNotEmpty())
        lastError = deviceManager.initialiseWithDefaultDevices(0, 2);

    if (lastError.isNotEmpty())
        return lastError;

    deviceManager.addAudioCallback(this);

    if (auto* device = deviceManager.getCurrentAudioDevice())
    {
        currentSampleRate = device->getCurrentSampleRate();
        currentBlockSize = device->getCurrentBufferSizeSamples();
    }

    preparePlugins();
    return {};
}

void AudioEngine::shutdown()
{
    stopRecording();
    playing.store(false);
    deviceManager.removeAudioCallback(this);
    deviceManager.closeAudioDevice();
}

void AudioEngine::preparePlugins()
{
    instrumentCursorValid.fill(false);

    for (auto& track : project.tracks)
    {
        if (track->instrumentPlugin != nullptr)
        {
            track->instrumentPlugin->releaseResources();
            track->instrumentPlugin->setRateAndBufferSizeDetails(currentSampleRate, currentBlockSize);
            track->instrumentPlugin->prepareToPlay(currentSampleRate, currentBlockSize);
        }

        if (track->plugin != nullptr)
        {
            track->plugin->releaseResources();
            track->plugin->setRateAndBufferSizeDetails(currentSampleRate, currentBlockSize);
            track->plugin->prepareToPlay(currentSampleRate, currentBlockSize);
        }
    }

    for (auto& buffer : trackBuffers)
        buffer.setSize(2, juce::jmax(1024, currentBlockSize * 2), false, false, true);
}

void AudioEngine::play(double fromBeat)
{
    const double length = project.lengthBeats();
    positionBeats.store(juce::jlimit(0.0, length, fromBeat));
    resetPlaybackState();
    playing.store(true);
}

void AudioEngine::stop()
{
    playing.store(false);
}

void AudioEngine::togglePlay()
{
    if (isPlaying())
        stop();
    else
        play(position());
}

void AudioEngine::seek(double beat)
{
    const double target = juce::jlimit(0.0, project.lengthBeats(), beat);
    positionBeats.store(target);
    previousBeat = target;
    clickTime = -1.0;

    instrumentCursorValid.fill(false);

    for (int index = 0; index < maxTracks; ++index)
    {
        lowpassState[index][0] = 0.0f;
        lowpassState[index][1] = 0.0f;
    }
}

void AudioEngine::rewind()
{
    seek(0.0);
}

void AudioEngine::resetPlaybackState()
{
    instrumentCursorValid.fill(false);
    clickTime = -1.0;
    previousBeat = positionBeats.load() - 0.001;
    masterGainState = project.masterGain.load();

    for (int index = 0; index < maxTracks; ++index)
    {
        trackGainState[index] = -1.0f;
        lowpassState[index][0] = 0.0f;
        lowpassState[index][1] = 0.0f;
    }
}

bool AudioEngine::startRecording(juce::String& error)
{
    if (recording.load())
        return true;

    const int armed = project.armedTrackIndex();

    if (armed < 0)
    {
        error = "Arm an audio track first.";
        return false;
    }

    auto* device = deviceManager.getCurrentAudioDevice();

    if (device == nullptr || device->getActiveInputChannels().countNumberOfSetBits() < 1)
    {
        error = "No audio input is open. Choose an input in Preferences.";
        return false;
    }

    auto* wav = new juce::WavAudioFormat();
    auto file = ProjectIO::recordingsFolder().getNonexistentChildFile(
        "Take " + juce::Time::getCurrentTime().formatted("%Y-%m-%d %H-%M-%S"), ".wav", false);
    std::unique_ptr<juce::FileOutputStream> stream(file.createOutputStream());

    if (stream == nullptr)
    {
        delete wav;
        error = "The recording file could not be created.";
        return false;
    }

    auto* writer = wav->createWriterFor(stream.release(), currentSampleRate, 2, 24, {}, 0);

    if (writer == nullptr)
    {
        delete wav;
        error = "The WAV writer could not start.";
        return false;
    }

    recordWriter = std::make_unique<juce::AudioFormatWriter::ThreadedWriter>(
        writer, recordThread, static_cast<int>(currentSampleRate * 2.0));

    recordFile = file;
    recordStartBeat = positionBeats.load();
    recordTrackIndex = armed;
    inputPeak.store(0.0f);
    recording.store(true);
    resetPlaybackState();
    playing.store(true);
    return true;
}

void AudioEngine::stopRecording()
{
    if (!recording.exchange(false))
        return;

    recordWriter.reset();

    std::lock_guard<std::mutex> lock(recordingMutex);
    recordingResult = RecordingResult { recordFile, recordStartBeat, recordTrackIndex };
}

std::optional<AudioEngine::RecordingResult> AudioEngine::takeRecordingResult()
{
    std::lock_guard<std::mutex> lock(recordingMutex);

    if (!recordingResult.has_value())
        return std::nullopt;

    auto result = recordingResult;
    recordingResult.reset();
    return result;
}

void AudioEngine::captureInput(const float* const* inputChannelData,
                               int numInputChannels,
                               int numSamples)
{
    if (!recording.load() || recordWriter == nullptr)
        return;

    static const std::vector<float> silence(16384, 0.0f);
    const float* channels[2] = { silence.data(), silence.data() };

    if (numInputChannels > 0 && inputChannelData != nullptr && inputChannelData[0] != nullptr)
    {
        channels[0] = inputChannelData[0];
        channels[1] = numInputChannels > 1 && inputChannelData[1] != nullptr ? inputChannelData[1]
                                                                            : inputChannelData[0];
    }

    float peak = 0.0f;

    for (int sample = 0; sample < numSamples; ++sample)
        peak = juce::jmax(peak, std::abs(channels[0][sample]), std::abs(channels[1][sample]));

    inputPeak.store(peak);
    recordWriter->write(channels, numSamples);
}

void AudioEngine::audioDeviceAboutToStart(juce::AudioIODevice* device)
{
    currentSampleRate = device->getCurrentSampleRate();
    currentBlockSize = device->getCurrentBufferSizeSamples();
    currentSampleRate = currentSampleRate > 0.0 ? currentSampleRate : 44100.0;
    preparePlugins();
    resetPlaybackState();
}

void AudioEngine::audioDeviceStopped()
{
}

void AudioEngine::scheduleInstrumentMidi(int trackIndex, Track& track, double beatAtStart,
                                         double beatsPerSample, int numSamples, bool running)
{
    auto& midi = instrumentMidi[static_cast<size_t>(trackIndex)];
    midi.clear();

    if (track.instrumentPlugin == nullptr || numSamples <= 0 || beatsPerSample <= 0.0)
        return;

    if (!running)
    {
        // Release any held notes when playback stops.
        if (instrumentCursorValid[static_cast<size_t>(trackIndex)])
        {
            midi.addEvent(juce::MidiMessage::allNotesOff(1), 0);
            midi.addEvent(juce::MidiMessage::allSoundOff(1), 0);
            instrumentCursorValid[static_cast<size_t>(trackIndex)] = false;
        }

        return;
    }

    const double beatAtEnd = beatAtStart + numSamples * beatsPerSample;
    const size_t slot = static_cast<size_t>(trackIndex);
    const bool continuous = instrumentCursorValid[slot]
                            && std::abs(instrumentCursorBeat[slot] - beatAtStart)
                                   < beatsPerSample * 0.05;

    auto offsetForBeat = [&](double beat)
    {
        const double position = (beat - beatAtStart) / beatsPerSample;
        return juce::jlimit(0, numSamples - 1,
                            static_cast<int>(std::ceil(position - 1.0e-7)));
    };

    if (!continuous)
    {
        midi.addEvent(juce::MidiMessage::allNotesOff(1), 0);
        midi.addEvent(juce::MidiMessage::allSoundOff(1), 0);
    }

    for (const auto& clip : track.clips)
    {
        if (clip.isAudio())
            continue;

        for (const auto& note : clip.notes)
        {
            const double noteStart = note.start;
            const double noteEnd = note.start + note.length;

            if (noteEnd <= beatAtStart || noteStart >= beatAtEnd)
                continue;

            const int pitch = juce::jlimit(0, 127, note.pitch);
            const float velocity = juce::jlimit(0.0f, 1.0f, note.velocity);

            if (noteStart >= beatAtStart && noteStart < beatAtEnd)
            {
                midi.addEvent(juce::MidiMessage::noteOn(1, pitch, velocity), offsetForBeat(noteStart));
            }
            else if (!continuous && noteStart < beatAtStart)
            {
                // Start a note that is already sounding at the play position.
                midi.addEvent(juce::MidiMessage::noteOn(1, pitch, velocity), 0);
            }

            if (noteEnd > beatAtStart && noteEnd <= beatAtEnd)
            {
                int endOffset = offsetForBeat(noteEnd);

                if (noteStart >= beatAtStart)
                    endOffset = juce::jmax(endOffset, offsetForBeat(noteStart));

                midi.addEvent(juce::MidiMessage::noteOff(1, pitch, 0.0f), endOffset);
            }
        }
    }

    instrumentCursorValid[slot] = true;
    instrumentCursorBeat[slot] = beatAtEnd;
}

void AudioEngine::audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                                   int numInputChannels,
                                                   float* const* outputChannelData,
                                                   int numOutputChannels,
                                                   int numSamples,
                                                   const juce::AudioIODeviceCallbackContext& context)
{
    juce::ignoreUnused(context);

    for (int channel = 0; channel < numOutputChannels; ++channel)
        if (outputChannelData[channel] != nullptr)
            juce::FloatVectorOperations::clear(outputChannelData[channel], numSamples);

    if (numSamples < 1)
        return;

    captureInput(inputChannelData, numInputChannels, numSamples);

    if (numOutputChannels < 1)
        return;

    // A structural edit is a short lock. Skip this block rather than read a
    // vector that the message thread is changing.
    juce::SpinLock::ScopedTryLockType structureLock(project.structureLock);

    if (!structureLock.isLocked())
        return;

    const bool running = playing.load();
    const double bpm = juce::jlimit(20.0, 300.0, project.bpm.load());
    const double beatsPerSample = (bpm / 60.0) / currentSampleRate;
    const double beatAtStart = positionBeats.load();
    const double secondsPerBeat = 60.0 / bpm;
    const bool anySolo = project.anyTrackSoloed();
    const bool metronomeOn = project.metronome.load();
    const float clickLevel = project.metronomeLevel.load();
    const int clickSound = project.clickSound.load();
    const int trackCount = juce::jmin(static_cast<int>(project.tracks.size()), maxTracks);
    bool araRendered[maxTracks] {};

    if (numSamples > trackBuffers[0].getNumSamples())
        return;

    for (int index = 0; index < trackCount; ++index)
        trackBuffers[static_cast<size_t>(index)].clear();

    activeCount = 0;
    activeAudioCount = 0;

    float gainStart[maxTracks] {};
    float gainEnd[maxTracks] {};
    float panStart[maxTracks] {};
    float panEnd[maxTracks] {};
    float lowpassStart[maxTracks] {};
    float lowpassEnd[maxTracks] {};
    float driveStart[maxTracks] {};
    float driveEnd[maxTracks] {};
    bool useLowpass[maxTracks] {};
    bool useDrive[maxTracks] {};

    const double secondsAtStart = beatAtStart * secondsPerBeat;
    const double secondsAtEnd = (beatAtStart + numSamples * beatsPerSample) * secondsPerBeat;

    for (int index = 0; index < trackCount; ++index)
    {
        auto& track = *project.tracks[static_cast<size_t>(index)];
        const bool hasAraEffect = dynamic_cast<AraPluginInstance*>(track.plugin.get()) != nullptr;
        const bool hasAraInstrument =
            dynamic_cast<AraPluginInstance*>(track.instrumentPlugin.get()) != nullptr;
        araRendered[index] = hasAraEffect || hasAraInstrument;
        const float baseGain = track.gain.load();
        const float basePan = track.pan.load();

        float modVolumeStart = 0.0f;
        float modPanStart = 0.0f;
        float modLowpassStart = 0.0f;
        float modDriveStart = 0.0f;
        float modVolumeEnd = 0.0f;
        float modPanEnd = 0.0f;
        float modLowpassEnd = 0.0f;
        float modDriveEnd = 0.0f;
        evaluateModRack(track.modRack, secondsAtStart, modVolumeStart, modPanStart,
                        modLowpassStart, modDriveStart);
        evaluateModRack(track.modRack, secondsAtEnd, modVolumeEnd, modPanEnd, modLowpassEnd,
                        modDriveEnd);

        const float gainAtStart = automationValue(track.volumeAutomation, beatAtStart, baseGain)
                                  * juce::jlimit(0.0f, 2.0f, 1.0f + modVolumeStart);
        const float gainAtEnd = automationValue(track.volumeAutomation,
                                                beatAtStart + numSamples * beatsPerSample,
                                                baseGain)
                                * juce::jlimit(0.0f, 2.0f, 1.0f + modVolumeEnd);
        const float panAtStart = juce::jlimit(-1.0f, 1.0f,
                                              automationValue(track.panAutomation, beatAtStart,
                                                              basePan)
                                                  + modPanStart);
        const float panAtEnd = juce::jlimit(-1.0f, 1.0f,
                                            automationValue(track.panAutomation,
                                                            beatAtStart + numSamples * beatsPerSample,
                                                            basePan)
                                                + modPanEnd);

        const bool silent = track.mute.load() || (anySolo && !track.solo.load());
        gainStart[index] = silent ? 0.0f : gainAtStart;
        gainEnd[index] = silent ? 0.0f : gainAtEnd;

        useLowpass[index] = !track.modRack.bypass
                            && rackRoutesTo(track.modRack, ModTarget::lowpass);
        useDrive[index] = !track.modRack.bypass
                          && rackRoutesTo(track.modRack, ModTarget::drive);

        const float cutoffStart = juce::jlimit(80.0f, 20000.0f,
                                               track.lowpass.load()
                                                   * std::pow(2.0f, modLowpassStart * 4.0f));
        const float cutoffEnd = juce::jlimit(80.0f, 20000.0f,
                                             track.lowpass.load()
                                                 * std::pow(2.0f, modLowpassEnd * 4.0f));
        lowpassStart[index] = 1.0f - std::exp(-juce::MathConstants<float>::twoPi * cutoffStart
                                              / static_cast<float>(currentSampleRate));
        lowpassEnd[index] = 1.0f - std::exp(-juce::MathConstants<float>::twoPi * cutoffEnd
                                            / static_cast<float>(currentSampleRate));
        driveStart[index] = juce::jlimit(0.0f, 1.0f, track.drive.load() + modDriveStart);
        driveEnd[index] = juce::jlimit(0.0f, 1.0f, track.drive.load() + modDriveEnd);

        const double angleStart = (static_cast<double>(panAtStart) + 1.0)
                                  * juce::MathConstants<double>::pi * 0.25;
        const double angleEnd = (static_cast<double>(panAtEnd) + 1.0)
                                * juce::MathConstants<double>::pi * 0.25;
        panStart[index] = static_cast<float>(angleStart);
        panEnd[index] = static_cast<float>(angleEnd);

        if (track.instrumentPlugin != nullptr && !hasAraInstrument)
            scheduleInstrumentMidi(index, track, beatAtStart, beatsPerSample, numSamples, running);

        if (running)
        {
            const int type = instrumentIndex(track.instrument);
            const bool hostedInstrument = track.instrumentPlugin != nullptr
                                          && !track.instrument.equalsIgnoreCase("Audio");

            for (const auto& clip : track.clips)
            {
                if (clip.start >= beatAtStart + numSamples * beatsPerSample + 0.3
                    || clip.start + clip.length < beatAtStart - 0.3)
                    continue;

                if (clip.isAudio())
                {
                    // ARA plug-ins render their audio clips themselves.
                    if (!araRendered[index] && !hostedInstrument && clip.audioBuffer != nullptr
                        && activeAudioCount < 64)
                        activeAudio[activeAudioCount++] = { &clip, index };
                }
                else
                {
                    if (hostedInstrument)
                        continue;

                    for (const auto& note : clip.notes)
                    {
                        const double noteEnd = note.start + note.length;

                        if (note.start >= beatAtStart + numSamples * beatsPerSample + 0.3
                            || noteEnd < beatAtStart - 0.3)
                            continue;

                        if (activeCount >= 512)
                            continue;

                        ActiveNote& active = activeNotes[activeCount++];
                        active.note = &note;
                        active.track = &track;
                        active.trackIndex = index;
                        active.instrument = type;
                        active.frequency = midiToHz(note.pitch);
                    }
                }
            }
        }
    }

    // Hosted instruments render their own output from the scheduled MIDI events.
    for (int index = 0; index < trackCount; ++index)
    {
        auto& track = *project.tracks[static_cast<size_t>(index)];

        if (track.instrumentPlugin == nullptr || track.instrument.equalsIgnoreCase("Audio")
            || dynamic_cast<AraPluginInstance*>(track.instrumentPlugin.get()) != nullptr)
            continue;

        auto& midi = instrumentMidi[static_cast<size_t>(index)];

        if (!running && midi.isEmpty())
            continue;

        auto& buffer = trackBuffers[static_cast<size_t>(index)];
        buffer.clear();
        juce::AudioBuffer<float> view(buffer.getArrayOfWritePointers(), 2, numSamples);
        track.instrumentPlugin->processBlock(view, midi);
    }

    // ARA plug-ins render their audio clips (and editor previews) before the fader strip.
    for (int index = 0; index < trackCount; ++index)
    {
        auto& track = *project.tracks[static_cast<size_t>(index)];

        if (!araRendered[index])
            continue;

        auto* araEffect = dynamic_cast<AraPluginInstance*>(track.plugin.get());
        auto* araInstrument = dynamic_cast<AraPluginInstance*>(track.instrumentPlugin.get());
        auto* ara = araEffect != nullptr ? araEffect : araInstrument;

        if (ara == nullptr)
            continue;

        ara->setTransport(beatAtStart, bpm, project.beatsPerBar.load(), running,
                          project.loopEnabled.load(), project.loopStart.load(),
                          project.loopEnd.load(), currentSampleRate);

        auto& buffer = trackBuffers[static_cast<size_t>(index)];
        buffer.clear();
        juce::AudioBuffer<float> view(buffer.getArrayOfWritePointers(), 2, numSamples);
        pluginMidi.clear();
        ara->processBlock(view, pluginMidi);
    }

    float trackPeak[maxTracks] {};
    float blockPeak = 0.0f;

    const float masterTarget = project.masterGain.load();
    const float masterStart = masterGainState;

    for (int sample = 0; sample < numSamples; ++sample)
    {
        const double beatNow = beatAtStart + sample * beatsPerSample;
        const float ramp = static_cast<float>(sample) / static_cast<float>(numSamples);

        if (running)
        {
            for (int i = 0; i < activeCount; ++i)
            {
                const ActiveNote& active = activeNotes[i];
                const Note& note = *active.note;
                const int trackIndex = active.trackIndex;

                if (beatNow < note.start || beatNow > note.start + note.length + 0.3)
                    continue;

                const double noteTime = (beatNow - note.start) * secondsPerBeat;
                const double noteLength = note.length * secondsPerBeat;
                double envelope = 1.0;

                if (noteTime < 0.004)
                    envelope = noteTime / 0.004;

                if (noteTime > noteLength)
                    envelope *= std::exp(-(noteTime - noteLength) * 22.0);

                if (envelope <= 0.0005)
                    continue;

                double value;

                if (active.instrument == 0)
                {
                    value = drumVoice(note.pitch, noteTime, note.pitch * 13 + 7);
                }
                else
                {
                    const double phase = juce::MathConstants<double>::twoPi
                                         * active.frequency * noteTime;
                    value = oscillator(active.instrument, phase, noteTime, active.frequency);
                }

                const float amplitude = static_cast<float>(value * envelope
                                                           * (0.12 + note.velocity * 0.34));
                auto& buffer = trackBuffers[static_cast<size_t>(trackIndex)];
                buffer.addSample(0, sample, amplitude);
                buffer.addSample(1, sample, amplitude);
            }

            for (int i = 0; i < activeAudioCount; ++i)
            {
                const auto& active = activeAudio[i];
                const auto& clip = *active.clip;
                const double relative = beatNow - clip.start;

                if (relative < 0.0 || relative >= clip.length || clip.audioBuffer == nullptr)
                    continue;

                const double position = relative * secondsPerBeat * clip.audioSampleRate;

                auto& buffer = trackBuffers[static_cast<size_t>(active.trackIndex)];
                buffer.addSample(0, sample, static_cast<float>(readSample(*clip.audioBuffer, 0, position)));
                buffer.addSample(1, sample, static_cast<float>(readSample(*clip.audioBuffer, 1, position)));
            }
        }

        // Mix the track bus with gain, pan and automation.
        for (int index = 0; index < trackCount; ++index)
        {
            const float gain = gainStart[index] + (gainEnd[index] - gainStart[index]) * ramp;
            const double angle = panStart[index] + (panEnd[index] - panStart[index]) * ramp;
            const double leftPan = std::cos(angle);
            const double rightPan = std::sin(angle);
            auto& buffer = trackBuffers[static_cast<size_t>(index)];

            float left = buffer.getSample(0, sample) * gain * static_cast<float>(leftPan);
            float right = buffer.getSample(1, sample) * gain * static_cast<float>(rightPan);

            if (useLowpass[index])
            {
                const float coefficient = lowpassStart[index]
                                          + (lowpassEnd[index] - lowpassStart[index]) * ramp;
                lowpassState[index][0] += coefficient * (left - lowpassState[index][0]);
                lowpassState[index][1] += coefficient * (right - lowpassState[index][1]);
                left = lowpassState[index][0];
                right = lowpassState[index][1];
            }

            if (useDrive[index])
            {
                const float drive = driveStart[index] + (driveEnd[index] - driveStart[index]) * ramp;
                const float driveGain = 1.0f + drive * 8.0f;
                left = std::tanh(left * driveGain) / driveGain;
                right = std::tanh(right * driveGain) / driveGain;
            }

            buffer.setSample(0, sample, left);
            buffer.setSample(1, sample, right);
            trackPeak[index] = juce::jmax(trackPeak[index], std::abs(left), std::abs(right));
        }
    }

    // Audio inserts work on the complete track buffer.
    for (int index = 0; index < trackCount; ++index)
    {
        auto& track = *project.tracks[static_cast<size_t>(index)];

        if (track.plugin != nullptr
            && dynamic_cast<AraPluginInstance*>(track.plugin.get()) == nullptr)
        {
            pluginMidi.clear();
            juce::AudioBuffer<float> view(
                trackBuffers[static_cast<size_t>(index)].getArrayOfWritePointers(), 2, numSamples);
            track.plugin->processBlock(view, pluginMidi);
        }
    }

    double masterLeft = 0.0;
    double masterRight = 0.0;
    double clickAccumulator = 0.0;

    for (int sample = 0; sample < numSamples; ++sample)
    {
        masterLeft = 0.0;
        masterRight = 0.0;

        for (int index = 0; index < trackCount; ++index)
        {
            auto& buffer = trackBuffers[static_cast<size_t>(index)];
            masterLeft += buffer.getSample(0, sample);
            masterRight += buffer.getSample(1, sample);
        }

        const double beatNow = beatAtStart + sample * beatsPerSample;

        if (running && metronomeOn && clickLevel > 0.0001f)
        {
            if (std::floor(beatNow) > std::floor(previousBeat))
            {
                clickTime = 0.0;
                const int barBeat = static_cast<int>(std::floor(beatNow))
                                    % juce::jmax(1, project.beatsPerBar.load());
                clickFrequency = barBeat == 0 ? 1560.0 : 1080.0;
            }

            previousBeat = beatNow;

            if (clickTime >= 0.0)
            {
                const double frequency = clickSound == 1 ? clickFrequency * 0.72
                                         : clickSound == 2 ? clickFrequency * 0.55
                                                           : clickFrequency;
                const double decay = clickSound == 2 ? 26.0 : clickSound == 1 ? 90.0 : 60.0;
                const double envelope = clickLevel * 0.22 * std::exp(-clickTime * decay);
                double wave = std::sin(juce::MathConstants<double>::twoPi * frequency * clickTime);

                if (clickSound == 1)
                    wave += 0.45 * std::sin(juce::MathConstants<double>::twoPi * frequency * 2.0 * clickTime);
                else if (clickSound == 2)
                    wave = wave >= 0.0 ? 0.55 : -0.55;

                clickAccumulator = wave * envelope;
                clickTime += 1.0 / currentSampleRate;

                if (clickTime > 0.14)
                    clickTime = -1.0;
            }
            else
            {
                clickAccumulator = 0.0;
            }
        }
        else
        {
            clickTime = -1.0;
            previousBeat = beatNow;
        }

        const float masterGain = masterStart + (masterTarget - masterStart)
                                                    * (static_cast<float>(sample)
                                                       / static_cast<float>(numSamples));
        double left = (masterLeft + clickAccumulator) * masterGain;
        double right = (masterRight + clickAccumulator) * masterGain;

        left = left / (1.0 + std::abs(left));
        right = right / (1.0 + std::abs(right));

        if (numOutputChannels == 1)
        {
            outputChannelData[0][sample] = static_cast<float>((left + right) * 0.5);
        }
        else
        {
            outputChannelData[0][sample] = static_cast<float>(left);
            outputChannelData[1][sample] = static_cast<float>(right);

            for (int channel = 2; channel < numOutputChannels; ++channel)
                if (outputChannelData[channel] != nullptr)
                    outputChannelData[channel][sample] = 0.0f;
        }

        blockPeak = juce::jmax(blockPeak, juce::jmax(static_cast<float>(std::abs(left)),
                                                     static_cast<float>(std::abs(right))));
    }

    masterGainState = masterTarget;

    for (int index = 0; index < trackCount; ++index)
        project.tracks[static_cast<size_t>(index)]->peak.store(trackPeak[index]);

    project.masterPeak.store(blockPeak);

    if (running)
    {
        double next = beatAtStart + numSamples * beatsPerSample;
        const double end = project.lengthBeats();

        if (next >= end)
        {
            next = end;
            playing.store(false);
        }

        positionBeats.store(next);
    }
}
} // namespace tandem
