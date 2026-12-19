#include "AraPluginInstance.h"

#if JUCE_PLUGINHOST_ARA && (JUCE_MAC || JUCE_WINDOWS || JUCE_LINUX)

#include <ARA_API/ARAInterface.h>
#include <ARA_Library/Dispatch/ARAHostDispatch.h>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>

namespace tandem
{
namespace
{
juce::String clipIdentifier(const Clip& clip, int index)
{
    if (clip.id.isNotEmpty())
        return clip.id;

    if (clip.audioFile != juce::File())
        return "clip:" + clip.audioFile.getFullPathName() + ":" + juce::String(clip.start, 6);

    return "clip:" + juce::String(index) + ":" + juce::String(clip.start, 6);
}

juce::String makeFingerprint(const std::vector<Clip>& clips,
                             double bpm,
                             int beatsPerBar,
                             double sampleRate,
                             int blockSize)
{
    juce::String result;
    result << "bpm=" << juce::String(bpm, 6) << ";sig=" << beatsPerBar
           << ";sr=" << juce::String(sampleRate, 3) << ";bs=" << blockSize;

    for (int index = 0; index < static_cast<int>(clips.size()); ++index)
    {
        const auto& clip = clips[static_cast<size_t>(index)];

        if (!clip.isAudio() || clip.audioBuffer == nullptr)
            continue;

        result << ";[" << clipIdentifier(clip, index)
               << "|" << juce::String(clip.start, 6)
               << "|" << juce::String(clip.length, 6)
               << "|" << juce::String::toHexString(
                      static_cast<juce::int64>(reinterpret_cast<juce::pointer_sized_int>(
                          clip.audioBuffer.get())))
               << "|" << clip.audioBuffer->getNumSamples()
               << "|" << juce::String(clip.audioSampleRate, 3) << "]";
    }

    return result;
}

//==============================================================================
/** One host-side ARA audio source, its modification and its playback region. */
struct AraSource
{
    using Converter = juce::ARAHostModel::ConversionFunctions<AraSource*, ARA::ARAAudioSourceHostRef>;

    std::shared_ptr<juce::AudioBuffer<float>> buffer;
    double nativeSampleRate = 44100.0;
    double hostSampleRate = 44100.0;

    // Destruction order is playback region, modification, then audio source.
    std::unique_ptr<juce::ARAHostModel::AudioSource> audioSource;
    std::unique_ptr<juce::ARAHostModel::AudioModification> modification;
    std::unique_ptr<juce::ARAHostModel::PlaybackRegion> playbackRegion;

    void readSamples(void* const* buffers, ARA::ARASamplePosition position, ARA::ARASampleCount count,
                     bool use64BitSamples) const noexcept
    {
        if (buffer == nullptr || buffers == nullptr || count <= 0)
            return;

        const int numChannels = buffer->getNumChannels();
        const juce::int64 numSourceSamples = buffer->getNumSamples();
        const double ratio = nativeSampleRate / juce::jmax(1.0, hostSampleRate);

        if (use64BitSamples)
        {
            auto* const* output = reinterpret_cast<double* const*>(buffers);

            for (int channel = 0; channel < 2; ++channel)
            {
                const int sourceChannel = juce::jmin(channel, numChannels - 1);
                const float* input = buffer->getReadPointer(sourceChannel);
                double* target = output[channel];

                for (ARA::ARASampleCount sample = 0; sample < count; ++sample)
                {
                    const double sourcePosition =
                        static_cast<double>(position + sample) * ratio;
                    const juce::int64 index = static_cast<juce::int64>(sourcePosition);

                    if (index < 0 || index >= numSourceSamples)
                    {
                        target[sample] = 0.0;
                        continue;
                    }

                    const juce::int64 next = juce::jmin(index + 1, numSourceSamples - 1);
                    const double fraction = sourcePosition - static_cast<double>(index);
                    const double a = input[index];
                    const double b = input[next];
                    target[sample] = a + (b - a) * fraction;
                }
            }
        }
        else
        {
            auto* const* output = reinterpret_cast<float* const*>(buffers);

            for (int channel = 0; channel < 2; ++channel)
            {
                const int sourceChannel = juce::jmin(channel, numChannels - 1);
                const float* input = buffer->getReadPointer(sourceChannel);
                float* target = output[channel];

                for (ARA::ARASampleCount sample = 0; sample < count; ++sample)
                {
                    const double sourcePosition =
                        static_cast<double>(position + sample) * ratio;
                    const juce::int64 index = static_cast<juce::int64>(sourcePosition);

                    if (index < 0 || index >= numSourceSamples)
                    {
                        target[sample] = 0.0f;
                        continue;
                    }

                    const juce::int64 next = juce::jmin(index + 1, numSourceSamples - 1);
                    const float fraction =
                        static_cast<float>(sourcePosition - static_cast<double>(index));
                    const float a = input[index];
                    const float b = input[next];
                    target[sample] = a + (b - a) * fraction;
                }
            }
        }
    }
};

//==============================================================================
class AudioAccessController final : public ARA::Host::AudioAccessControllerInterface
{
public:
    ARA::ARAAudioReaderHostRef createAudioReaderForSource(ARA::ARAAudioSourceHostRef sourceHostRef,
                                                          bool use64BitSamples) noexcept override
    {
        auto* source = AraSource::Converter::fromHostRef(sourceHostRef);

        if (source == nullptr)
            return {};

        auto reader = std::make_unique<Reader>(Reader { source, use64BitSamples });
        auto* raw = reader.get();
        readers.emplace(raw, std::move(reader));
        return ReaderConverter::toHostRef(raw);
    }

