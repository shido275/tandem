#pragma once

#include <JuceHeader.h>
#include <mutex>
#include "Model.h"

namespace tandem
{
/** Hosts an ARA-capable VST3 or AU plug-in together with its ARA document.

    The wrapper keeps the companion plug-in instance and an ARA document controller.
    The document is built from the audio clips of the track that owns the plug-in, so
    the plug-in can analyse the clips and render edited audio back through processBlock.
*/
class AraPluginInstance final : public juce::AudioPluginInstance,
                                public juce::AudioPlayHead
{
public:
    static std::shared_ptr<AraPluginInstance> create(std::unique_ptr<juce::AudioPluginInstance> inner,
                                                     const juce::String& trackName,
                                                     const std::vector<Clip>& clips,
                                                     double bpm,
                                                     int beatsPerBar,
                                                     double sampleRate,
                                                     int blockSize,
                                                     juce::String& error);

    ~AraPluginInstance() override;

    /** Updates the transport information that the ARA plug-in reads while it renders. */
    void setTransport(double startBeat,
                      double bpm,
                      int beatsPerBar,
                      bool playing,
                      bool looping,
                      double loopStartBeat,
                      double loopEndBeat,
                      double sampleRate);

    /** Rebuilds the ARA document when the audio clips, tempo, meter or format changed.
        Returns true when the document was rebuilt.
    */
    bool updateForProject(const std::vector<Clip>& clips,
                          double bpm,
                          int beatsPerBar,
                          double sampleRate,
                          int blockSize);

    // AudioPlayHead
    juce::Optional<juce::AudioPlayHead::PositionInfo> getPosition() const override;

    // AudioPluginInstance
    const juce::String getName() const override;
    juce::StringArray getAlternateDisplayNames() const override;
    double getTailLengthSeconds() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;
    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;
    void getCurrentProgramStateInformation(juce::MemoryBlock& destData) override;
    void setCurrentProgramStateInformation(const void* data, int sizeInBytes) override;
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void memoryWarningReceived() override;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;
    void processBlock(juce::AudioBuffer<double>& buffer, juce::MidiBuffer& midiMessages) override;
    void processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;
    void processBlockBypassed(juce::AudioBuffer<double>& buffer, juce::MidiBuffer& midiMessages) override;
    bool supportsDoublePrecisionProcessing() const override;
    bool supportsMPE() const override;
    bool isMidiEffect() const override;
    void reset() override;
    void setNonRealtime(bool isNonRealtime) noexcept override;
    void refreshParameterList() override;
    void numChannelsChanged() override;
    void numBusesChanged() override;
    void processorLayoutsChanged() override;
    void setPlayHead(juce::AudioPlayHead* newPlayHead) override;
    void updateTrackProperties(const TrackProperties& properties) override;
    bool isBusesLayoutSupported(const BusesLayout& layout) const override;
    bool canAddBus(bool isInput) const override;
    bool canRemoveBus(bool isInput) const override;
    void fillInPluginDescription(juce::PluginDescription& description) const override;

private:
    explicit AraPluginInstance(std::unique_ptr<juce::AudioPluginInstance> inner);

    void matchBuses(bool isInput);

    juce::SpinLock processingLock;
    mutable std::mutex editorMutex;
    std::unique_ptr<juce::AudioPluginInstance> inner;
    struct Impl;
    std::unique_ptr<Impl> impl;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AraPluginInstance)
};
} // namespace tandem
