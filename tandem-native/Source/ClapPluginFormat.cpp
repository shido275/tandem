#include "ClapPluginFormat.h"
#include <clap/clap.h>
#include <algorithm>
#include <cstring>
#include <set>
#include <thread>
#include <vector>

namespace tandem
{
namespace
{
juce::CriticalSection clapModuleLock;
thread_local bool clapAudioThread = false;

struct AudioThreadScope
{
    AudioThreadScope() : previous(clapAudioThread) { clapAudioThread = true; }
    ~AudioThreadScope() { clapAudioThread = previous; }
    bool previous;
};

juce::File binaryFileFor(const juce::File& pluginFile)
{
#if JUCE_MAC
    if (pluginFile.isDirectory())
    {
        const auto macos = pluginFile.getChildFile("Contents/MacOS");
        const auto files = macos.findChildFiles(juce::File::findFiles, false);

        if (!files.isEmpty())
            return files.getReference(0);
    }
#endif
    return pluginFile;
}

struct ClapModule
{
    juce::DynamicLibrary library;
    const clap_plugin_entry_t* entry = nullptr;
    bool initialised = false;

    bool open(const juce::File& pluginFile)
    {
        const auto binary = binaryFileFor(pluginFile);

        if (!library.open(binary.getFullPathName()))
            return false;

        entry = static_cast<const clap_plugin_entry_t*>(library.getFunction("clap_entry"));

        if (entry == nullptr || !clap_version_is_compatible(entry->clap_version)
            || entry->init == nullptr || entry->deinit == nullptr || entry->get_factory == nullptr)
        {
            entry = nullptr;
            library.close();
            return false;
        }

        {
            const juce::ScopedLock lock(clapModuleLock);

            if (!entry->init(pluginFile.getFullPathName().toRawUTF8()))
            {
                entry = nullptr;
                library.close();
                return false;
            }
        }

        initialised = true;
        return true;
    }

    void close()
    {
        if (initialised && entry != nullptr)
        {
            const juce::ScopedLock lock(clapModuleLock);
            entry->deinit();
        }

        initialised = false;
        entry = nullptr;
        library.close();
    }

    ClapModule() = default;
    ~ClapModule() { close(); }