    bool readAudioSamples(ARA::ARAAudioReaderHostRef readerHostRef,
                          ARA::ARASamplePosition samplePosition,
                          ARA::ARASampleCount samplesPerChannel,
                          void* const* buffers) noexcept override
    {
        auto* reader = ReaderConverter::fromHostRef(readerHostRef);

        if (reader == nullptr || reader->source == nullptr)
            return false;

        reader->source->readSamples(buffers, samplePosition, samplesPerChannel, reader->use64Bit);
        return true;
    }

    void destroyAudioReader(ARA::ARAAudioReaderHostRef readerHostRef) noexcept override
    {
        readers.erase(ReaderConverter::fromHostRef(readerHostRef));
    }

private:
    struct Reader
    {
        AraSource* source = nullptr;
        bool use64Bit = false;
    };

    using ReaderConverter =
        juce::ARAHostModel::ConversionFunctions<Reader*, ARA::ARAAudioReaderHostRef>;

    std::map<Reader*, std::unique_ptr<Reader>> readers;
};

//==============================================================================
class ArchivingController final : public ARA::Host::ArchivingControllerInterface
{
public:
    struct Writer
    {
        std::vector<ARA::ARAByte> bytes;
    };

    struct Reader
    {
        const ARA::ARAByte* bytes = nullptr;
        size_t size = 0;
    };

    using ReaderConverter =
        juce::ARAHostModel::ConversionFunctions<Reader*, ARA::ARAArchiveReaderHostRef>;
    using WriterConverter =
        juce::ARAHostModel::ConversionFunctions<Writer*, ARA::ARAArchiveWriterHostRef>;

    ARA::ARASize getArchiveSize(ARA::ARAArchiveReaderHostRef readerRef) noexcept override
    {
        auto* reader = ReaderConverter::fromHostRef(readerRef);
        return reader != nullptr ? static_cast<ARA::ARASize>(reader->size) : 0;
    }

    bool readBytesFromArchive(ARA::ARAArchiveReaderHostRef readerRef,
                              ARA::ARASize position,
                              ARA::ARASize length,
                              ARA::ARAByte* buffer) noexcept override
    {
        auto* reader = ReaderConverter::fromHostRef(readerRef);

        if (reader == nullptr || reader->bytes == nullptr)
            return false;

        const auto start = static_cast<size_t>(position);
        const auto count = static_cast<size_t>(length);

        if (start + count > reader->size)
            return false;

        std::memcpy(buffer, reader->bytes + start, count);
        return true;
    }

    bool writeBytesToArchive(ARA::ARAArchiveWriterHostRef writerRef,
                             ARA::ARASize position,
                             ARA::ARASize length,
                             const ARA::ARAByte* buffer) noexcept override
    {
        auto* writer = WriterConverter::fromHostRef(writerRef);

        if (writer == nullptr)
            return false;

        const auto start = static_cast<size_t>(position);
        const auto count = static_cast<size_t>(length);

        if (start + count > writer->bytes.size())
            writer->bytes.resize(start + count, 0);

        if (count > 0 && buffer != nullptr)
            std::memcpy(writer->bytes.data() + start, buffer, count);

        return true;
    }

    void notifyDocumentArchivingProgress(float) noexcept override {}
    void notifyDocumentUnarchivingProgress(float) noexcept override {}

    ARA::ARAPersistentID getDocumentArchiveID(ARA::ARAArchiveReaderHostRef) noexcept override
    {
        return "com.tandem.audio.aradocumentarchive.1";
    }
};

//==============================================================================
class ContentAccessController final : public ARA::Host::ContentAccessControllerInterface
{
public:
    using Converter =
        juce::ARAHostModel::ConversionFunctions<ARA::ARAContentType, ARA::ARAContentReaderHostRef>;

    void setTempo(double bpmIn, int beatsPerBarIn)
    {
        bpm = juce::jlimit(20.0, 300.0, bpmIn);
        beatsPerBar = juce::jmax(1, beatsPerBarIn);
        tempoEntry = {};
        barSignature = {};
    }

    bool isMusicalContextContentAvailable(ARA::ARAMusicalContextHostRef,
                                          ARA::ARAContentType type) noexcept override
    {
        return type == ARA::kARAContentTypeTempoEntries
               || type == ARA::kARAContentTypeBarSignatures;
    }

