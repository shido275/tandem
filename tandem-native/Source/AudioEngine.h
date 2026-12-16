#pragma once

#include <JuceHeader.h>
#include <array>
#include <mutex>
#include <optional>
#include "Model.h"

namespace tandem
{
class AudioEngine final : public juce::AudioIODeviceCallback
{
public:
    struct RecordingResult
    {
        juce::File file;
        double startBeat = 0.0;
        int trackIndex = -1;
    };

    explicit AudioEngine(Project& projectToUse);
    ~AudioEngine() override;

    juce::AudioDeviceManager& devices() { return deviceManager; }

    juce::String openDefaultDevice();
    void shutdown();
    void preparePlugins();

    void play(double fromBeat);
    void stop();
    void togglePlay();
    void seek(double beat);
    void rewind();

    bool isPlaying() const { return playing.load(); }
    double position() const { return positionBeats.load(); }
    double getSampleRate() const { return currentSampleRate; }
    int getBlockSize() const { return currentBlockSize; }
    juce::String getLastError() const { return lastError; }

    bool startRecording(juce::String& error);
    void stopRecording();
    bool isRecording() const { return recording.load(); }
    std::optional<RecordingResult> takeRecordingResult();
    float getInputPeak() const { return inputPeak.load(); }

    void audioDeviceIOCallbackWithContext(const float* const* inputChannelData,
                                          int numInputChannels,
                                          float* const* outputChannelData,
                                          int numOutputChannels,
                                          int numSamples,
                                          const juce::AudioIODeviceCallbackContext& context) override;
    void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;

private:
    struct ActiveNote
    {
        const Note* note = nullptr;
        const Track* track = nullptr;
        int trackIndex = 0;
        int instrument = 2;
        double frequency = 440.0;
    };

    struct ActiveAudioClip
    {
        const Clip* clip = nullptr;
        int trackIndex = 0;
    };

    static double midiToHz(int pitch)
    {
        return 440.0 * std::pow(2.0, (pitch - 69) / 12.0);
    }

    static float automationValue(const std::vector<AutomationPoint>& points,
                                 double beat,
                                 float fallback);

    void captureInput(const float* const* inputChannelData, int numInputChannels, int numSamples);
    void resetPlaybackState();
    void scheduleInstrumentMidi(int trackIndex, Track& track, double beatAtStart,
                                double beatsPerSample, int numSamples, bool running);

    Project& project;
    juce::AudioDeviceManager deviceManager;
    std::atomic<double> positionBeats { 0.0 };
    std::atomic<bool> playing { false };
    double currentSampleRate = 44100.0;
    int currentBlockSize = 512;
    juce::String lastError;

    float trackGainState[maxTracks] {};
    float lowpassState[maxTracks][2] {};
    float masterGainState = 0.8f;

    double clickTime = -1.0;
    double clickFrequency = 1080.0;
    double previousBeat = -1.0;

    ActiveNote activeNotes[512];
    int activeCount = 0;
    ActiveAudioClip activeAudio[64];
    int activeAudioCount = 0;

    std::array<juce::AudioBuffer<float>, maxTracks> trackBuffers;
    juce::MidiBuffer pluginMidi;
    std::array<juce::MidiBuffer, maxTracks> instrumentMidi;
    std::array<bool, maxTracks> instrumentCursorValid {};
    std::array<double, maxTracks> instrumentCursorBeat {};

    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> recordWriter;
    juce::TimeSliceThread recordThread { "Tandem recorder" };
    std::atomic<bool> recording { false };
    std::atomic<float> inputPeak { 0.0f };
    double recordStartBeat = 0.0;
    int recordTrackIndex = -1;
    juce::File recordFile;
    std::mutex recordingMutex;
    std::optional<RecordingResult> recordingResult;
};
} // namespace tandem