    JUCE_DECLARE_NON_COPYABLE(ClapModule)
};

int uniqueIdForDescriptor(const clap_plugin_descriptor_t& descriptor)
{
    return descriptor.id != nullptr ? juce::String::fromUTF8(descriptor.id).hashCode() : 0;
}

bool descriptorIsInstrument(const clap_plugin_descriptor_t& descriptor)
{
    if (descriptor.features == nullptr)
        return false;

    for (int index = 0; descriptor.features[index] != nullptr; ++index)
    {
        const juce::String feature = juce::String::fromUTF8(descriptor.features[index]);

        if (feature == CLAP_PLUGIN_FEATURE_INSTRUMENT || feature == CLAP_PLUGIN_FEATURE_SYNTHESIZER
            || feature == CLAP_PLUGIN_FEATURE_SAMPLER || feature == CLAP_PLUGIN_FEATURE_DRUM
            || feature == CLAP_PLUGIN_FEATURE_DRUM_MACHINE)
            return true;
    }

    return false;
}

const clap_plugin_factory_t* getFactory(const ClapModule& module)
{
    if (module.entry == nullptr || module.entry->get_factory == nullptr)
        return nullptr;

    return static_cast<const clap_plugin_factory_t*>(
        module.entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
}

struct ClapPortInfo
{
    uint32_t channelCount = 0;
    juce::String name;
};

struct PendingParameter
{
    clap_id id = CLAP_INVALID_ID;
    void* cookie = nullptr;
    double value = 0.0;
};

struct StoredEvent
{
    union
    {
        clap_event_header_t header;
        clap_event_note_t note;
        clap_event_midi_t midi;
        clap_event_param_value_t param;
    };
};

struct EventContext
{
    std::vector<StoredEvent>* events = nullptr;
};

uint32_t CLAP_ABI inputEventsSize(const clap_input_events_t* list)
{
    auto* context = static_cast<EventContext*>(list->ctx);
    return context != nullptr && context->events != nullptr
               ? static_cast<uint32_t>(context->events->size())
               : 0;
}

const clap_event_header_t* CLAP_ABI inputEventsGet(const clap_input_events_t* list, uint32_t index)
{
    auto* context = static_cast<EventContext*>(list->ctx);

    if (context == nullptr || context->events == nullptr || index >= context->events->size())
        return nullptr;

    return &(*context->events)[index].header;
}

bool CLAP_ABI outputEventsTryPush(const clap_output_events_t*, const clap_event_header_t*)
{
    return true;
}

int64_t CLAP_ABI stateWrite(const clap_ostream_t* stream, const void* buffer, uint64_t size)
{
    auto* output = static_cast<juce::MemoryOutputStream*>(stream->ctx);

    if (output == nullptr)
        return -1;

    return output->write(buffer, static_cast<size_t>(size)) ? static_cast<int64_t>(size) : -1;
}

struct StateReader
{
    const char* data = nullptr;
    size_t size = 0;
    size_t position = 0;
};

int64_t CLAP_ABI stateRead(const clap_istream_t* stream, void* buffer, uint64_t size)
{
    auto* reader = static_cast<StateReader*>(stream->ctx);

    if (reader == nullptr || buffer == nullptr)
        return -1;

    const size_t remaining = reader->position < reader->size ? reader->size - reader->position : 0;
    const size_t amount = static_cast<size_t>(std::min<uint64_t>(size, remaining));

    if (amount > 0)
    {
        std::memcpy(buffer, reader->data + reader->position, amount);
        reader->position += amount;
    }

    return static_cast<int64_t>(amount);
}

class ClapPluginInstance;

class ClapParameter final : public juce::HostedAudioProcessorParameter
{
public:
    ClapParameter(ClapPluginInstance& ownerToUse,
                  clap_id idToUse,
                  const juce::String& nameToUse,
                  double minimum,
                  double maximum,
                  double defaultValueToUse,
                  double currentValue,
                  uint32_t flagsToUse,
                  void* cookieToUse);

    juce::String getParameterID() const override;
    float getValue() const override;
    void setValue(float newValue) override;
    float getDefaultValue() const override;
    juce::String getName(int maximumStringLength) const override;
    juce::String getLabel() const override;
    juce::String getText(float normalisedValue, int maximumStringLength) const override;
    float getValueForText(const juce::String& text) const override;
    bool isAutomatable() const override { return (flags & CLAP_PARAM_IS_AUTOMATABLE) != 0; }
    bool isDiscrete() const override { return (flags & CLAP_PARAM_IS_STEPPED) != 0; }
    int getNumSteps() const override;

    void setFromPlugin(double plainValue);

    clap_id paramId = CLAP_INVALID_ID;
    void* cookie = nullptr;

private:
    double plainFromNormalized(float normalised) const;
    float normalizedFromPlain(double plain) const;

    ClapPluginInstance& owner;
    juce::String name;
    double minValue = 0.0;
    double maxValue = 1.0;
    double defaultValue = 0.0;
    uint32_t flags = 0;
    std::atomic<float> normalized { 0.0f };
};

class ClapPluginInstance final : public juce::AudioPluginInstance
{
public:
    ClapPluginInstance(const juce::PluginDescription& descriptionToUse,
                       double initialSampleRate,
                       int initialBufferSize)
        : juce::AudioPluginInstance(descriptionToUse.isInstrument
                                        ? BusesProperties().withOutput(
                                              "Output", juce::AudioChannelSet::stereo(), true)
                                        : BusesProperties()
                                              .withInput("Input", juce::AudioChannelSet::stereo(), true)
                                              .withOutput("Output", juce::AudioChannelSet::stereo(),
                                                          true)),
          description(descriptionToUse),
          mainThreadId(std::this_thread::get_id())
    {
        setupHostCallbacks();

        const juce::File pluginFile(description.fileOrIdentifier);

        if (!module.open(pluginFile))
        {
            errorMessage = "The CLAP library could not be loaded.";
            return;
        }

        auto* factory = getFactory(module);

        if (factory == nullptr || factory->get_plugin_count == nullptr
            || factory->get_plugin_descriptor == nullptr || factory->create_plugin == nullptr)
        {
            errorMessage = "The CLAP plug-in factory is not available.";
            return;
        }

        const clap_plugin_descriptor_t* chosen = nullptr;
        const uint32_t count = factory->get_plugin_count(factory);

        for (uint32_t index = 0; index < count; ++index)
        {
            const auto* candidate = factory->get_plugin_descriptor(factory, index);

            if (candidate == nullptr || candidate->id == nullptr)
                continue;

            const auto candidateName = candidate->name != nullptr
                                           ? juce::String::fromUTF8(candidate->name)
                                           : juce::String();

            if (candidateName == description.name
                && (description.uniqueId == 0
                    || uniqueIdForDescriptor(*candidate) == description.uniqueId))
            {
                chosen = candidate;
                break;
            }
        }

        if (chosen == nullptr)
        {
            errorMessage = "The CLAP plug-in was not found in its library.";
            return;
        }

        descriptorId = chosen->id;
        plugin = factory->create_plugin(factory, &host, descriptorId.toRawUTF8());

        if (plugin == nullptr)
        {
            errorMessage = "The CLAP plug-in could not be created.";
            return;
        }

        if (plugin->init == nullptr || !plugin->init(plugin))
        {
            if (plugin->destroy != nullptr)
                plugin->destroy(plugin);

            plugin = nullptr;
            errorMessage = "The CLAP plug-in could not be initialised.";
            return;
        }

        audioPortsExt = static_cast<const clap_plugin_audio_ports_t*>(
            plugin->get_extension(plugin, CLAP_EXT_AUDIO_PORTS));
        notePortsExt = static_cast<const clap_plugin_note_ports_t*>(
            plugin->get_extension(plugin, CLAP_EXT_NOTE_PORTS));
        paramsExt = static_cast<const clap_plugin_params_t*>(
            plugin->get_extension(plugin, CLAP_EXT_PARAMS));
        stateExt = static_cast<const clap_plugin_state_t*>(
            plugin->get_extension(plugin, CLAP_EXT_STATE));
        latencyExt = static_cast<const clap_plugin_latency_t*>(
            plugin->get_extension(plugin, CLAP_EXT_LATENCY));
        tailExt = static_cast<const clap_plugin_tail_t*>(
            plugin->get_extension(plugin, CLAP_EXT_TAIL));

        if (audioPortsExt != nullptr && audioPortsExt->count != nullptr
            && audioPortsExt->get != nullptr)
        {
            const uint32_t inputs = audioPortsExt->count(plugin, true);
            const uint32_t outputs = audioPortsExt->count(plugin, false);
            inputPorts.resize(inputs);
            outputPorts.resize(outputs);

            for (uint32_t index = 0; index < inputs; ++index)
            {
                clap_audio_port_info_t info {};
                inputPorts[index].channelCount =
                    audioPortsExt->get(plugin, index, true, &info) ? info.channel_count : 0;
                inputPorts[index].name = juce::String::fromUTF8(info.name);
            }

            for (uint32_t index = 0; index < outputs; ++index)
            {
                clap_audio_port_info_t info {};
                outputPorts[index].channelCount =
                    audioPortsExt->get(plugin, index, false, &info) ? info.channel_count : 0;
                outputPorts[index].name = juce::String::fromUTF8(info.name);
            }
        }

        if (notePortsExt != nullptr && notePortsExt->count != nullptr)
        {
            noteInputPorts = static_cast<int>(notePortsExt->count(plugin, true));
            noteOutputPorts = static_cast<int>(notePortsExt->count(plugin, false));
        }

        buildParameters();
        prepare(initialSampleRate, initialBufferSize);
        ready = true;
    }

    ~ClapPluginInstance() override
    {
        releaseResources();

        if (plugin != nullptr)
        {
            if (plugin->destroy != nullptr)
                plugin->destroy(plugin);

            plugin = nullptr;
        }

        module.close();
    }

    bool isReady() const { return ready; }
    juce::String getErrorMessage() const { return errorMessage; }
    bool isMainThread() const { return std::this_thread::get_id() == mainThreadId; }
    bool isAudioThread() const { return clapAudioThread; }

    const void* getHostExtension(const char* extensionId)
    {
        if (extensionId == nullptr)
            return nullptr;

        const auto matches = [extensionId](const char* id)
        { return std::strcmp(extensionId, id) == 0; };

        if (matches(CLAP_EXT_THREAD_CHECK))
            return &threadCheck;

        if (matches(CLAP_EXT_LOG))
            return &hostLog;

        if (matches(CLAP_EXT_AUDIO_PORTS))
            return &hostAudioPorts;

        if (matches(CLAP_EXT_NOTE_PORTS))
            return &hostNotePorts;

        if (matches(CLAP_EXT_PARAMS))
            return &hostParams;

        if (matches(CLAP_EXT_LATENCY))
            return &hostLatency;

        if (matches(CLAP_EXT_TAIL))
            return &hostTail;

        if (matches(CLAP_EXT_STATE))
            return &hostState;

        return nullptr;
    }

    void requestParamRescan() { needsParameterRefresh.store(true); }
    void requestParamClear() {}
    void requestParamFlush() { needsParameterFlush.store(true); }
    void requestLatencyRefresh() { refreshLatency(); }
    void requestTailRefresh() { refreshTail(); }
    void markStateDirty() { stateDirty.store(true); }

    void refreshLatency()
    {
        if (plugin != nullptr && latencyExt != nullptr && latencyExt->get != nullptr && active.load())
            setLatencySamples(static_cast<int>(latencyExt->get(plugin)));
    }

    void refreshTail()
    {
        if (plugin != nullptr && tailExt != nullptr && tailExt->get != nullptr)
            tailSamples.store(static_cast<int64_t>(tailExt->get(plugin)));
    }

    void queueParameterChange(clap_id id, void* cookie, double plainValue)
    {
        std::vector<PendingParameter> toFlush;

        {
            const juce::ScopedLock lock(parameterLock);
            pendingParameters.push_back({ id, cookie, plainValue });

            if (!active.load() && isMainThread())
                toFlush.swap(pendingParameters);
        }

        if (!toFlush.empty())
            flushParameters(toFlush);
    }

    void flushPendingParametersIfIdle()
    {
        if (!isMainThread() || processingStarted.load())
            return;

        std::vector<PendingParameter> toFlush;

        {
            const juce::ScopedLock lock(parameterLock);
            toFlush.swap(pendingParameters);
        }

        if (!toFlush.empty() && paramsExt != nullptr && paramsExt->flush != nullptr)
            flushParameters(toFlush);
    }

    juce::String formatParameter(clap_id id, double plainValue, int maximumStringLength) const
    {
        if (paramsExt != nullptr && paramsExt->value_to_text != nullptr && plugin != nullptr)
        {
            char buffer[256] = {};

            if (paramsExt->value_to_text(plugin, id, plainValue, buffer, sizeof(buffer)))
                return juce::String::fromUTF8(buffer).substring(0, maximumStringLength);
        }

        return juce::String(plainValue).substring(0, maximumStringLength);
    }

    double parseParameter(clap_id id, const juce::String& text, double fallback) const
    {
        if (paramsExt != nullptr && paramsExt->text_to_value != nullptr && plugin != nullptr)
        {
            double value = fallback;

            if (paramsExt->text_to_value(plugin, id, text.toRawUTF8(), &value))
                return value;
        }

        return text.getDoubleValue();
    }

    void refreshParameterValues()
    {
        if (paramsExt == nullptr || paramsExt->get_value == nullptr || plugin == nullptr)
            return;

        for (auto* parameter : getParameters())
            if (auto* clapParameter = dynamic_cast<ClapParameter*>(parameter))
            {
                double value = 0.0;

                if (paramsExt->get_value(plugin, clapParameter->paramId, &value))
                    clapParameter->setFromPlugin(value);
            }
    }

    void buildParameters()
    {
        if (paramsExt == nullptr || paramsExt->count == nullptr || paramsExt->get_info == nullptr
            || plugin == nullptr)
            return;

        const uint32_t count = paramsExt->count(plugin);

        for (uint32_t index = 0; index < count; ++index)
        {
            clap_param_info_t info {};

            if (!paramsExt->get_info(plugin, index, &info))
                continue;

            if ((info.flags & CLAP_PARAM_IS_HIDDEN) != 0)
                continue;

            double value = info.default_value;

            if (paramsExt->get_value != nullptr)
                paramsExt->get_value(plugin, info.id, &value);

            addHostedParameter(std::make_unique<ClapParameter>(
                *this, info.id, juce::String::fromUTF8(info.name).trim(),
                info.min_value, info.max_value, info.default_value, value, info.flags,
                info.cookie));
        }
    }

    //==============================================================================
    const juce::String getName() const override { return description.name; }

    void prepareToPlay(double sampleRateToUse, int maximumExpectedSamplesPerBlock) override
    {
        if (plugin == nullptr)
            return;

        if (active.load())
            releaseResources();

        prepare(sampleRateToUse, maximumExpectedSamplesPerBlock);
    }

    void releaseResources() override
    {
        if (plugin == nullptr)
            return;

        if (processingStarted.exchange(false))
            if (plugin->stop_processing != nullptr)
                plugin->stop_processing(plugin);

        if (active.exchange(false))
            if (plugin->deactivate != nullptr)
                plugin->deactivate(plugin);

        activeNotes.clear();
    }

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        if (plugin == nullptr || !active.load() || buffer.getNumSamples() < 1)
            return;

        if (!processingStarted.load())
        {
            if (plugin->start_processing == nullptr || !plugin->start_processing(plugin))
                return;

            processingStarted.store(true);
        }

        if (needsParameterRefresh.exchange(false))
            refreshParameterValues();

        std::vector<PendingParameter> pending;
        needsParameterFlush.store(false);

        {
            const juce::ScopedLock lock(parameterLock);
            pending.swap(pendingParameters);
        }

        AudioThreadScope audioThreadScope;
        const int numSamples = buffer.getNumSamples();
        int position = 0;
        bool firstChunk = true;

        while (position < numSamples)
        {
            const int chunk = juce::jmin(numSamples - position,
                                         static_cast<int>(maxFrames > 0 ? maxFrames : 1024));
            processChunk(buffer, midi, position, chunk, firstChunk ? pending : emptyPending);
            firstChunk = false;
            position += chunk;
        }
    }

    void processBlock(juce::AudioBuffer<double>& buffer, juce::MidiBuffer& midi) override
    {
        const int numChannels = buffer.getNumChannels();
        const int numSamples = buffer.getNumSamples();
        juce::AudioBuffer<float> temp(numChannels, numSamples);

        for (int channel = 0; channel < numChannels; ++channel)
        {
            const auto* source = buffer.getReadPointer(channel);
            auto* destination = temp.getWritePointer(channel);

            for (int sample = 0; sample < numSamples; ++sample)
                destination[sample] = static_cast<float>(source[sample]);
        }

        juce::MidiBuffer copy(midi);
        processBlock(temp, copy);

        for (int channel = 0; channel < numChannels; ++channel)
        {
            const auto* source = temp.getReadPointer(channel);
            auto* destination = buffer.getWritePointer(channel);

            for (int sample = 0; sample < numSamples; ++sample)
                destination[sample] = static_cast<double>(source[sample]);
        }
    }

    juce::AudioProcessorEditor* createEditor() override
    {
        return hasEditor() ? new juce::GenericAudioProcessorEditor(*this) : nullptr;
    }

    bool hasEditor() const override { return !getParameters().isEmpty(); }

    bool acceptsMidi() const override { return noteInputPorts > 0 || description.isInstrument; }
    bool producesMidi() const override { return noteOutputPorts > 0; }
    double getTailLengthSeconds() const override
    {
        return sampleRate > 0.0 ? static_cast<double>(tailSamples.load()) / sampleRate : 0.0;
    }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "None"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override
    {
        destData.reset();

        if (plugin == nullptr || stateExt == nullptr || stateExt->save == nullptr)
            return;

        flushPendingParametersIfIdle();

        juce::MemoryOutputStream output;
        clap_ostream_t stream {};
        stream.ctx = &output;
        stream.write = &stateWrite;

        if (stateExt->save(plugin, &stream) && output.getDataSize() > 0)
            destData.replaceAll(output.getData(), output.getDataSize());
    }

    void setStateInformation(const void* data, int sizeInBytes) override
    {
        if (plugin == nullptr || stateExt == nullptr || stateExt->load == nullptr || data == nullptr
            || sizeInBytes <= 0)
            return;

        StateReader reader;
        reader.data = static_cast<const char*>(data);
        reader.size = static_cast<size_t>(sizeInBytes);

        clap_istream_t stream {};
        stream.ctx = &reader;
        stream.read = &stateRead;

        if (stateExt->load(plugin, &stream))
        {
            {
                const juce::ScopedLock lock(parameterLock);
                pendingParameters.clear();
            }

            refreshParameterValues();
            stateDirty.store(false);
        }
    }

    void fillInPluginDescription(juce::PluginDescription& result) const override
    {
        result = description;
    }

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override
    {
        if (layouts.outputBuses.size() != 1
            || layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
            return false;

        if (layouts.inputBuses.size() > 0)
        {
            const auto input = layouts.getMainInputChannelSet();

            if (input != juce::AudioChannelSet::stereo() && !input.isDisabled())
                return false;
        }

        return true;
    }


private:
    void setupHostCallbacks()
    {
        host.clap_version = CLAP_VERSION;
        host.host_data = this;
        host.name = "Tandem";
        host.vendor = "Tandem Audio";
        host.url = "https://tandem.audio";
        host.version = "0.1.0";
        host.get_extension = &hostGetExtensionCallback;
        host.request_restart = &hostRequestRestartCallback;
        host.request_process = &hostRequestProcessCallback;
        host.request_callback = &hostRequestCallbackCallback;

        threadCheck.is_main_thread = &hostThreadIsMainCallback;
        threadCheck.is_audio_thread = &hostThreadIsAudioCallback;

        hostLog.log = &hostLogCallback;

        hostAudioPorts.is_rescan_flag_supported = &hostAudioPortsSupportedCallback;
        hostAudioPorts.rescan = &hostAudioPortsRescanCallback;

        hostNotePorts.supported_dialects = &hostNotePortsDialectsCallback;
        hostNotePorts.rescan = &hostNotePortsRescanCallback;

        hostParams.rescan = &hostParamsRescanCallback;
        hostParams.clear = &hostParamsClearCallback;
        hostParams.request_flush = &hostParamsRequestFlushCallback;

        hostLatency.changed = &hostLatencyChangedCallback;
        hostTail.changed = &hostTailChangedCallback;
        hostState.mark_dirty = &hostStateDirtyCallback;
    }

    void prepare(double sampleRateToUse, int maximumExpectedSamplesPerBlock)
    {
        sampleRate = sampleRateToUse > 0.0 ? sampleRateToUse : 44100.0;
        const int wantedBlock = juce::jmax(1, maximumExpectedSamplesPerBlock);
        maxFrames = static_cast<uint32_t>(juce::jmax(wantedBlock, 1024));

        totalInputChannels = 0;

        for (const auto& port : inputPorts)
            totalInputChannels += port.channelCount;

        totalOutputChannels = 0;

        for (const auto& port : outputPorts)
            totalOutputChannels += port.channelCount;

        inputScratch.setSize(static_cast<int>(juce::jmax(1u, totalInputChannels)),
                             static_cast<int>(maxFrames), false, false, true);
        outputScratch.setSize(static_cast<int>(juce::jmax(1u, totalOutputChannels)),
                              static_cast<int>(maxFrames), false, false, true);

        clapInputBuffers.resize(inputPorts.size());
        clapOutputBuffers.resize(outputPorts.size());
        clapInputPointers.resize(inputPorts.size());
        clapOutputPointers.resize(outputPorts.size());

        for (size_t portIndex = 0; portIndex < inputPorts.size(); ++portIndex)
            clapInputPointers[portIndex].assign(inputPorts[portIndex].channelCount, nullptr);

        for (size_t portIndex = 0; portIndex < outputPorts.size(); ++portIndex)
            clapOutputPointers[portIndex].assign(outputPorts[portIndex].channelCount, nullptr);

        if (plugin == nullptr)
            return;

        if (!plugin->activate(plugin, sampleRate, 1, maxFrames))
            return;

        active.store(true);
        processingStarted.store(false);
        steadyTime = 0;
        activeNotes.clear();
        setLatencySamples(0);
        refreshLatency();
        refreshTail();
    }

    bool flushParameters(std::vector<PendingParameter>& pending)
    {
        if (paramsExt == nullptr || paramsExt->flush == nullptr || plugin == nullptr
            || pending.empty())
            return false;

        std::vector<StoredEvent> events;
        events.reserve(pending.size());

        for (const auto& change : pending)
        {
            StoredEvent event {};
            event.param.header.size = sizeof(clap_event_param_value_t);
            event.param.header.time = 0;
            event.param.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
            event.param.header.type = CLAP_EVENT_PARAM_VALUE;
            event.param.header.flags = 0;
            event.param.param_id = change.id;
            event.param.cookie = change.cookie;
            event.param.note_id = -1;
            event.param.port_index = -1;
            event.param.channel = -1;
            event.param.key = -1;
            event.param.value = change.value;
            events.push_back(event);
        }

        EventContext context { &events };
        clap_input_events_t input {};
        input.ctx = &context;
        input.size = &inputEventsSize;
        input.get = &inputEventsGet;
        clap_output_events_t output {};
        output.ctx = nullptr;
        output.try_push = &outputEventsTryPush;
        paramsExt->flush(plugin, &input, &output);
        return true;
    }

    void appendNoteEvent(std::vector<StoredEvent>& events, uint16_t type, uint32_t time,
                         int channel, int key, double velocity)
    {
        StoredEvent event {};
        event.note.header.size = sizeof(clap_event_note_t);
        event.note.header.time = time;
        event.note.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
        event.note.header.type = type;
        event.note.header.flags = 0;
        event.note.note_id = -1;
        event.note.port_index = 0;
        event.note.channel = static_cast<int16_t>(channel);
        event.note.key = static_cast<int16_t>(key);
        event.note.velocity = velocity;
        events.push_back(event);
    }

    void appendMidiEvent(std::vector<StoredEvent>& events, uint32_t time,
                         const juce::uint8* data, int size)
    {
        if (size < 1 || size > 3)
            return;

        StoredEvent event {};
        event.midi.header.size = sizeof(clap_event_midi_t);
        event.midi.header.time = time;
        event.midi.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
        event.midi.header.type = CLAP_EVENT_MIDI;
        event.midi.header.flags = 0;
        event.midi.port_index = 0;

        for (int index = 0; index < size; ++index)
            event.midi.data[index] = data[index];

        events.push_back(event);
    }

    void processChunk(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi, int chunkStart,
                      int chunkLength, const std::vector<PendingParameter>& pendingParameters)
    {
        if (chunkLength <= 0 || plugin == nullptr)
            return;

        std::vector<StoredEvent> events;
        events.reserve(64);

        if (chunkStart == 0)
        {
            for (const auto& change : pendingParameters)
            {
                StoredEvent event {};
                event.param.header.size = sizeof(clap_event_param_value_t);
                event.param.header.time = 0;
                event.param.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
                event.param.header.type = CLAP_EVENT_PARAM_VALUE;
                event.param.header.flags = 0;
                event.param.param_id = change.id;
                event.param.cookie = change.cookie;
                event.param.note_id = -1;
                event.param.port_index = -1;
                event.param.channel = -1;
                event.param.key = -1;
                event.param.value = change.value;
                events.push_back(event);
            }
        }

        const int chunkEnd = chunkStart + chunkLength;

        for (const auto metadata : midi)
        {
            const int position = metadata.samplePosition;

            if (position < chunkStart || position >= chunkEnd)
                continue;

            const uint32_t time = static_cast<uint32_t>(position - chunkStart);
            const auto message = metadata.getMessage();
            const int channel = juce::jlimit(0, 15, message.getChannel() - 1);

            if (message.isNoteOn())
            {
                const int key = message.getNoteNumber();
                activeNotes.insert({ channel, key });
                appendNoteEvent(events, CLAP_EVENT_NOTE_ON, time, channel, key,
                                message.getFloatVelocity());
            }
            else if (message.isNoteOff(true))
            {
                const int key = message.getNoteNumber();
                activeNotes.erase({ channel, key });
                appendNoteEvent(events, CLAP_EVENT_NOTE_OFF, time, channel, key,
                                message.getVelocity() / 127.0);
            }
            else if (message.isAllNotesOff() || message.isAllSoundOff())
            {
                for (auto it = activeNotes.begin(); it != activeNotes.end();)
                {
                    if (channel == 15 || it->first == channel)
                    {
                        appendNoteEvent(events, CLAP_EVENT_NOTE_OFF, time, it->first, it->second,
                                        0.0);
                        it = activeNotes.erase(it);
                    }
                    else
                    {
                        ++it;
                    }
                }
            }
            else
            {
                appendMidiEvent(events, time, message.getRawData(), message.getRawDataSize());
            }
        }

        EventContext eventContext { &events };
        clap_input_events_t inputEvents {};
        inputEvents.ctx = &eventContext;
        inputEvents.size = &inputEventsSize;
        inputEvents.get = &inputEventsGet;
        clap_output_events_t outputEvents {};
        outputEvents.ctx = nullptr;
        outputEvents.try_push = &outputEventsTryPush;

        uint32_t inputChannelOffset = 0;
        uint32_t outputChannelOffset = 0;
        const int bufferChannels = buffer.getNumChannels();

        for (size_t portIndex = 0; portIndex < inputPorts.size(); ++portIndex)
        {
            const auto channelCount = inputPorts[portIndex].channelCount;
            auto& pointers = clapInputPointers[portIndex];
            pointers.resize(channelCount);

            for (uint32_t channel = 0; channel < channelCount; ++channel)
            {
                auto* destination = inputScratch.getWritePointer(
                    static_cast<int>(inputChannelOffset + channel));

                if (static_cast<int>(inputChannelOffset + channel) < bufferChannels)
                    juce::FloatVectorOperations::copy(
                        destination,
                        buffer.getReadPointer(static_cast<int>(inputChannelOffset + channel),
                                              chunkStart),
                        chunkLength);
                else
                    juce::FloatVectorOperations::clear(destination, chunkLength);

                pointers[channel] = destination;
            }

            inputChannelOffset += channelCount;

            auto& clapBuffer = clapInputBuffers[portIndex];
            clapBuffer.data32 = pointers.empty() ? nullptr : pointers.data();
            clapBuffer.data64 = nullptr;
            clapBuffer.channel_count = channelCount;
            clapBuffer.latency = 0;
            clapBuffer.constant_mask = 0;
        }

        if (totalOutputChannels > 0)
            for (uint32_t channel = 0; channel < totalOutputChannels; ++channel)
                outputScratch.clear(static_cast<int>(channel), 0, chunkLength);

        for (size_t portIndex = 0; portIndex < outputPorts.size(); ++portIndex)
        {
            const auto channelCount = outputPorts[portIndex].channelCount;
            auto& pointers = clapOutputPointers[portIndex];
            pointers.resize(channelCount);

            for (uint32_t channel = 0; channel < channelCount; ++channel)
                pointers[channel] = outputScratch.getWritePointer(
                    static_cast<int>(outputChannelOffset + channel));

            outputChannelOffset += channelCount;

            auto& clapBuffer = clapOutputBuffers[portIndex];
            clapBuffer.data32 = pointers.empty() ? nullptr : pointers.data();
            clapBuffer.data64 = nullptr;
            clapBuffer.channel_count = channelCount;
            clapBuffer.latency = 0;
            clapBuffer.constant_mask = 0;
        }

        clap_process_t process {};
        process.steady_time = steadyTime;
        process.frames_count = static_cast<uint32_t>(chunkLength);
        process.transport = nullptr;
        process.audio_inputs = clapInputBuffers.empty() ? nullptr : clapInputBuffers.data();
        process.audio_outputs = clapOutputBuffers.empty() ? nullptr : clapOutputBuffers.data();
        process.audio_inputs_count = static_cast<uint32_t>(clapInputBuffers.size());
        process.audio_outputs_count = static_cast<uint32_t>(clapOutputBuffers.size());
        process.in_events = &inputEvents;
        process.out_events = &outputEvents;

        const auto status = plugin->process(plugin, &process);
        steadyTime += chunkLength;

        if (status == CLAP_PROCESS_ERROR)
            return;

        if (totalOutputChannels == 1 && bufferChannels >= 1)
        {
            const auto* source = outputScratch.getReadPointer(0);

            for (int channel = 0; channel < bufferChannels; ++channel)
                juce::FloatVectorOperations::copy(buffer.getWritePointer(channel, chunkStart),
                                                 source, chunkLength);
        }
        else
        {
            const uint32_t copyCount = std::min<uint32_t>(
                totalOutputChannels, static_cast<uint32_t>(bufferChannels));

            for (uint32_t channel = 0; channel < copyCount; ++channel)
                juce::FloatVectorOperations::copy(
                    buffer.getWritePointer(static_cast<int>(channel), chunkStart),
                    outputScratch.getReadPointer(static_cast<int>(channel)), chunkLength);
        }
    }

    //==============================================================================
    static const void* CLAP_ABI hostGetExtensionCallback(const clap_host_t* host, const char* id)
    {
        auto* self = static_cast<ClapPluginInstance*>(host->host_data);
        return self != nullptr ? self->getHostExtension(id) : nullptr;
    }

    static void CLAP_ABI hostRequestRestartCallback(const clap_host_t* host)
    {
        juce::ignoreUnused(host);
    }

    static void CLAP_ABI hostRequestProcessCallback(const clap_host_t* host)
    {
        juce::ignoreUnused(host);
    }

    static void CLAP_ABI hostRequestCallbackCallback(const clap_host_t* host)
    {
        auto* self = static_cast<ClapPluginInstance*>(host->host_data);

        if (self != nullptr && self->plugin != nullptr && self->plugin->on_main_thread != nullptr
            && self->isMainThread())
            self->plugin->on_main_thread(self->plugin);
    }

    static bool CLAP_ABI hostThreadIsMainCallback(const clap_host_t* host)
    {
        auto* self = static_cast<ClapPluginInstance*>(host->host_data);
        return self != nullptr && self->isMainThread();
    }

    static bool CLAP_ABI hostThreadIsAudioCallback(const clap_host_t* host)
    {
        auto* self = static_cast<ClapPluginInstance*>(host->host_data);
        return self != nullptr && self->isAudioThread();
    }

    static void CLAP_ABI hostLogCallback(const clap_host_t*, clap_log_severity, const char* message)
    {
        if (message != nullptr)
            juce::Logger::writeToLog(juce::String("CLAP: ") + juce::String::fromUTF8(message));
    }

    static bool CLAP_ABI hostAudioPortsSupportedCallback(const clap_host_t*, uint32_t)
    {
        return false;
    }

    static void CLAP_ABI hostAudioPortsRescanCallback(const clap_host_t*, uint32_t)
    {
    }

    static uint32_t CLAP_ABI hostNotePortsDialectsCallback(const clap_host_t*)
    {
        return CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI;
    }

    static void CLAP_ABI hostNotePortsRescanCallback(const clap_host_t*, uint32_t)
    {
    }

    static void CLAP_ABI hostParamsRescanCallback(const clap_host_t* host,
                                                  clap_param_rescan_flags)
    {
        auto* self = static_cast<ClapPluginInstance*>(host->host_data);

        if (self != nullptr)
            self->requestParamRescan();
    }

    static void CLAP_ABI hostParamsClearCallback(const clap_host_t* host, clap_id,
                                                 clap_param_clear_flags)
    {
        auto* self = static_cast<ClapPluginInstance*>(host->host_data);

        if (self != nullptr)
            self->requestParamClear();
    }

    static void CLAP_ABI hostParamsRequestFlushCallback(const clap_host_t* host)
    {
        auto* self = static_cast<ClapPluginInstance*>(host->host_data);

        if (self != nullptr)
            self->requestParamFlush();
    }

    static void CLAP_ABI hostLatencyChangedCallback(const clap_host_t* host)
    {
        auto* self = static_cast<ClapPluginInstance*>(host->host_data);

        if (self != nullptr)
            self->requestLatencyRefresh();
    }

    static void CLAP_ABI hostTailChangedCallback(const clap_host_t* host)
    {
        auto* self = static_cast<ClapPluginInstance*>(host->host_data);

        if (self != nullptr)
            self->requestTailRefresh();
    }

    static void CLAP_ABI hostStateDirtyCallback(const clap_host_t* host)
    {
        auto* self = static_cast<ClapPluginInstance*>(host->host_data);

        if (self != nullptr)
            self->markStateDirty();
    }

    //==============================================================================
    juce::PluginDescription description;
    juce::String errorMessage;
    juce::String descriptorId;
    std::thread::id mainThreadId;
    ClapModule module;
    bool ready = false;
    double sampleRate = 44100.0;
    uint32_t maxFrames = 1024;
    int64_t steadyTime = 0;
    std::atomic<bool> active { false };
    std::atomic<bool> processingStarted { false };
    std::atomic<int64_t> tailSamples { 0 };
    std::atomic<bool> stateDirty { false };
    std::atomic<bool> needsParameterRefresh { false };
    std::atomic<bool> needsParameterFlush { false };

    const clap_plugin_t* plugin = nullptr;
    const clap_plugin_audio_ports_t* audioPortsExt = nullptr;
    const clap_plugin_note_ports_t* notePortsExt = nullptr;
    const clap_plugin_params_t* paramsExt = nullptr;
    const clap_plugin_state_t* stateExt = nullptr;
    const clap_plugin_latency_t* latencyExt = nullptr;
    const clap_plugin_tail_t* tailExt = nullptr;

    std::vector<ClapPortInfo> inputPorts;
    std::vector<ClapPortInfo> outputPorts;
    int noteInputPorts = 0;
    int noteOutputPorts = 0;
    uint32_t totalInputChannels = 0;
    uint32_t totalOutputChannels = 0;

    juce::AudioBuffer<float> inputScratch;
    juce::AudioBuffer<float> outputScratch;
    std::vector<clap_audio_buffer_t> clapInputBuffers;
    std::vector<clap_audio_buffer_t> clapOutputBuffers;
    std::vector<std::vector<float*>> clapInputPointers;
    std::vector<std::vector<float*>> clapOutputPointers;
    std::vector<PendingParameter> emptyPending;
    std::set<std::pair<int, int>> activeNotes;

    juce::CriticalSection parameterLock;
    std::vector<PendingParameter> pendingParameters;

    clap_host_t host {};
    clap_host_thread_check_t threadCheck {};
    clap_host_log_t hostLog {};
    clap_host_audio_ports_t hostAudioPorts {};
    clap_host_note_ports_t hostNotePorts {};
    clap_host_params_t hostParams {};
    clap_host_latency_t hostLatency {};
    clap_host_tail_t hostTail {};
    clap_host_state_t hostState {};
};

ClapParameter::ClapParameter(ClapPluginInstance& ownerToUse, clap_id idToUse,
                             const juce::String& nameToUse, double minimum, double maximum,
                             double defaultValueToUse, double currentValue, uint32_t flagsToUse,
                             void* cookieToUse)
    : paramId(idToUse),
      cookie(cookieToUse),
      owner(ownerToUse),
      name(nameToUse),
      minValue(minimum),
      maxValue(maximum),
      defaultValue(defaultValueToUse),
      flags(flagsToUse)
{
    setFromPlugin(currentValue);
}

juce::String ClapParameter::getParameterID() const
{
    return juce::String(static_cast<juce::int64>(paramId));
}

double ClapParameter::plainFromNormalized(float normalised) const
{
    return minValue + (maxValue - minValue) * static_cast<double>(normalised);
}

float ClapParameter::normalizedFromPlain(double plain) const
{
    if (maxValue <= minValue)
        return 0.0f;

    return static_cast<float>((plain - minValue) / (maxValue - minValue));
}

float ClapParameter::getValue() const
{
    return normalized.load();
}

void ClapParameter::setValue(float newValue)
{
    newValue = juce::jlimit(0.0f, 1.0f, newValue);
    normalized.store(newValue);
    owner.queueParameterChange(paramId, cookie, plainFromNormalized(newValue));
}

float ClapParameter::getDefaultValue() const
{
    return normalizedFromPlain(defaultValue);
}

juce::String ClapParameter::getName(int maximumStringLength) const
{
    return name.substring(0, maximumStringLength);
}

juce::String ClapParameter::getLabel() const
{
    return {};
}

juce::String ClapParameter::getText(float normalisedValue, int maximumStringLength) const
{
    return owner.formatParameter(paramId, plainFromNormalized(normalisedValue),
                                 maximumStringLength);
}

float ClapParameter::getValueForText(const juce::String& text) const
{
    const double plain = owner.parseParameter(paramId, text, plainFromNormalized(normalized.load()));
    return normalizedFromPlain(plain);
}

int ClapParameter::getNumSteps() const
{
    if ((flags & CLAP_PARAM_IS_STEPPED) != 0 && maxValue >= minValue)
        return static_cast<int>(maxValue - minValue) + 1;

    return juce::AudioProcessorParameter::getNumSteps();
}

void ClapParameter::setFromPlugin(double plainValue)
{
    normalized.store(normalizedFromPlain(plainValue));
}
} // namespace

//==============================================================================
juce::String ClapPluginFormat::getNameOfPluginFromIdentifier(const juce::String& fileOrIdentifier)
{
    return juce::File(fileOrIdentifier).getFileNameWithoutExtension();
}

bool ClapPluginFormat::fileMightContainThisPluginType(const juce::String& fileOrIdentifier)
{
    return juce::File(fileOrIdentifier).hasFileExtension("clap");
}

bool ClapPluginFormat::pluginNeedsRescanning(const juce::PluginDescription& description)
{
    return !juce::File(description.fileOrIdentifier).exists();
}

bool ClapPluginFormat::doesPluginStillExist(const juce::PluginDescription& description)
{
    return juce::File(description.fileOrIdentifier).exists();
}

juce::StringArray ClapPluginFormat::searchPathsForPlugins(
    const juce::FileSearchPath& directoriesToSearch, bool recursive,
    bool allowPluginsWhichRequireAsynchronousInstantiation)
{
    juce::ignoreUnused(allowPluginsWhichRequireAsynchronousInstantiation);
    juce::StringArray results;

    for (int index = 0; index < directoriesToSearch.getNumPaths(); ++index)
    {
        const auto directory = directoriesToSearch[index];

        if (!directory.exists())
            continue;

        if (directory.isDirectory())
        {
            juce::Array<juce::File> found;
            directory.findChildFiles(found, juce::File::findFilesAndDirectories, recursive, "*.clap");

            for (const auto& file : found)
                if (file.hasFileExtension("clap"))
                    results.addIfNotAlreadyThere(file.getFullPathName());
        }
        else if (directory.hasFileExtension("clap"))
        {
            results.addIfNotAlreadyThere(directory.getFullPathName());
        }
    }

    return results;
}

juce::FileSearchPath ClapPluginFormat::getDefaultLocationsToSearch()
{
    juce::FileSearchPath paths;

    auto add = [&paths](const juce::File& directory)
    {
        if (directory.getFullPathName().isNotEmpty())
            paths.add(directory);
    };

#if JUCE_MAC
    add(juce::File::getSpecialLocation(juce::File::userHomeDirectory)
            .getChildFile("Library/Audio/Plug-Ins/CLAP"));
    add(juce::File("/Library/Audio/Plug-Ins/CLAP"));
#elif JUCE_WINDOWS
    add(juce::File::getSpecialLocation(juce::File::windowsProgramFilesCommon).getChildFile("CLAP"));
    add(juce::File::getSpecialLocation(juce::File::windowsLocalAppData)
            .getChildFile("Programs/Common/CLAP"));
#else
    add(juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile(".clap"));
    add(juce::File::getSpecialLocation(juce::File::userHomeDirectory)
            .getChildFile(".local/lib/clap"));
    add(juce::File("/usr/lib/clap"));
    add(juce::File("/usr/local/lib/clap"));
#endif

    const juce::String clapPath =
        juce::SystemStats::getEnvironmentVariable("CLAP_PATH", {});

    if (clapPath.isNotEmpty())
    {
#if JUCE_WINDOWS
        constexpr const char* separator = ";";
#else
        constexpr const char* separator = ":";
#endif
        const auto entries = juce::StringArray::fromTokens(clapPath, separator, "");

        for (const auto& entry : entries)
        {
            if (entry.isEmpty())
                continue;

            const juce::File pathFile = juce::File::isAbsolutePath(entry)
                                            ? juce::File(entry)
                                            : juce::File::getCurrentWorkingDirectory().getChildFile(entry);
            add(pathFile);
        }
    }

    return paths;
}

void ClapPluginFormat::findAllTypesForFile(juce::OwnedArray<juce::PluginDescription>& results,
                                           const juce::String& fileOrIdentifier)
{
    const juce::File pluginFile(fileOrIdentifier);

    if (!pluginFile.hasFileExtension("clap") || !pluginFile.exists())
        return;

    ClapModule module;

    if (!module.open(pluginFile))
        return;

    auto* factory = getFactory(module);

    if (factory == nullptr || factory->get_plugin_count == nullptr
        || factory->get_plugin_descriptor == nullptr)
        return;

    const uint32_t count = factory->get_plugin_count(factory);

    for (uint32_t index = 0; index < count; ++index)
    {
        const auto* descriptor = factory->get_plugin_descriptor(factory, index);

        if (descriptor == nullptr || descriptor->id == nullptr || descriptor->name == nullptr)
            continue;

        juce::PluginDescription description;
        description.name = juce::String::fromUTF8(descriptor->name);
        description.descriptiveName = descriptor->description != nullptr
                                          ? juce::String::fromUTF8(descriptor->description)
                                          : description.name;
        description.pluginFormatName = getName();
        description.isInstrument = descriptorIsInstrument(*descriptor);
        description.category = description.isInstrument ? "Instrument" : "Effect";
        description.manufacturerName =
            descriptor->vendor != nullptr ? juce::String::fromUTF8(descriptor->vendor) : "";
        description.version =
            descriptor->version != nullptr ? juce::String::fromUTF8(descriptor->version) : "";
        description.fileOrIdentifier = pluginFile.getFullPathName();
        description.uniqueId = uniqueIdForDescriptor(*descriptor);
        description.deprecatedUid = description.uniqueId;
        description.numInputChannels = description.isInstrument ? 0 : 2;
        description.numOutputChannels = 2;
        description.hasSharedContainer = count > 1;
        description.lastFileModTime = pluginFile.getLastModificationTime();
        description.lastInfoUpdateTime = juce::Time::getCurrentTime();

        bool duplicate = false;

        for (const auto* existing : results)
            if (existing->isDuplicateOf(description))
            {
                duplicate = true;
                break;
            }

        if (!duplicate)
            results.add(new juce::PluginDescription(description));
    }
}

void ClapPluginFormat::createPluginInstance(const juce::PluginDescription& description,
                                            double initialSampleRate, int initialBufferSize,
                                            PluginCreationCallback callback)
{
    if (callback == nullptr)
        return;

    auto instance = std::make_unique<ClapPluginInstance>(description, initialSampleRate,
                                                         initialBufferSize);

    if (!instance->isReady())
    {
        callback(nullptr, instance->getErrorMessage());
        return;
    }

    callback(std::move(instance), {});
}
} // namespace tandem