    ARA::ARAContentGrade getMusicalContextContentGrade(ARA::ARAMusicalContextHostRef,
                                                       ARA::ARAContentType) noexcept override
    {
        return ARA::kARAContentGradeInitial;
    }

    ARA::ARAContentReaderHostRef createMusicalContextContentReader(
        ARA::ARAMusicalContextHostRef,
        ARA::ARAContentType type,
        const ARA::ARAContentTimeRange*) noexcept override
    {
        return Converter::toHostRef(type);
    }

    bool isAudioSourceContentAvailable(ARA::ARAAudioSourceHostRef,
                                       ARA::ARAContentType) noexcept override
    {
        return false;
    }

    ARA::ARAContentGrade getAudioSourceContentGrade(ARA::ARAAudioSourceHostRef,
                                                    ARA::ARAContentType) noexcept override
    {
        return ARA::kARAContentGradeInitial;
    }

    ARA::ARAContentReaderHostRef createAudioSourceContentReader(ARA::ARAAudioSourceHostRef,
                                                                ARA::ARAContentType,
                                                                const ARA::ARAContentTimeRange*)
        noexcept override
    {
        return {};
    }

    ARA::ARAInt32 getContentReaderEventCount(ARA::ARAContentReaderHostRef readerRef) noexcept override
    {
        const auto type = Converter::fromHostRef(readerRef);

        if (type == ARA::kARAContentTypeTempoEntries
            || type == ARA::kARAContentTypeBarSignatures)
            return 2;

        return 0;
    }

    const void* getContentReaderDataForEvent(ARA::ARAContentReaderHostRef readerRef,
                                             ARA::ARAInt32 eventIndex) noexcept override
    {
        const auto type = Converter::fromHostRef(readerRef);

        if (type == ARA::kARAContentTypeTempoEntries)
        {
            if (eventIndex == 0)
            {
                tempoEntry.timePosition = 0.0;
                tempoEntry.quarterPosition = 0.0;
            }
            else
            {
                constexpr double farFutureSeconds = 3600.0;
                tempoEntry.timePosition = farFutureSeconds;
                tempoEntry.quarterPosition = farFutureSeconds * bpm / 60.0;
            }

            return &tempoEntry;
        }

        if (type == ARA::kARAContentTypeBarSignatures)
        {
            barSignature.position = eventIndex == 0 ? 0.0 : static_cast<double>(beatsPerBar);
            barSignature.numerator = beatsPerBar;
            barSignature.denominator = 4;
            return &barSignature;
        }

        return nullptr;
    }

    void destroyContentReader(ARA::ARAContentReaderHostRef) noexcept override {}

private:
    double bpm = 120.0;
    int beatsPerBar = 4;
    ARA::ARAContentTempoEntry tempoEntry {};
    ARA::ARAContentBarSignature barSignature {};
};

//==============================================================================
class ModelUpdateController final : public ARA::Host::ModelUpdateControllerInterface
{
public:
    void notifyAudioSourceAnalysisProgress(ARA::ARAAudioSourceHostRef,
                                           ARA::ARAAnalysisProgressState,
                                           float) noexcept override
    {
    }

    void notifyAudioSourceContentChanged(ARA::ARAAudioSourceHostRef,
                                         const ARA::ARAContentTimeRange*,
                                         ARA::ContentUpdateScopes) noexcept override
    {
    }

    void notifyAudioModificationContentChanged(ARA::ARAAudioModificationHostRef,
                                               const ARA::ARAContentTimeRange*,
                                               ARA::ContentUpdateScopes) noexcept override
    {
    }

    void notifyPlaybackRegionContentChanged(ARA::ARAPlaybackRegionHostRef,
                                            const ARA::ARAContentTimeRange*,
                                            ARA::ContentUpdateScopes) noexcept override
    {
    }

    void notifyDocumentDataChanged() noexcept override {}
};

//==============================================================================
class PlaybackController final : public ARA::Host::PlaybackControllerInterface
{
public:
    void requestStartPlayback() noexcept override {}
    void requestStopPlayback() noexcept override {}
    void requestSetPlaybackPosition(ARA::ARATimePosition) noexcept override {}
    void requestSetCycleRange(ARA::ARATimePosition, ARA::ARATimeDuration) noexcept override {}
    void requestEnableCycle(bool) noexcept override {}
};
} // namespace

//==============================================================================
struct AraPluginInstance::Impl final
{
    std::unique_ptr<juce::ARAHostDocumentController> documentController;
    juce::ARAHostModel::PlaybackRendererInterface playbackRenderer;
    juce::ARAHostModel::EditorRendererInterface editorRenderer;
    juce::ARAHostModel::PlugInExtensionInstance extensionInstance;

    std::unique_ptr<juce::ARAHostModel::MusicalContext> musicalContext;
    std::unique_ptr<juce::ARAHostModel::RegionSequence> regionSequence;
    std::vector<std::unique_ptr<AraSource>> sources;

    ArchivingController* archiving = nullptr;
    ContentAccessController* content = nullptr;

    juce::String trackName;
    juce::String fingerprint;
    double bpm = 120.0;
    int beatsPerBar = 4;
    double sampleRate = 44100.0;
    int blockSize = 512;
    bool prepared = false;

    // Tokens used as opaque host references for non-source model objects.
    int musicalContextToken = 0;
    int regionSequenceToken = 0;

    std::atomic<bool> playing { false };
    std::atomic<bool> looping { false };
    std::atomic<double> timeSeconds { 0.0 };
    std::atomic<double> ppqPosition { 0.0 };
    std::atomic<double> bpmValue { 120.0 };
    std::atomic<int> timeSigNumerator { 4 };
    std::atomic<double> loopStartPpq { 0.0 };
    std::atomic<double> loopEndPpq { 16.0 };

    ~Impl()
    {
        destroyModel();
    }

    bool initialise(juce::AudioPluginInstance& inner,
                    juce::ARAFactoryWrapper factory,
                    const juce::String& trackNameIn,
                    const std::vector<Clip>& clips,
                    double bpmIn,
                    int beatsPerBarIn,
                    double sampleRateIn,
                    int blockSizeIn,
                    juce::String& error)
    {
        trackName = trackNameIn;
        bpm = juce::jlimit(20.0, 300.0, bpmIn);
        beatsPerBar = juce::jmax(1, beatsPerBarIn);
        sampleRate = juce::jmax(1.0, sampleRateIn);
        blockSize = juce::jmax(1, blockSizeIn);

        auto audioAccess = std::make_unique<AudioAccessController>();
        auto archivingController = std::make_unique<ArchivingController>();
        archiving = archivingController.get();
        auto contentController = std::make_unique<ContentAccessController>();
        content = contentController.get();
        content->setTempo(bpm, beatsPerBar);

        documentController = juce::ARAHostDocumentController::create(
            std::move(factory),
            "Tandem " + trackName,
            std::move(audioAccess),
            std::move(archivingController),
            std::move(contentController),
            std::make_unique<ModelUpdateController>(),
            std::make_unique<PlaybackController>());

        if (documentController == nullptr)
        {
            error = "The ARA document could not be created.";
            return false;
        }

        const ARA::ARAPlugInInstanceRoleFlags roles =
            static_cast<ARA::ARAPlugInInstanceRoleFlags>(ARA::kARAPlaybackRendererRole
                                                         | ARA::kARAEditorRendererRole
                                                         | ARA::kARAEditorViewRole);
        extensionInstance = documentController->bindDocumentToPluginInstance(inner, roles, roles);

        if (!extensionInstance.isValid())
        {
            error = "The plug-in could not be bound to the ARA document.";
            return false;
        }

        playbackRenderer = extensionInstance.getPlaybackRendererInterface();
        editorRenderer = extensionInstance.getEditorRendererInterface();

        if (!playbackRenderer.isValid())
        {
            error = "The plug-in has no ARA playback renderer.";
            return false;
        }

        buildModel(inner, clips, sampleRate, bpm, beatsPerBar);
        fingerprint = makeFingerprint(clips, bpm, beatsPerBar, sampleRate, blockSize);
        return true;
    }

    void buildModel(juce::AudioPluginInstance& inner,
                    const std::vector<Clip>& clips,
                    double sampleRateIn,
                    double bpmIn,
                    int beatsPerBarIn)
    {
        juce::ignoreUnused(inner, beatsPerBarIn);

        auto& dc = documentController->getDocumentController();
        const double secondsPerBeat = 60.0 / juce::jmax(20.0, bpmIn);

        {
            juce::ARAEditGuard editGuard(dc);

            auto contextProps = juce::ARAHostModel::MusicalContext::getEmptyProperties();
            contextProps.name = trackName.toRawUTF8();
            contextProps.orderIndex = 0;
            contextProps.color = nullptr;

            using ContextConverter =
                juce::ARAHostModel::ConversionFunctions<int*, ARA::ARAMusicalContextHostRef>;
            musicalContext = std::make_unique<juce::ARAHostModel::MusicalContext>(
                ContextConverter::toHostRef(&musicalContextToken), dc, contextProps);

            auto sequenceProps = juce::ARAHostModel::RegionSequence::getEmptyProperties();
            sequenceProps.name = trackName.toRawUTF8();
            sequenceProps.orderIndex = 0;
            sequenceProps.musicalContextRef = musicalContext->getPluginRef();
            sequenceProps.color = nullptr;

            using SequenceConverter =
                juce::ARAHostModel::ConversionFunctions<int*, ARA::ARARegionSequenceHostRef>;
            regionSequence = std::make_unique<juce::ARAHostModel::RegionSequence>(
                SequenceConverter::toHostRef(&regionSequenceToken), dc, sequenceProps);

            for (int index = 0; index < static_cast<int>(clips.size()); ++index)
            {
                const auto& clip = clips[static_cast<size_t>(index)];

                if (!clip.isAudio() || clip.audioBuffer == nullptr)
                    continue;

                const double clipSeconds = juce::jmax(0.0, clip.length * secondsPerBeat);

                if (clipSeconds <= 0.0)
                    continue;

                auto source = std::make_unique<AraSource>();
                source->buffer = clip.audioBuffer;
                source->nativeSampleRate = clip.audioSampleRate > 0.0 ? clip.audioSampleRate : 44100.0;
                source->hostSampleRate = sampleRateIn;
                const auto sampleCount = static_cast<juce::int64>(
                    std::llround(clipSeconds * sampleRateIn));
                const juce::String persistentId = clipIdentifier(clip, index);
                const juce::String modificationId = persistentId + ":mod";

                auto sourceProps = juce::ARAHostModel::AudioSource::getEmptyProperties();
                sourceProps.name = clip.name.toRawUTF8();
                sourceProps.persistentID = persistentId.toRawUTF8();
                sourceProps.sampleCount = sampleCount;
                sourceProps.sampleRate = sampleRateIn;
                sourceProps.channelCount = 2;
                sourceProps.merits64BitSamples = false;

                source->audioSource = std::make_unique<juce::ARAHostModel::AudioSource>(
                    AraSource::Converter::toHostRef(source.get()), dc, sourceProps);
                source->audioSource->enableAudioSourceSamplesAccess(true);

                auto modificationProps = juce::ARAHostModel::AudioModification::getEmptyProperties();
                modificationProps.name = clip.name.toRawUTF8();
                modificationProps.persistentID = modificationId.toRawUTF8();

                source->modification = std::make_unique<juce::ARAHostModel::AudioModification>(
                    juce::ARAHostModel::ConversionFunctions<
                        juce::ARAHostModel::AudioModification*,
                        ARA::ARAAudioModificationHostRef>::toHostRef(reinterpret_cast<
                        juce::ARAHostModel::AudioModification*>(source.get())),
                    dc, *source->audioSource, modificationProps);

                auto regionProps = juce::ARAHostModel::PlaybackRegion::getEmptyProperties();
                regionProps.transformationFlags = ARA::kARAPlaybackTransformationNoChanges;
                regionProps.startInModificationTime = 0.0;
                regionProps.durationInModificationTime = clipSeconds;
                regionProps.startInPlaybackTime = clip.start * secondsPerBeat;
                regionProps.durationInPlaybackTime = clipSeconds;
                regionProps.musicalContextRef = musicalContext->getPluginRef();
                regionProps.regionSequenceRef = regionSequence->getPluginRef();
                regionProps.name = clip.name.toRawUTF8();
                regionProps.color = nullptr;

                source->playbackRegion = std::make_unique<juce::ARAHostModel::PlaybackRegion>(
                    juce::ARAHostModel::ConversionFunctions<
                        juce::ARAHostModel::PlaybackRegion*,
                        ARA::ARAPlaybackRegionHostRef>::toHostRef(reinterpret_cast<
                        juce::ARAHostModel::PlaybackRegion*>(source.get())),
                    dc, *source->modification, regionProps);

                sources.push_back(std::move(source));
            }
        }

        for (auto& source : sources)
        {
            if (source->playbackRegion == nullptr)
                continue;

            if (playbackRenderer.isValid())
                playbackRenderer.add(*source->playbackRegion);

            if (editorRenderer.isValid())
                editorRenderer.add(*source->playbackRegion);
        }
    }

    void destroyModel()
    {
        for (auto& source : sources)
        {
            if (source->playbackRegion == nullptr)
                continue;

            if (playbackRenderer.isValid())
                playbackRenderer.remove(*source->playbackRegion);

            if (editorRenderer.isValid())
                editorRenderer.remove(*source->playbackRegion);
        }

        for (auto& source : sources)
            source->playbackRegion.reset();

        for (auto& source : sources)
            source->modification.reset();

        for (auto& source : sources)
            source->audioSource.reset();

        sources.clear();
        regionSequence.reset();
        musicalContext.reset();
    }

    juce::MemoryBlock captureArchive()
    {
        juce::MemoryBlock result;

        if (documentController == nullptr)
            return result;

        ArchivingController::Writer writer;
        auto& dc = documentController->getDocumentController();
        bool ok = false;

        if (dc.supportsPartialPersistency())
            ok = dc.storeObjectsToArchive(ArchivingController::WriterConverter::toHostRef(&writer),
                                          nullptr);
        else
            ok = dc.storeDocumentToArchive(ArchivingController::WriterConverter::toHostRef(&writer));

        if (ok && !writer.bytes.empty())
            result.replaceAll(writer.bytes.data(), writer.bytes.size());

        return result;
    }

    bool restoreArchive(const void* data, size_t size)
    {
        if (documentController == nullptr || data == nullptr || size == 0)
            return false;

        ArchivingController::Reader reader;
        reader.bytes = static_cast<const ARA::ARAByte*>(data);
        reader.size = size;

        auto& dc = documentController->getDocumentController();
        const auto readerRef = ArchivingController::ReaderConverter::toHostRef(&reader);

        if (dc.supportsPartialPersistency())
        {
            juce::ARAEditGuard editGuard(dc);
            return dc.restoreObjectsFromArchive(readerRef, nullptr);
        }

        const bool began = dc.beginRestoringDocumentFromArchive(readerRef);
        const bool ended = began && dc.endRestoringDocumentFromArchive(readerRef);
        return began && ended;
    }

    void setTransport(double startBeat,
                      double bpmIn,
                      int beatsPerBarIn,
                      bool isPlaying,
                      bool isLooping,
                      double loopStartBeat,
                      double loopEndBeat,
                      double sampleRateIn)
    {
        const double clampedBpm = juce::jlimit(20.0, 300.0, bpmIn);
        const double secondsPerBeat = 60.0 / clampedBpm;
        const double seconds = juce::jmax(0.0, startBeat) * secondsPerBeat;

        playing.store(isPlaying);
        looping.store(isLooping);
        timeSeconds.store(seconds);
        bpmValue.store(clampedBpm);
        ppqPosition.store(juce::jmax(0.0, startBeat));
        timeSigNumerator.store(juce::jmax(1, beatsPerBarIn));
        loopStartPpq.store(loopStartBeat);
        loopEndPpq.store(loopEndBeat);
        juce::ignoreUnused(sampleRateIn);
    }
};

//==============================================================================
AraPluginInstance::AraPluginInstance(std::unique_ptr<juce::AudioPluginInstance> innerIn)
    : inner(std::move(innerIn)), impl(std::make_unique<Impl>())
{
    jassert(inner != nullptr);

    for (auto isInput : { true, false })
        matchBuses(isInput);

    setBusesLayout(inner->getBusesLayout());
    inner->setPlayHead(this);
}

AraPluginInstance::~AraPluginInstance()
{
    impl.reset();
    inner.reset();
}

std::shared_ptr<AraPluginInstance> AraPluginInstance::create(
    std::unique_ptr<juce::AudioPluginInstance> inner,
    const juce::String& trackName,
    const std::vector<Clip>& clips,
    double bpm,
    int beatsPerBar,
    double sampleRate,
    int blockSize,
    juce::String& error)
{
    if (inner == nullptr)
    {
        error = "The plug-in could not be loaded.";
        return {};
    }

    struct FactoryState
    {
        juce::ARAFactoryWrapper factory;
        juce::WaitableEvent finished;
    };

    auto state = std::make_shared<FactoryState>();
    juce::createARAFactoryAsync(*inner, [state](juce::ARAFactoryWrapper factory)
    {
        state->factory = std::move(factory);
        state->finished.signal();
    });

    if (!state->finished.wait(10000))
    {
        error = "The ARA plug-in did not respond.";
        return {};
    }

    if (state->factory.get() == nullptr)
    {
        error = "The plug-in does not provide an ARA interface.";
        return {};
    }

    auto instance = std::shared_ptr<AraPluginInstance>(
        new AraPluginInstance(std::move(inner)));

    if (!instance->impl->initialise(*instance->inner, state->factory, trackName, clips, bpm,
                                    beatsPerBar, sampleRate, blockSize, error))
        return {};

    return instance;
}

void AraPluginInstance::setTransport(double startBeat,
                                     double bpm,
                                     int beatsPerBar,
                                     bool playing,
                                     bool looping,
                                     double loopStartBeat,
                                     double loopEndBeat,
                                     double sampleRate)
{
    impl->setTransport(startBeat, bpm, beatsPerBar, playing, looping, loopStartBeat, loopEndBeat,
                       sampleRate);
}

bool AraPluginInstance::updateForProject(const std::vector<Clip>& clips,
                                         double bpm,
                                         int beatsPerBar,
                                         double sampleRate,
                                         int blockSizeIn)
{
    const double clampedBpm = juce::jlimit(20.0, 300.0, bpm);
    const int safeBeatsPerBar = juce::jmax(1, beatsPerBar);
    const double safeSampleRate = juce::jmax(1.0, sampleRate);
    const int safeBlockSize = juce::jmax(1, blockSizeIn);
    const auto newFingerprint =
        makeFingerprint(clips, clampedBpm, safeBeatsPerBar, safeSampleRate, safeBlockSize);

    if (newFingerprint == impl->fingerprint)
        return false;

    const juce::SpinLock::ScopedLockType lock(processingLock);
    const bool wasPrepared = impl->prepared;

    if (wasPrepared)
    {
        inner->releaseResources();
        impl->prepared = false;
    }

    auto archive = impl->captureArchive();
    impl->destroyModel();
    impl->bpm = clampedBpm;
    impl->beatsPerBar = safeBeatsPerBar;
    impl->sampleRate = safeSampleRate;
    impl->blockSize = safeBlockSize;

    if (impl->content != nullptr)
        impl->content->setTempo(clampedBpm, safeBeatsPerBar);

    impl->buildModel(*inner, clips, safeSampleRate, clampedBpm, safeBeatsPerBar);

    if (archive.getSize() > 0)
        impl->restoreArchive(archive.getData(), archive.getSize());

    impl->fingerprint = newFingerprint;

    if (wasPrepared)
    {
        inner->setRateAndBufferSizeDetails(safeSampleRate, safeBlockSize);
        inner->prepareToPlay(safeSampleRate, safeBlockSize);
        impl->prepared = true;
    }

    return true;
}

juce::Optional<juce::AudioPlayHead::PositionInfo> AraPluginInstance::getPosition() const
{
    PositionInfo info;
    const double seconds = impl->timeSeconds.load();
    const double bpm = impl->bpmValue.load();
    const double ppq = impl->ppqPosition.load();
    const int beatsPerBar = impl->timeSigNumerator.load();
    const bool looping = impl->looping.load();

    info.setTimeInSeconds(seconds);
    info.setTimeInSamples(static_cast<juce::int64>(std::llround(seconds * impl->sampleRate)));
    info.setBpm(bpm);
    info.setPpqPosition(ppq);
    info.setPpqPositionOfLastBarStart(ppq - std::fmod(ppq, static_cast<double>(beatsPerBar)));
    info.setTimeSignature(TimeSignature { beatsPerBar, 4 });
    info.setIsPlaying(impl->playing.load());
    info.setIsLooping(looping);

    if (looping)
        info.setLoopPoints(LoopPoints { impl->loopStartPpq.load(), impl->loopEndPpq.load() });

    return info;
}

const juce::String AraPluginInstance::getName() const
{
    return inner->getName();
}

juce::StringArray AraPluginInstance::getAlternateDisplayNames() const
{
    return inner->getAlternateDisplayNames();
}

double AraPluginInstance::getTailLengthSeconds() const
{
    return inner->getTailLengthSeconds();
}

bool AraPluginInstance::acceptsMidi() const
{
    return inner->acceptsMidi();
}

bool AraPluginInstance::producesMidi() const
{
    return inner->producesMidi();
}

juce::AudioProcessorEditor* AraPluginInstance::createEditor()
{
    const std::lock_guard<std::mutex> lock(editorMutex);
    return inner->createEditorAndMakeActive();
}

bool AraPluginInstance::hasEditor() const
{
    return inner->hasEditor();
}

int AraPluginInstance::getNumPrograms()
{
    return inner->getNumPrograms();
}

int AraPluginInstance::getCurrentProgram()
{
    return inner->getCurrentProgram();
}

void AraPluginInstance::setCurrentProgram(int index)
{
    inner->setCurrentProgram(index);
}

const juce::String AraPluginInstance::getProgramName(int index)
{
    return inner->getProgramName(index);
}

void AraPluginInstance::changeProgramName(int index, const juce::String& newName)
{
    inner->changeProgramName(index, newName);
}

void AraPluginInstance::getStateInformation(juce::MemoryBlock& destData)
{
    juce::MemoryBlock pluginState;
    juce::MemoryBlock archiveState;

    {
        const juce::SpinLock::ScopedLockType lock(processingLock);
        inner->getStateInformation(pluginState);
        archiveState = impl->captureArchive();
    }

    juce::XmlElement state("TandemAraState");
    state.createNewChildElement("plugin")->addTextElement(pluginState.toBase64Encoding());
    state.createNewChildElement("archive")->addTextElement(archiveState.toBase64Encoding());
    copyXmlToBinary(state, destData);
}

void AraPluginInstance::setStateInformation(const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0)
        return;

    juce::MemoryBlock pluginState;
    juce::MemoryBlock archiveState;

    if (auto xml = getXmlFromBinary(data, sizeInBytes))
    {
        if (xml->hasTagName("TandemAraState"))
        {
            if (auto* plugin = xml->getChildByName("plugin"))
                pluginState.fromBase64Encoding(plugin->getAllSubText());

            if (auto* archive = xml->getChildByName("archive"))
                archiveState.fromBase64Encoding(archive->getAllSubText());
        }
        else
        {
            pluginState.replaceAll(data, static_cast<size_t>(sizeInBytes));
        }
    }
    else
    {
        pluginState.replaceAll(data, static_cast<size_t>(sizeInBytes));
    }

    const juce::SpinLock::ScopedLockType lock(processingLock);
    const bool wasPrepared = impl->prepared;

    if (wasPrepared)
    {
        inner->releaseResources();
        impl->prepared = false;
    }

    if (pluginState.getSize() > 0)
        inner->setStateInformation(pluginState.getData(), static_cast<int>(pluginState.getSize()));

    if (archiveState.getSize() > 0)
        impl->restoreArchive(archiveState.getData(), archiveState.getSize());

    if (wasPrepared)
    {
        inner->setRateAndBufferSizeDetails(impl->sampleRate, impl->blockSize);
        inner->prepareToPlay(impl->sampleRate, impl->blockSize);
        impl->prepared = true;
    }
}

void AraPluginInstance::getCurrentProgramStateInformation(juce::MemoryBlock& destData)
{
    inner->getCurrentProgramStateInformation(destData);
}

void AraPluginInstance::setCurrentProgramStateInformation(const void* data, int sizeInBytes)
{
    inner->setCurrentProgramStateInformation(data, sizeInBytes);
}

void AraPluginInstance::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    const juce::SpinLock::ScopedLockType lock(processingLock);
    inner->setRateAndBufferSizeDetails(sampleRate, samplesPerBlock);
    inner->prepareToPlay(sampleRate, samplesPerBlock);
    impl->sampleRate = sampleRate;
    impl->blockSize = samplesPerBlock;
    impl->prepared = true;
}

void AraPluginInstance::releaseResources()
{
    const juce::SpinLock::ScopedLockType lock(processingLock);
    inner->releaseResources();
    impl->prepared = false;
}

void AraPluginInstance::memoryWarningReceived()
{
    inner->memoryWarningReceived();
}

void AraPluginInstance::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    const juce::SpinLock::ScopedTryLockType lock(processingLock);

    if (!lock.isLocked())
    {
        buffer.clear();
        return;
    }

    inner->processBlock(buffer, midiMessages);
}

void AraPluginInstance::processBlock(juce::AudioBuffer<double>& buffer,
                                     juce::MidiBuffer& midiMessages)
{
    const juce::SpinLock::ScopedTryLockType lock(processingLock);

    if (!lock.isLocked())
    {
        buffer.clear();
        return;
    }

    inner->processBlock(buffer, midiMessages);
}

void AraPluginInstance::processBlockBypassed(juce::AudioBuffer<float>& buffer,
                                             juce::MidiBuffer& midiMessages)
{
    const juce::SpinLock::ScopedTryLockType lock(processingLock);

    if (!lock.isLocked())
    {
        buffer.clear();
        return;
    }

    inner->processBlockBypassed(buffer, midiMessages);
}

void AraPluginInstance::processBlockBypassed(juce::AudioBuffer<double>& buffer,
                                             juce::MidiBuffer& midiMessages)
{
    const juce::SpinLock::ScopedTryLockType lock(processingLock);

    if (!lock.isLocked())
    {
        buffer.clear();
        return;
    }

    inner->processBlockBypassed(buffer, midiMessages);
}

bool AraPluginInstance::supportsDoublePrecisionProcessing() const
{
    return inner->supportsDoublePrecisionProcessing();
}

bool AraPluginInstance::supportsMPE() const
{
    return inner->supportsMPE();
}

bool AraPluginInstance::isMidiEffect() const
{
    return inner->isMidiEffect();
}

void AraPluginInstance::reset()
{
    inner->reset();
}

void AraPluginInstance::setNonRealtime(bool isNonRealtime) noexcept
{
    inner->setNonRealtime(isNonRealtime);
}

void AraPluginInstance::refreshParameterList()
{
    inner->refreshParameterList();
}

void AraPluginInstance::numChannelsChanged()
{
    inner->numChannelsChanged();
}

void AraPluginInstance::numBusesChanged()
{
    inner->numBusesChanged();
}

void AraPluginInstance::processorLayoutsChanged()
{
    inner->processorLayoutsChanged();
}

void AraPluginInstance::setPlayHead(juce::AudioPlayHead*)
{
    // The ARA wrapper owns the play head that it gives to the inner plug-in.
}

void AraPluginInstance::updateTrackProperties(const TrackProperties& properties)
{
    inner->updateTrackProperties(properties);
}

bool AraPluginInstance::isBusesLayoutSupported(const BusesLayout& layout) const
{
    return inner->checkBusesLayoutSupported(layout);
}

bool AraPluginInstance::canAddBus(bool) const
{
    return true;
}

bool AraPluginInstance::canRemoveBus(bool) const
{
    return true;
}

void AraPluginInstance::fillInPluginDescription(juce::PluginDescription& description) const
{
    inner->fillInPluginDescription(description);
}

void AraPluginInstance::matchBuses(bool isInput)
{
    const auto inBuses = inner->getBusCount(isInput);

    while (getBusCount(isInput) < inBuses)
        addBus(isInput);

    while (inBuses < getBusCount(isInput))
        removeBus(isInput);
}
} // namespace tandem

#else

namespace tandem
{
class AraPluginInstance::Impl final {};

AraPluginInstance::AraPluginInstance(std::unique_ptr<juce::AudioPluginInstance> innerIn)
    : inner(std::move(innerIn)), impl(std::make_unique<Impl>())
{
}

AraPluginInstance::~AraPluginInstance() = default;

std::shared_ptr<AraPluginInstance> AraPluginInstance::create(
    std::unique_ptr<juce::AudioPluginInstance>, const juce::String&, const std::vector<Clip>&,
    double, int, double, int, juce::String& error)
{
    error = "ARA hosting is not available on this platform.";
    return {};
}
} // namespace tandem

#endif
