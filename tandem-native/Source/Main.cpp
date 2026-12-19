#include <JuceHeader.h>
#include <atomic>
#include <cstdlib>
#include "MainComponent.h"
#include "PreferencesComponent.h"
#include "ProjectIO.h"
#include "ProjectImport.h"
#include "MusicBrainzClient.h"
#include "ReaScriptEngine.h"
#include "ReaScriptLibrary.h"
#include "Theme.h"

#ifndef TANDEM_COMMUNITY_SCRIPT_DIR
#define TANDEM_COMMUNITY_SCRIPT_DIR "tandem-native/tests/community-reascripts"
#endif

namespace
{
template <typename T>
T* findProjectDataChild(juce::Component& parent, const char* id)
{
    for (auto* child : parent.getChildren())
        if (child->getComponentID() == id)
            if (auto* typed = dynamic_cast<T*>(child))
                return typed;

    return nullptr;
}
} // namespace

class TandemApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Tandem"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise(const juce::String& commandLine) override
    {
        // Off-screen render used by the build check. It needs no desktop session.
        if (commandLine.contains("--selftest"))
        {
            setApplicationReturnValue(runSelfTest());
            quit();
            return;
        }

        if (commandLine.contains("--scripttest"))
        {
            setApplicationReturnValue(runScriptTest());
            quit();
            return;
        }

        if (commandLine.contains("--plugintest"))
        {
            setApplicationReturnValue(runPluginTest(commandLine));
            quit();
            return;
        }

        if (commandLine.contains("--aratest"))
        {
            setApplicationReturnValue(runAraTest(commandLine));
            quit();
            return;
        }

        if (commandLine.contains("--exporttest"))
        {
            setApplicationReturnValue(runExportTest());
            quit();
            return;
        }

        if (commandLine.contains("--iotest"))
        {
            setApplicationReturnValue(runIoTest());
            quit();
            return;
        }

        if (commandLine.contains("--crop"))
        {
            setApplicationReturnValue(runCrop(commandLine));
            quit();
            return;
        }

        if (commandLine.contains("--snapshot-prefs"))
        {
            renderPreferencesSnapshot(commandLine);
            quit();
            return;
        }

        if (commandLine.contains("--snapshot-piano"))
        {
            renderEditorSnapshot(commandLine, "--snapshot-piano", 1);
            quit();
            return;
        }

        if (commandLine.contains("--snapshot-automation"))
        {
            renderEditorSnapshot(commandLine, "--snapshot-automation", 2);
            quit();
            return;
        }

        if (commandLine.contains("--snapshot-settings"))
        {
            renderEditorSnapshot(commandLine, "--snapshot-settings", 3);
            quit();
            return;
        }

        if (commandLine.contains("--snapshot-modulations-packs"))
        {
            renderEditorSnapshot(commandLine, "--snapshot-modulations-packs", 15);
            quit();
            return;
        }

        if (commandLine.contains("--snapshot-reapack"))
        {
            renderEditorSnapshot(commandLine, "--snapshot-reapack", 17);
            quit();
            return;
        }

        if (commandLine.contains("--snapshot-scripts"))
        {
            renderEditorSnapshot(commandLine, "--snapshot-scripts", 16);
            quit();
            return;
        }

        if (commandLine.contains("--snapshot-project-data-match"))
        {
            renderEditorSnapshot(commandLine, "--snapshot-project-data-match", 19);
            quit();
            return;
        }

        if (commandLine.contains("--snapshot-project-data-min"))
        {
            renderEditorSnapshot(commandLine, "--snapshot-project-data-min", 18, 1080, 660);
            quit();
            return;
        }

        if (commandLine.contains("--snapshot-project-data"))
        {
            renderEditorSnapshot(commandLine, "--snapshot-project-data", 18);
            quit();
            return;
        }

        if (commandLine.contains("--snapshot-modulations-min"))
        {
            renderEditorSnapshot(commandLine, "--snapshot-modulations-min", 14, 1080, 660);
            quit();
            return;
        }

        if (commandLine.contains("--snapshot-modulations"))
        {
            renderEditorSnapshot(commandLine, "--snapshot-modulations", 14);
            quit();
            return;
        }

        if (commandLine.contains("--snapshot-audio"))
        {
            renderEditorSnapshot(commandLine, "--snapshot-audio", 13);
            quit();
            return;
        }

        if (commandLine.contains("--snapshot-inspector-bottom"))
        {
            renderEditorSnapshot(commandLine, "--snapshot-inspector-bottom", 12);
            quit();
            return;
        }

        if (commandLine.contains("--snapshot-inspector"))
        {
            renderEditorSnapshot(commandLine, "--snapshot-inspector", 4);
            quit();
            return;
        }

        if (commandLine.contains("--snapshot-metronome"))
        {
            renderEditorSnapshot(commandLine, "--snapshot-metronome", 6);
            quit();
            return;
        }

        if (commandLine.contains("--snapshot-record"))
        {
            renderEditorSnapshot(commandLine, "--snapshot-record", 7);
            quit();
            return;
        }

        if (commandLine.contains("--snapshot-advanced"))
        {
            renderEditorSnapshot(commandLine, "--snapshot-advanced", 9);
            quit();
            return;
        }

        if (commandLine.contains("--snapshot-click"))
        {
            renderEditorSnapshot(commandLine, "--snapshot-click", 10);
            quit();
            return;
        }

        if (commandLine.contains("--snapshot-autosave"))
        {
            renderEditorSnapshot(commandLine, "--snapshot-autosave", 11);
            quit();
            return;
        }

        if (commandLine.contains("--snapshot-min-settings"))
        {
            renderEditorSnapshot(commandLine, "--snapshot-min-settings", 3, 1080, 660);
            quit();
            return;
        }

        if (commandLine.contains("--snapshot-min"))
        {
            renderSizedSnapshot(commandLine, "--snapshot-min", 1080, 660);
            quit();
            return;
        }

        if (commandLine.contains("--snapshot"))
        {
            renderSnapshot(commandLine);
            quit();
            return;
        }

        mainWindow = std::make_unique<MainWindow>(getApplicationName());
    }

    void shutdown() override
    {
        mainWindow.reset();
    }

    void systemRequestedQuit() override
    {
        quit();
    }

    void anotherInstanceStarted(const juce::String&) override
    {
    }

private:
    static void renderSnapshot(const juce::String& commandLine)
    {
        auto path = commandLine.fromFirstOccurrenceOf("--snapshot", false, false).trim();
        auto output = path.isNotEmpty()
                          ? juce::File::getCurrentWorkingDirectory().getChildFile(path)
                          : juce::File::getCurrentWorkingDirectory().getChildFile("tandem-ui.png");

        tandem::MainComponent component;
        component.setSize(1440, 900);
        auto image = component.createComponentSnapshot(component.getLocalBounds(), true, 1.0f);

        juce::FileOutputStream stream(output);

        if (stream.openedOk())
        {
            juce::PNGImageFormat png;
            png.writeImageToStream(image, stream);
        }
    }

    static void renderSizedSnapshot(const juce::String& commandLine, const juce::String& flag,
                                    int width, int height)
    {
        auto path = commandLine.fromFirstOccurrenceOf(flag, false, false).trim();
        auto output = path.isNotEmpty()
                          ? juce::File::getCurrentWorkingDirectory().getChildFile(path)
                          : juce::File::getCurrentWorkingDirectory().getChildFile("tandem-min.png");

        tandem::MainComponent component;
        component.setSize(width, height);
        auto image = component.createComponentSnapshot(component.getLocalBounds(), true, 1.0f);

        juce::FileOutputStream stream(output);

        if (stream.openedOk())
        {
            juce::PNGImageFormat png;
            png.writeImageToStream(image, stream);
        }
    }

    static void renderEditorSnapshot(const juce::String& commandLine, const juce::String& flag,
                                     int editorIndex, int width = 1440, int height = 900)
    {
        auto path = commandLine.fromFirstOccurrenceOf(flag, false, false).trim();
        auto output = path.isNotEmpty()
                          ? juce::File::getCurrentWorkingDirectory().getChildFile(path)
                          : juce::File::getCurrentWorkingDirectory().getChildFile("tandem-editor.png");

        tandem::MainComponent component;
        component.setSize(width, height);
        component.showEditorForSnapshot(editorIndex);
        auto image = component.createComponentSnapshot(component.getLocalBounds(), true, 1.0f);

        juce::FileOutputStream stream(output);

        if (stream.openedOk())
        {
            juce::PNGImageFormat png;
            png.writeImageToStream(image, stream);
        }
    }

    class MainWindow final : public juce::DocumentWindow
    {
    public:
        explicit MainWindow(const juce::String& name)
            : DocumentWindow(name, tandem::Colour::bg, juce::DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar(true);
            setContentOwned(new tandem::MainComponent(), true);
            setResizable(true, true);
            setResizeLimits(1080, 660, 3200, 2000);
            centreWithSize(1440, 900);
            setVisible(true);
        }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }

    private:
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainWindow)
    };

    static void renderPreferencesSnapshot(const juce::String& commandLine)
    {
        auto path = commandLine.fromFirstOccurrenceOf("--snapshot-prefs", false, false).trim();
        auto output = path.isNotEmpty()
                          ? juce::File::getCurrentWorkingDirectory().getChildFile(path)
                          : juce::File::getCurrentWorkingDirectory().getChildFile(
                                "tandem-preferences.png");

        tandem::Project project;
        tandem::AudioEngine engine(project);
        tandem::PreferencesComponent preferences(engine, project);
        preferences.setSize(860, 600);

        auto image = preferences.createComponentSnapshot(preferences.getLocalBounds(), true, 1.0f);
        juce::FileOutputStream stream(output);

        if (stream.openedOk())
        {
            juce::PNGImageFormat png;
            png.writeImageToStream(image, stream);
        }
    }

    // Diagnostic helper: crop and zoom a rendered preview so small text can be checked.
    static int runCrop(const juce::String& commandLine)
    {
        auto tokens = juce::StringArray::fromTokens(commandLine, " ", "\"");
        const int index = tokens.indexOf("--crop");

        if (index < 0 || tokens.size() < index + 8)
            return 1;

        auto image = juce::ImageFileFormat::loadFrom(
            juce::File::getCurrentWorkingDirectory().getChildFile(tokens[index + 1]));

        if (!image.isValid())
            return 1;

        const int x = tokens[index + 2].getIntValue();
        const int y = tokens[index + 3].getIntValue();
        const int w = tokens[index + 4].getIntValue();
        const int h = tokens[index + 5].getIntValue();
        const float zoom = tokens[index + 7].getFloatValue();

        juce::Image cropped(juce::Image::ARGB, juce::jmax(1, static_cast<int>(w * zoom)),
                            juce::jmax(1, static_cast<int>(h * zoom)), true);
        juce::Graphics g(cropped);
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        g.drawImage(image, 0, 0, cropped.getWidth(), cropped.getHeight(), x, y, w, h, false);

        juce::FileOutputStream stream(
            juce::File::getCurrentWorkingDirectory().getChildFile(tokens[index + 6]));

        if (!stream.openedOk())
            return 1;

        juce::PNGImageFormat png;
        png.writeImageToStream(cropped, stream);
        return 0;
    }

    static int runPluginTest(const juce::String& commandLine)
    {
        auto path = commandLine.fromFirstOccurrenceOf("--plugintest", false, false).trim();
        path = path.unquoted();
        auto file = juce::File::isAbsolutePath(path)
                        ? juce::File(path)
                        : juce::File::getCurrentWorkingDirectory().getChildFile(path);

        if (!file.exists())
        {
            std::cout << "plugin not found: " << file.getFullPathName() << std::endl;
            return 1;
        }

        tandem::PluginHost host;
        juce::OwnedArray<juce::PluginDescription> found;
        auto& formats = host.getFormatManager();

        auto scan = [&](const juce::File& target)
        {
            for (int index = 0; index < formats.getNumFormats(); ++index)
            {
                auto* format = formats.getFormat(index);

                if (format == nullptr)
                    continue;

                const auto name = format->getName();

                if (!name.containsIgnoreCase("VST3") && !name.containsIgnoreCase("AudioUnit")
                    && !name.containsIgnoreCase("CLAP"))
                    continue;

                format->findAllTypesForFile(found, target.getFullPathName());
            }
        };

        if (file.isDirectory())
        {
            juce::Array<juce::File> candidates;
            file.findChildFiles(candidates, juce::File::findFilesAndDirectories, true,
                                "*.vst3;*.clap;*.component");

            for (const auto& candidate : candidates)
                if (candidate.isDirectory() || candidate.hasFileExtension("clap"))
                    scan(candidate);
        }
        else
        {
            scan(file);
        }

        std::cout << "found " << found.size() << " plug-in(s) in " << file.getFileName() << std::endl;

        const juce::PluginDescription* instrumentDescription = nullptr;
        const juce::PluginDescription* effectDescription = nullptr;

        for (const auto* description : found)
        {
            std::cout << "  " << description->name << " [" << description->pluginFormatName << "]"
                      << (description->isInstrument ? " instrument" : " effect") << std::endl;

            if (description->isInstrument && instrumentDescription == nullptr)
                instrumentDescription = description;
            else if (!description->isInstrument && effectDescription == nullptr)
                effectDescription = description;
        }

        if (instrumentDescription == nullptr || effectDescription == nullptr)
        {
            std::cout << "need one instrument and one effect plug-in" << std::endl;
            return 1;
        }

        bool scanOk = true;

        if (std::getenv("TANDEM_TEST_SCAN") != nullptr)
        {
            host.startScan();

            for (int wait = 0; wait < 400 && host.isScanning(); ++wait)
                juce::Thread::sleep(25);

            const auto scanned = host.getPlugins();
            int instruments = 0;
            int effects = 0;

            for (const auto& item : scanned)
            {
                if (item.isInstrument)
                    ++instruments;
                else
                    ++effects;
            }

            std::cout << "scan: " << scanned.size() << " plug-ins, AAX matches: "
                      << host.getAaxCompanions().size() << ", " << host.getStatus()
                      << std::endl;
            scanOk = !host.isScanning() && instruments > 0 && effects > 0;
        }

        constexpr double sampleRate = 44100.0;
        constexpr int blockSize = 512;
        tandem::Project project;

        for (size_t index = 0; index < project.tracks.size(); ++index)
            project.tracks[index]->mute.store(index != 2);

        auto& track = *project.tracks[2];
        track.clips.clear();
        track.volumeAutomation.clear();
        track.panAutomation.clear();
        track.modRack = tandem::ModRack();
        tandem::Clip clip;
        clip.name = "Plugin test";
        clip.start = 0.0;
        clip.length = 1.0;
        clip.colour = track.colour;
        clip.notes.push_back({ 60, 0.0, 1.0, 0.8f });
        track.clips.push_back(clip);

        auto renderPeaks = [&](double earlyEnd, double lateStart, double lateEnd)
        {
            tandem::AudioEngine engine(project);
            engine.seek(0.0);
            engine.play(0.0);
            juce::AudioBuffer<float> buffer(2, blockSize);
            float earlyPeak = 0.0f;
            float latePeak = 0.0f;
            const int blocks = static_cast<int>(lateEnd * sampleRate / blockSize);

            for (int block = 0; block < blocks; ++block)
            {
                buffer.clear();
                float* channels[2] = { buffer.getWritePointer(0), buffer.getWritePointer(1) };
                engine.audioDeviceIOCallbackWithContext(nullptr, 0, channels, 2, blockSize, {});
                const double time = block * blockSize / sampleRate;
                const float magnitude = buffer.getMagnitude(0, blockSize);

                if (time < earlyEnd)
                    earlyPeak = juce::jmax(earlyPeak, magnitude);

                if (time >= lateStart && time < lateEnd)
                    latePeak = juce::jmax(latePeak, magnitude);
            }

            return std::make_pair(earlyPeak, latePeak);
        };

        juce::String error;

        if (!host.loadPlugin(track, *instrumentDescription, true, sampleRate, blockSize, error))
        {
            std::cout << "instrument load failed: " << error << std::endl;
            return 1;
        }

        if (!track.instrumentPlugin->getParameters().isEmpty())
            track.instrumentPlugin->getParameters()[0]->setValue(0.5f);

        const auto instrumentState = tandem::PluginHost::captureState(*track.instrumentPlugin);
        host.unloadPlugin(track, true);

        if (!host.loadPlugin(track, *instrumentDescription, true, sampleRate, blockSize, error))
        {
            std::cout << "instrument reload failed: " << error << std::endl;
            return 1;
        }

        const bool instrumentStateOk = tandem::PluginHost::restoreState(*track.instrumentPlugin,
                                                                        instrumentState)
                                       && instrumentState.isNotEmpty()
                                       && instrumentState
                                              == tandem::PluginHost::captureState(
                                                  *track.instrumentPlugin);
        const auto withoutEffect = renderPeaks(0.45, 2.2, 2.9);
        std::cout << "instrument peaks: early=" << withoutEffect.first
                  << " late=" << withoutEffect.second << " state="
                  << (instrumentStateOk ? "ok" : "fail") << std::endl;

        if (!host.loadPlugin(track, *effectDescription, false, sampleRate, blockSize, error))
        {
            std::cout << "effect load failed: " << error << std::endl;
            return 1;
        }

        if (!track.plugin->getParameters().isEmpty())
            track.plugin->getParameters()[0]->setValue(0.25f);

        const auto effectState = tandem::PluginHost::captureState(*track.plugin);
        host.unloadPlugin(track, false);

        if (!host.loadPlugin(track, *effectDescription, false, sampleRate, blockSize, error))
        {
            std::cout << "effect reload failed: " << error << std::endl;
            return 1;
        }

        const bool effectStateOk = tandem::PluginHost::restoreState(*track.plugin, effectState)
                                   && effectState.isNotEmpty()
                                   && effectState
                                          == tandem::PluginHost::captureState(*track.plugin);
        const auto withEffect = renderPeaks(0.45, 2.2, 2.9);
        std::cout << "effect peaks: early=" << withEffect.first << " late=" << withEffect.second
                  << " state=" << (effectStateOk ? "ok" : "fail") << std::endl;

        const bool ok = scanOk && instrumentStateOk && effectStateOk
                        && withoutEffect.first > 0.002f && withoutEffect.second < 0.0005f
                        && withEffect.first < withoutEffect.first * 0.7f
                        && withEffect.second < 0.0005f;
        std::cout << "plug-in host: " << (ok ? "ok" : "fail") << std::endl;
        return ok ? 0 : 1;
    }

    static int runAraTest(const juce::String& commandLine)
    {
        auto path = commandLine.fromFirstOccurrenceOf("--aratest", false, false).trim();
        path = path.unquoted();
        auto file = juce::File::isAbsolutePath(path)
                        ? juce::File(path)
                        : juce::File::getCurrentWorkingDirectory().getChildFile(path);

        if (!file.exists())
        {
            std::cout << "plugin not found: " << file.getFullPathName() << std::endl;
            return 1;
        }

        tandem::PluginHost host;
        juce::OwnedArray<juce::PluginDescription> found;
        auto& formats = host.getFormatManager();

        auto scan = [&](const juce::File& target)
        {
            for (int index = 0; index < formats.getNumFormats(); ++index)
            {
                auto* format = formats.getFormat(index);

                if (format == nullptr)
                    continue;

                const auto name = format->getName();

                if (!name.containsIgnoreCase("VST3") && !name.containsIgnoreCase("AudioUnit"))
                    continue;

                format->findAllTypesForFile(found, target.getFullPathName());
            }
        };

        if (file.isDirectory())
        {
            juce::Array<juce::File> candidates;
            file.findChildFiles(candidates, juce::File::findFilesAndDirectories, true,
                                "*.vst3;*.component");

            for (const auto& candidate : candidates)
                if (candidate.isDirectory())
                    scan(candidate);
        }
        else
        {
            scan(file);
        }

        std::cout << "found " << found.size() << " plug-in(s) in " << file.getFileName() << std::endl;

        const juce::PluginDescription* araDescription = nullptr;
        const juce::PluginDescription* plainDescription = nullptr;

        for (const auto* description : found)
        {
            std::cout << "  " << description->name << " [" << description->pluginFormatName << "]"
                      << (description->hasARAExtension ? " ARA" : "") << std::endl;

            if (description->hasARAExtension && araDescription == nullptr)
                araDescription = description;

            if (!description->isInstrument && plainDescription == nullptr)
                plainDescription = description;
        }

        if (araDescription == nullptr)
        {
            std::cout << "no ARA-capable plug-in found" << std::endl;
            return 1;
        }

        constexpr double sampleRate = 44100.0;
        constexpr int blockSize = 512;
        constexpr double bpm = 120.0;
        constexpr int beatsPerBar = 4;

        tandem::Project project;
        project.clearTracks();
        project.bpm.store(bpm);
        project.beatsPerBar.store(beatsPerBar);
        project.bars.store(2);
        project.masterGain.store(1.0f);

        auto track = std::make_unique<tandem::Track>();
        track->name = "ARA test";
        track->instrument = "Audio";
        track->colour = tandem::Colour::trackTeal;
        track->gain.store(1.0f);

        tandem::Clip clip;
        clip.id = "ara-test-clip";
        clip.name = "ARA test clip";
        clip.start = 0.0;
        clip.length = 2.0; // one second at 120 bpm
        clip.colour = track->colour;
        clip.audioFile = juce::File::getSpecialLocation(juce::File::tempDirectory)
                             .getChildFile("tandem-ara-test.wav");
        clip.audioSampleRate = sampleRate;
        clip.audioBuffer = std::make_shared<juce::AudioBuffer<float>>(2, 44100);

        for (int channel = 0; channel < 2; ++channel)
        {
            auto* samples = clip.audioBuffer->getWritePointer(channel);

            for (int sample = 0; sample < clip.audioBuffer->getNumSamples(); ++sample)
                samples[sample] = 0.5f
                                  * std::sin(juce::MathConstants<float>::twoPi * 220.0f
                                             * static_cast<float>(sample) / static_cast<float>(sampleRate));
        }

        track->clips.push_back(clip);
        project.tracks.push_back(std::move(track));
        auto& testTrack = *project.tracks.front();

        juce::String error;

        if (!host.loadPlugin(testTrack, *araDescription, false, sampleRate, blockSize, error, true,
                             bpm, beatsPerBar, testTrack.name))
        {
            std::cout << "ARA load failed: " << error << std::endl;
            return 1;
        }

        const bool flagOk = testTrack.pluginAra && testTrack.plugin != nullptr;
        const auto firstState = tandem::PluginHost::captureState(*testTrack.plugin);
        const bool archiveOk = firstState.isNotEmpty();
        std::cout << "ARA load: " << (flagOk ? "ok" : "fail") << ", state bytes="
                  << firstState.length() << std::endl;

        auto renderPeaks = [&](double earlyEndSeconds, double earlyStartSeconds,
                               double lateStartSeconds, double lateEndSeconds)
        {
            tandem::AudioEngine engine(project);
            engine.seek(0.0);
            engine.play(0.0);
            juce::AudioBuffer<float> buffer(2, blockSize);
            float earlyPeak = 0.0f;
            float latePeak = 0.0f;
            const int blocks = static_cast<int>(lateEndSeconds * sampleRate / blockSize);

            for (int block = 0; block < blocks; ++block)
            {
                buffer.clear();
                float* channels[2] = { buffer.getWritePointer(0), buffer.getWritePointer(1) };
                engine.audioDeviceIOCallbackWithContext(nullptr, 0, channels, 2, blockSize, {});
                const double time = block * blockSize / sampleRate;
                const float magnitude = buffer.getMagnitude(0, blockSize);

                if (time >= earlyStartSeconds && time < earlyEndSeconds)
                    earlyPeak = juce::jmax(earlyPeak, magnitude);

                if (time >= lateStartSeconds && time < lateEndSeconds)
                    latePeak = juce::jmax(latePeak, magnitude);
            }

            return std::make_pair(earlyPeak, latePeak);
        };

        const auto beforeMove = renderPeaks(0.45, 0.02, 1.3, 1.8);
        std::cout << "ARA render peaks: early=" << beforeMove.first
                  << " late=" << beforeMove.second << std::endl;

        // Move the clip by one beat (0.5 seconds) and check that the document follows.
        testTrack.clips[0].start = 1.0;
        host.refreshAraInstances(project, sampleRate, blockSize);
        const auto afterMove = renderPeaks(0.45, 0.02, 0.62, 0.85);
        std::cout << "ARA moved peaks: early=" << afterMove.first
                  << " late=" << afterMove.second << std::endl;

        // State round trip, including the ARA archive.
        host.unloadPlugin(testTrack, false);
        const bool reloaded = host.loadPlugin(testTrack, *araDescription, false, sampleRate,
                                              blockSize, error, true, bpm, beatsPerBar,
                                              testTrack.name);
        const bool restored = reloaded
                              && tandem::PluginHost::restoreState(*testTrack.plugin, firstState);
        const auto secondState =
            testTrack.plugin != nullptr ? tandem::PluginHost::captureState(*testTrack.plugin)
                                        : juce::String();
        const bool stateOk = restored && secondState.isNotEmpty()
                             && secondState == firstState;
        std::cout << "ARA state: " << (stateOk ? "ok" : "fail") << std::endl;

        const bool ok = flagOk && archiveOk && beforeMove.first > 0.05f
                        && beforeMove.second < 0.02f && afterMove.first < 0.02f
                        && afterMove.second > 0.05f && stateOk;
        std::cout << "ara host: " << (ok ? "ok" : "fail") << std::endl;
        return ok ? 0 : 1;
    }

    static int runScriptTest()
    {
        const auto temp = juce::File::getSpecialLocation(juce::File::tempDirectory)
                              .getChildFile("tandem-script-test");
        temp.deleteRecursively();
        temp.createDirectory();

        bool ok = true;
        const auto check = [&ok](bool condition, const juce::String& label)
        {
            std::cout << label << ": " << (condition ? "ok" : "fail") << std::endl;

            if (!condition)
                ok = false;
        };

        tandem::Project project;
        project.clearTracks();
        project.markers.clear();
        project.name = "Script Test";
        project.bpm.store(120.0);
        project.beatsPerBar.store(4);
        project.bars.store(4);
        project.masterGain.store(1.0f);

        tandem::ReaScriptEngine engine(project);
        engine.setAppRoot(temp);
        engine.clearOutput();
        engine.resetModified();

        const char* scriptText = R"LUA(
-- @description Tandem script engine test
-- @author Tandem
-- @version 1.0
local r = reaper

assert(r.APIExists("GetTrack"))
assert(not r.APIExists("MIDI_GetAllEvts"))
assert(r.GetProjectName(0) == "Script Test")

r.SetCurrentBPM(0, 120, false)
r.InsertTrackAtIndex(0, true)
local t = r.GetTrack(0, 0)
assert(t ~= nil)
assert(r.CountTracks(0) == 1)
local okName, initialName = r.GetTrackName(t)
assert(okName and initialName == "Track 1")
assert(r.GetSetMediaTrackInfo_String(t, "P_NAME", "Scripted", true))
r.SetMediaTrackInfo_Value(t, "D_VOL", 0.42)
r.SetMediaTrackInfo_Value(t, "D_PAN", -0.25)
r.SetMediaTrackInfo_Value(t, "B_MUTE", 1)
r.SetMediaTrackInfo_Value(t, "I_CUSTOMCOLOR", r.ColorToNative(255, 64, 32))
assert(r.GetSetMediaTrackInfo_String(t, "P_EXT:tag", "kept", true))
local _, tag = r.GetSetMediaTrackInfo_String(t, "P_EXT:tag", "", false)
assert(tag == "kept")
local cr, cg, cb = r.ColorFromNative(r.ColorToNative(1, 2, 3))
assert(cr == 1 and cg == 2 and cb == 3)

local item = r.AddMediaItemToTrack(t)
assert(item ~= nil)
assert(r.CountTrackMediaItems(t) == 1)
assert(r.GetTrackMediaItem(t, 0) == item)
assert(r.SetMediaItemInfo_Value(item, "D_POSITION", 2.0))
assert(r.SetMediaItemInfo_Value(item, "D_LENGTH", 1.5))
assert(r.SetMediaItemInfo_Value(item, "D_VOL", 0.8))
assert(math.abs(r.GetMediaItemInfo_Value(item, "D_POSITION") - 2.0) < 0.001)
assert(math.abs(r.GetMediaItemInfo_Value(item, "D_LENGTH") - 1.5) < 0.001)
assert(math.abs(r.GetMediaItemInfo_Value(item, "D_VOL") - 0.8) < 0.001)

local take = r.GetActiveTake(item)
assert(take ~= nil)
assert(r.GetSetMediaItemTakeInfo_String(take, "P_NAME", "Scripted item", true))
assert(r.GetTakeName(take) == "Scripted item")
assert(r.TakeIsMIDI(take))
local source = r.GetMediaItemTake_Source(take)
assert(source ~= nil)
local srcLen, isQN = r.GetMediaSourceLength(source)
assert(math.abs(srcLen - 3.0) < 0.001 and isQN)

assert(r.MIDI_InsertNote(take, false, false, 0, 960, 0, 60, 100, true))
local okCount, notes = r.MIDI_CountEvts(take)
assert(okCount and notes == 1)
local okGet, sel, muted, s, e, chan, pitch, vel = r.MIDI_GetNote(take, 0)
assert(okGet and pitch == 60 and vel == 100 and math.abs(s) < 0.001 and math.abs(e - 960) < 0.001)
assert(r.MIDI_SetNote(take, 0, false, false, 480, 1440, 0, 62, 64, true))
local _, _, _, s2, e2, _, pitch2, vel2 = r.MIDI_GetNote(take, 0)
assert(pitch2 == 62 and vel2 == 64 and math.abs(s2 - 480) < 0.001 and math.abs(e2 - 1440) < 0.001)

local markerIndex = r.AddProjectMarker2(0, false, 4.0, 0, "Marked", -1, r.ColorToNative(255, 0, 0))
assert(markerIndex == 0)
local mok, markerCount, regionCount = r.CountProjectMarkers(0)
assert(mok and markerCount == 1 and regionCount == 0)
local mret, misRegion, mpos, mend, mname, mnumber, mcolor = r.EnumProjectMarkers3(0, 0)
assert(mret and not misRegion and mname == "Marked" and mnumber == 0 and math.abs(mpos - 4.0) < 0.001)
local secondMarker = r.AddProjectMarker(0, false, 6.0, 0, "Temp", -1)
assert(secondMarker == 1)
assert(r.DeleteProjectMarker(0, 1, false))
local _, countAfter = r.CountProjectMarkers(0)
assert(countAfter == 1)

r.GetSet_LoopTimeRange(true, true, 1.0, 3.0, false)
local ls, le = r.GetSet_LoopTimeRange(false, true, 0, 0, false)
assert(math.abs(ls - 1.0) < 0.001 and math.abs(le - 3.0) < 0.001)

r.OnPlayButton()
assert(r.GetPlayState() == 1)
r.Main_OnCommand(1016, 0)
assert(r.GetPlayState() == 0)
r.SetEditCurPos(1.0, false, false)
assert(math.abs(r.GetCursorPosition() - 1.0) < 0.001)

r.SetExtState("TandemTest", "hello", "world", true)
assert(r.HasExtState("TandemTest", "hello"))
assert(r.GetExtState("TandemTest", "hello") == "world")
assert(r.SetProjExtState(0, "TandemTest", "alpha", "beta") == 0)
local pret, pval = r.GetProjExtState(0, "TandemTest", "alpha")
assert(pret == 1 and pval == "beta")
local eok, ekey, eval = r.EnumProjExtState(0, "TandemTest", 0)
assert(eok and ekey == "alpha" and eval == "beta")

assert(math.abs(r.TimeMap_timeToQN(2.0) - 4.0) < 0.001)
assert(math.abs(r.TimeMap_QNToTime(4.0) - 2.0) < 0.001)
assert(math.abs(r.TimeMap2_timeToQN(0, 1.0) - 2.0) < 0.001)
assert(math.abs(r.TimeMap2_QNToTime(0, 2.0) - 1.0) < 0.001)
local beatsInBar, measure, bpb, fullBeats, denom = r.TimeMap2_timeToBeats(0, 4.0)
assert(bpb == 4 and denom == 4 and math.abs(fullBeats - 8.0) < 0.001)

assert(math.abs(r.GetProjectLength(0) - 8.0) < 0.001)
assert(r.GetSetProjectInfo_String(0, "PROJECT_TITLE", "Script Title", true))
local _, title = r.GetSetProjectInfo_String(0, "PROJECT_TITLE", "", false)
assert(title == "Script Title")
assert(r.GetSetProjectInfo(0, "PROJECT_SRATE", 48000, true) == 48000)
local bpm, bpi = r.GetProjectTimeSignature2(0)
assert(bpm == 120 and bpi == 4)

local legacy = RPR_CountTracks(0)
assert(legacy == 1)
assert(RPR_APIExists("GetTrack"))

r.ShowConsoleMsg("script-test-ok\n")
print("legacy", legacy)
)LUA";

        juce::String error;
        const bool ran = engine.runText(scriptText, "reascript-test", error);
        check(ran && error.isEmpty(), "script run");

        if (!ran)
            std::cout << "script error: " << error << std::endl;

        const auto& output = engine.getOutput();
        check(output.contains("script-test-ok") && output.contains("legacy\t1"), "console output");
        check(engine.wasProjectModified(), "project modified flag");
        check(std::abs(project.bpm.load() - 120.0) < 0.001, "tempo");
        check(project.name == "Script Title", "project title");
        check(project.tracks.size() == 1, "track count");

        if (!project.tracks.empty())
        {
            const auto& track = *project.tracks.front();
            check(track.name == "Scripted", "track name");
            check(std::abs(track.gain.load() - 0.42f) < 0.001f, "track volume");
            check(std::abs(track.pan.load() - (-0.25f)) < 0.001f, "track pan");
            check(track.mute.load(), "track mute");
            check(track.colour.getRed() == 255 && track.colour.getGreen() == 64
                      && track.colour.getBlue() == 32,
                  "track colour");
            const auto tagEntry = track.extState.find("P_EXT:tag");
            check(tagEntry != track.extState.end() && tagEntry->second == "kept",
                  "track ext state");
            check(track.clips.size() == 1, "item count");

            if (!track.clips.empty())
            {
                const auto& clip = track.clips.front();
                check(clip.name == "Scripted item", "item name");
                check(std::abs(clip.start - 4.0) < 0.001, "item position");
                check(std::abs(clip.length - 3.0) < 0.001, "item length");
                check(std::abs(clip.gain - 0.8f) < 0.001f, "item volume");
                check(clip.notes.size() == 1, "note count");

                if (!clip.notes.empty())
                {
                    const auto& note = clip.notes.front();
                    check(note.pitch == 62, "note pitch");
                    check(std::abs(note.start - 0.5) < 0.001, "note start");
                    check(std::abs(note.length - 1.0) < 0.001, "note length");
                    check(std::abs(note.velocity - 64.0f / 127.0f) < 0.01f, "note velocity");
                }
            }
        }

        check(project.markers.size() == 1 && project.markers.front().name == "Marked"
                  && std::abs(project.markers.front().beat - 8.0) < 0.001,
              "markers");
        check(std::abs(project.loopStart.load() - 2.0) < 0.001
                  && std::abs(project.loopEnd.load() - 6.0) < 0.001,
              "loop points");
        check(project.extState["TandemTest"]["alpha"] == "beta", "project ext state");
        check(temp.getChildFile("reaper-extstate.json").existsAsFile(), "ext state file");

        tandem::ReaScriptEngine secondEngine(project);
        secondEngine.setAppRoot(temp);
        juce::String secondError;
        const bool persisted = secondEngine.runText(
            "assert(reaper.GetExtState('TandemTest', 'hello') == 'world')",
            "ext-state-check", secondError);
        check(persisted, "persistent ext state");

        juce::String thrownError;
        const bool thrown = engine.runText("error('boom')", "error-test", thrownError);
        check(!thrown && thrownError.contains("boom"), "script error message");

        juce::String exitError;
        const bool exited = engine.runText("os.exit(0)", "exit-test", exitError);
        check(!exited && exitError.contains("disabled"), "os.exit blocked");

        // ReaPack add-on import, install and run.
        const auto repo = temp.getChildFile("repo");
        repo.createDirectory();
        repo.getChildFile("hello.lua")
            .replaceWithText(
                "-- @description Hello ReaPack\n"
                "-- @author Tandem\n"
                "-- @version 1.0\n"
                "local r = reaper\n"
                "if r.CountTracks(0) == 0 then r.InsertTrackAtIndex(0, true) end\n"
                "r.GetSetMediaTrackInfo_String(r.GetTrack(0, 0), 'P_NAME', 'Addon Works', true)\n"
                "local ok, msg = pcall(require, 'helper')\n"
                "assert(ok, msg)\n"
                "r.ShowConsoleMsg('addon-ok ' .. tostring(helperValue) .. '\\n')\n");
        repo.getChildFile("helper.lua").replaceWithText("helperValue = 42\n");
        repo.getChildFile("demo.jsfx").replaceWithText("@init\n// JSFX test file\n");
        repo.getChildFile("demo.eel").replaceWithText("// EEL2 test file\n");
        repo.getChildFile("demo.ext").replaceWithText("not a real extension\n");
        const auto indexFile = repo.getChildFile("index.xml");
        indexFile.replaceWithText(
            "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
            "<index version=\"1\" name=\"Tandem Test Repo\">\n"
            "  <category name=\"Tests\">\n"
            "    <reapack name=\"Hello ReaPack.lua\" type=\"script\" desc=\"Hello ReaPack\">\n"
            "      <version name=\"1.0\" author=\"Tandem\" time=\"2026-01-01T00:00:00Z\">\n"
            "        <source>hello.lua</source>\n"
            "        <source file=\"helper.lua\">helper.lua</source>\n"
            "      </version>\n"
            "    </reapack>\n"
            "    <reapack name=\"Demo.jsfx\" type=\"effect\" desc=\"JSFX demo\">\n"
            "      <version name=\"1.0\" author=\"Tandem\" time=\"2026-01-01T00:00:00Z\">\n"
            "        <source>demo.jsfx</source>\n"
            "      </version>\n"
            "    </reapack>\n"
            "    <reapack name=\"Demo.eel\" type=\"script\" desc=\"EEL2 script\">\n"
            "      <version name=\"1.0\" author=\"Tandem\" time=\"2026-01-01T00:00:00Z\">\n"
            "        <source>demo.eel</source>\n"
            "      </version>\n"
            "    </reapack>\n"
            "    <reapack name=\"Demo.ext\" type=\"extension\" desc=\"Native extension\">\n"
            "      <version name=\"1.0\" author=\"Tandem\" time=\"2026-01-01T00:00:00Z\">\n"
            "        <source>demo.ext</source>\n"
            "      </version>\n"
            "    </reapack>\n"
            "  </category>\n"
            "</index>\n");

        tandem::ReaScriptLibrary library(temp);
        juce::String libraryError;
        const bool imported = library.importRepository(indexFile.getFullPathName(), libraryError);
        check(imported && libraryError.isEmpty(), "ReaPack import");
        check(library.getRepositories().size() == 1 && library.getPackages().size() == 4,
              "ReaPack package scan");

        const tandem::ReaPackPackage* scriptPackage = nullptr;
        const tandem::ReaPackPackage* jsfxPackage = nullptr;
        const tandem::ReaPackPackage* eelPackage = nullptr;
        const tandem::ReaPackPackage* extensionPackage = nullptr;

        for (const auto& package : library.getPackages())
        {
            if (package.name == "Hello ReaPack.lua")
                scriptPackage = &package;
            else if (package.name == "Demo.jsfx")
                jsfxPackage = &package;
            else if (package.name == "Demo.eel")
                eelPackage = &package;
            else if (package.name == "Demo.ext")
                extensionPackage = &package;
        }

        check(scriptPackage != nullptr && scriptPackage->isSupported(), "Lua package supported");
        check(jsfxPackage != nullptr && !jsfxPackage->isSupported(), "JSFX package marked unsupported");
        check(eelPackage != nullptr && !eelPackage->isSupported(),
              "EEL2 script marked unsupported");
        check(extensionPackage != nullptr && !extensionPackage->isSupported(),
              "extension package marked unsupported");

        juce::String unsupportedError;
        const bool jsfxInstalled = jsfxPackage != nullptr
                                   && library.installPackage(*jsfxPackage, unsupportedError);
        check(!jsfxInstalled && unsupportedError.contains("Only Lua ReaScript"),
              "JSFX install refused");

        juce::String eelError;
        const bool eelInstalled = eelPackage != nullptr
                                  && library.installPackage(*eelPackage, eelError);
        check(!eelInstalled && eelError.contains("Only Lua ReaScript"),
              "EEL2 install refused");

        juce::String installError;
        const bool installed = scriptPackage != nullptr
                               && library.installPackage(*scriptPackage, installError);
        check(installed && installError.isEmpty(), "Lua package install");

        const auto installedFile = scriptPackage != nullptr
                                       ? library.installedFileFor(*scriptPackage)
                                       : juce::File();
        check(installedFile.existsAsFile(), "installed script exists");
        check(installedFile.getSiblingFile("helper.lua").existsAsFile(),
              "installed package helper exists");

        library.scanRepositories();
        bool markedInstalled = false;

        for (const auto& package : library.getPackages())
            if (package.name == "Hello ReaPack.lua")
                markedInstalled = package.installed;

        check(markedInstalled, "package marked installed");

        bool foundAddon = false;

        for (const auto& entry : library.scanScripts())
            if (entry.file == installedFile)
                foundAddon = entry.origin == "ADD-ON" && entry.displayName == "Hello ReaPack"
                             && entry.resourceRoot == temp;

        check(foundAddon, "installed script scanned as add-on");

        engine.clearOutput();
        engine.resetModified();
        engine.setResourcePath(temp);
        juce::String addonError;
        const bool ranAddon = installedFile.existsAsFile()
                              && engine.runFile(installedFile, addonError);
        check(ranAddon && !project.tracks.empty()
                  && project.tracks.front()->name == "Addon Works",
              "installed add-on runs");
        check(engine.getOutput().contains("addon-ok 42"), "add-on require and output");

        tandem::ReaScriptLibrary reloaded(temp);
        reloaded.scanRepositories();
        check(reloaded.getPackages().size() == 4, "ReaPack repositories reload from disk");

        // A realistic community-style ReaScript fixture. Core edits must work;
        // soft probes report common community API calls that Tandem cannot do.
        tandem::Project communityProject;
        communityProject.clearTracks();
        communityProject.markers.clear();
        communityProject.name = "Community Test";
        communityProject.bpm.store(120.0);
        communityProject.beatsPerBar.store(4);
        communityProject.bars.store(4);
        communityProject.masterGain.store(1.0f);
        communityProject.projectFile = juce::File();

        const char* communityScript = R"LUA(
-- @description Community toolkit compatibility fixture
-- @author Tandem tests
-- @version 1.0
-- Realistic fixture modelled on common ReaPack utilities. It edits tracks,
-- items, MIDI notes, markers, the time map and ext state, then probes common
-- community API calls. Failed probes print as COMMUNITY-UNSUPPORTED so the
-- test can report which calls are missing from the Tandem API subset.
local r = reaper
local okSteps = 0
local coreFails = 0
local failedCalls = {}

local function core(name, fn)
    local ok, err = pcall(fn)
    if ok then
        okSteps = okSteps + 1
    else
        coreFails = coreFails + 1
        r.ShowConsoleMsg("COMMUNITY-CORE-FAIL " .. name .. " | " .. tostring(err) .. "\n")
    end
    return ok
end

local function probe(name, fn)
    local ok, err = pcall(fn)
    if ok then
        okSteps = okSteps + 1
    else
        failedCalls[#failedCalls + 1] = name
        r.ShowConsoleMsg("COMMUNITY-UNSUPPORTED " .. name .. " | " .. tostring(err) .. "\n")
    end
end

core("GetProjectTimeSignature2", function()
    local bpm, bpi = r.GetProjectTimeSignature2(0)
    assert(bpm == 120 and bpi == 4)
end)

core("Undo_BeginBlock / PreventUIRefresh", function()
    r.Undo_BeginBlock()
    r.PreventUIRefresh(1)
end)

local drums, bass, item, take

core("InsertTrackAtIndex Drums", function()
    r.InsertTrackAtIndex(0, true)
    drums = r.GetTrack(0, 0)
    assert(drums ~= nil)
end)
core("GetSetMediaTrackInfo_String Drums name", function()
    assert(r.GetSetMediaTrackInfo_String(drums, "P_NAME", "Drums", true))
end)
core("GetSetMediaTrackInfo_String Drums ext state", function()
    assert(r.GetSetMediaTrackInfo_String(drums, "P_EXT:role", "drums", true))
end)
core("SetMediaTrackInfo_Value Drums color", function()
    assert(r.SetMediaTrackInfo_Value(drums, "I_CUSTOMCOLOR", r.ColorToNative(230, 120, 90)))
end)
core("SetMediaTrackInfo_Value Drums volume", function()
    assert(r.SetMediaTrackInfo_Value(drums, "D_VOL", 0.8))
end)
core("SetMediaTrackInfo_Value Drums pan", function()
    assert(r.SetMediaTrackInfo_Value(drums, "D_PAN", -0.15))
end)

core("InsertTrackAtIndex Bass", function()
    r.InsertTrackAtIndex(1, true)
    bass = r.GetTrack(0, 1)
    assert(bass ~= nil)
end)
core("GetSetMediaTrackInfo_String Bass name", function()
    assert(r.GetSetMediaTrackInfo_String(bass, "P_NAME", "Bass", true))
end)
core("SetMediaTrackInfo_Value Bass color", function()
    assert(r.SetMediaTrackInfo_Value(bass, "I_CUSTOMCOLOR", r.ColorToNative(90, 140, 230)))
end)
core("SetMediaTrackInfo_Value Bass volume", function()
    assert(r.SetMediaTrackInfo_Value(bass, "D_VOL", 0.65))
end)
core("SetMediaTrackInfo_Value Bass pan", function()
    assert(r.SetMediaTrackInfo_Value(bass, "D_PAN", 0.1))
end)

core("AddMediaItemToTrack", function()
    item = r.AddMediaItemToTrack(drums)
    assert(item ~= nil)
end)
core("SetMediaItemInfo_Value position", function()
    assert(r.SetMediaItemInfo_Value(item, "D_POSITION", 1.0))
end)
core("SetMediaItemInfo_Value length", function()
    assert(r.SetMediaItemInfo_Value(item, "D_LENGTH", 4.0))
end)
core("SetMediaItemInfo_Value volume", function()
    assert(r.SetMediaItemInfo_Value(item, "D_VOL", 0.9))
end)
core("SetMediaItemInfo_Value fade in", function()
    assert(r.SetMediaItemInfo_Value(item, "D_FADEINLEN", 0.25))
end)
core("SetMediaItemInfo_Value fade out", function()
    assert(r.SetMediaItemInfo_Value(item, "D_FADEOUTLEN", 0.5))
end)
core("SetMediaItemInfo_Value item color", function()
    assert(r.SetMediaItemInfo_Value(item, "I_CUSTOMCOLOR", r.ColorToNative(230, 120, 90)))
end)

core("GetActiveTake / TakeIsMIDI", function()
    take = r.GetActiveTake(item)
    assert(take ~= nil)
    assert(r.TakeIsMIDI(take))
end)
core("GetSetMediaItemTakeInfo_String", function()
    assert(r.GetSetMediaItemTakeInfo_String(take, "P_NAME", "Drum Groove", true))
    assert(r.GetTakeName(take) == "Drum Groove")
end)
core("GetMediaItemTake_Source / GetMediaSourceLength", function()
    local source = r.GetMediaItemTake_Source(take)
    assert(source ~= nil)
    local length, isQN = r.GetMediaSourceLength(source)
    assert(isQN and math.abs(length - 8.0) < 0.001)
end)

core("MIDI_InsertNote", function()
    assert(r.MIDI_InsertNote(take, false, false, 0, 480, 0, 60, 96, true))
    assert(r.MIDI_InsertNote(take, false, false, 480, 960, 0, 64, 96, true))
    assert(r.MIDI_InsertNote(take, false, false, 960, 1440, 0, 67, 96, true))
end)
core("MIDI transpose with GetNote / SetNote / Sort", function()
    local ok, notes = r.MIDI_CountEvts(take)
    assert(ok and notes == 3)
    for i = 0, notes - 1 do
        local got, sel, muted, startQN, endQN, chan, pitch, vel = r.MIDI_GetNote(take, i)
        assert(got)
        assert(r.MIDI_SetNote(take, i, sel, muted, startQN, endQN, chan, pitch + 12, vel, true))
    end
    r.MIDI_Sort(take)
end)

core("AddProjectMarker2 Intro", function()
    local index = r.AddProjectMarker2(0, false, 0.0, 0.0, "Intro", -1, r.ColorToNative(80, 160, 240))
    assert(index == 0)
end)
core("AddProjectMarker2 Chorus", function()
    local index = r.AddProjectMarker2(0, false, 4.0, 0.0, "Chorus", -1, r.ColorToNative(240, 160, 80))
    assert(index == 1)
end)
core("SetProjectMarker3", function()
    assert(r.SetProjectMarker3(0, 1, false, 4.0, 0.0, "Chorus", r.ColorToNative(240, 160, 80)))
end)

core("GetSet_LoopTimeRange", function()
    r.GetSet_LoopTimeRange(true, true, 0.0, 8.0, false)
    local startTime, endTime = r.GetSet_LoopTimeRange(false, true, 0.0, 0.0, false)
    assert(math.abs(startTime) < 0.001 and math.abs(endTime - 8.0) < 0.001)
end)
core("TimeMap conversions", function()
    assert(math.abs(r.TimeMap_QNToTime(4.0) - 2.0) < 0.001)
    assert(math.abs(r.TimeMap_timeToQN(2.0) - 4.0) < 0.001)
    local beatsInBar, measure, bpb, fullBeats, denom = r.TimeMap2_timeToBeats(0, 4.0)
    assert(bpb == 4 and denom == 4 and measure == 2)
    assert(math.abs(fullBeats - 8.0) < 0.001 and math.abs(beatsInBar) < 0.001)
end)
core("GetSetProjectInfo_String PROJECT_TITLE", function()
    assert(r.GetSetProjectInfo_String(0, "PROJECT_TITLE", "Community Fixture", true))
    local ok, title = r.GetSetProjectInfo_String(0, "PROJECT_TITLE", "", false)
    assert(ok and title == "Community Fixture")
end)
core("GetSetProjectInfo PROJECT_SRATE", function()
    assert(r.GetSetProjectInfo(0, "PROJECT_SRATE", 48000, true) == 48000)
end)
core("SetProjExtState / GetProjExtState", function()
    r.SetProjExtState(0, "CommunityFixture", "transpose", "12")
    local ok, value = r.GetProjExtState(0, "CommunityFixture", "transpose")
    assert(ok == 1 and value == "12")
end)
core("SetExtState / HasExtState / GetExtState", function()
    r.SetExtState("CommunityFixture", "run", "yes", false)
    assert(r.HasExtState("CommunityFixture", "run"))
    assert(r.GetExtState("CommunityFixture", "run") == "yes")
end)
core("Undo_EndBlock / UpdateArrange", function()
    r.Undo_EndBlock("Community fixture", -1)
    r.PreventUIRefresh(0)
    r.UpdateArrange()
end)

probe("SelectAllMediaItems", function() r.SelectAllMediaItems(0, false) end)
probe("SetMediaItemSelected", function() r.SetMediaItemSelected(item, true) end)
probe("SetTrackSelected", function() r.SetTrackSelected(drums, true) end)
probe("TrackFX_AddByName", function() r.TrackFX_AddByName(drums, "ReaEQ", false, -1) end)
probe("TrackFX_GetCount", function() r.TrackFX_GetCount(drums) end)
probe("TrackFX_SetParam", function() r.TrackFX_SetParam(drums, 0, 0, 0.5) end)
probe("MIDI_GetAllEvts", function() r.MIDI_GetAllEvts(take, "") end)
probe("MIDI_SetAllEvts", function() r.MIDI_SetAllEvts(take, "") end)
probe("GetSetProjectNotes", function() r.GetSetProjectNotes(0, false, "") end)
probe("GetSet_ArrangeView2", function() r.GetSet_ArrangeView2(0, false, 0, 0) end)
probe("GetToggleCommandState", function() r.GetToggleCommandState(40078) end)
probe("GetLastColorThemeFile", function() r.GetLastColorThemeFile() end)
probe("Track_GetPeakInfo", function() r.Track_GetPeakInfo(drums, 0) end)
probe("PCM_Source_CreateFromFile", function() r.PCM_Source_CreateFromFile("/tmp/not-found.wav") end)
probe("AddTakeToMediaItem", function() r.AddTakeToMediaItem(item) end)
probe("InsertMedia", function() r.InsertMedia("/tmp/not-found.wav", 0) end)

r.ShowConsoleMsg(string.format("COMMUNITY-SUMMARY ok=%d core_fails=%d failed=%d\n",
                              okSteps, coreFails, #failedCalls))
if #failedCalls > 0 then
    r.ShowConsoleMsg("COMMUNITY-FAILED-CALLS " .. table.concat(failedCalls, ", ") .. "\n")
end
)LUA";

        tandem::ReaScriptEngine communityEngine(communityProject);
        communityEngine.setAppRoot(temp);
        juce::String communityError;
        const bool communityRan = communityEngine.runText(communityScript, "community-fixture",
                                                         communityError);
        check(communityRan && communityError.isEmpty(), "community fixture run");

        if (!communityRan)
            std::cout << "community fixture error: " << communityError << std::endl;

        const auto& communityOutput = communityEngine.getOutput();
        juce::String communitySummary;
        juce::StringArray unsupportedCalls;
        bool reportedMidiChunkFailure = false;

        std::cout << "community compatibility report:" << std::endl;

        for (const auto& line : juce::StringArray::fromLines(communityOutput))
        {
            if (line.startsWith("COMMUNITY-CORE-FAIL "))
            {
                const auto details = line.fromFirstOccurrenceOf("COMMUNITY-CORE-FAIL ", false, false);
                std::cout << "  core call failed: " << details << std::endl;
            }
            else if (line.startsWith("COMMUNITY-UNSUPPORTED "))
            {
                const auto details = line.fromFirstOccurrenceOf("COMMUNITY-UNSUPPORTED ", false, false);
                unsupportedCalls.add(details);
                reportedMidiChunkFailure = reportedMidiChunkFailure
                                           || details.startsWith("MIDI_GetAllEvts ");
                std::cout << "  call failed: " << details << std::endl;
            }
            else if (line.startsWith("COMMUNITY-SUMMARY "))
            {
                communitySummary = line.fromFirstOccurrenceOf("COMMUNITY-SUMMARY ", false, false);
            }
        }

        std::cout << "  summary: " << communitySummary << std::endl;

        check(communitySummary.contains("core_fails=0"), "community core calls");
        check(reportedMidiChunkFailure, "community failed call reported");
        check(communityProject.name == "Community Fixture", "community project title");
        check(communityProject.tracks.size() == 2, "community track count");

        if (communityProject.tracks.size() >= 2)
        {
            const auto& drums = *communityProject.tracks[0];
            const auto& bass = *communityProject.tracks[1];
            const auto role = drums.extState.find("P_EXT:role");
            check(drums.name == "Drums" && bass.name == "Bass", "community track names");
            check(std::abs(drums.gain.load() - 0.8f) < 0.001f
                      && std::abs(drums.pan.load() - (-0.15f)) < 0.001f,
                  "community drum mix");
            check(drums.colour.getRed() == 230 && drums.colour.getGreen() == 120
                      && drums.colour.getBlue() == 90,
                  "community drum colour");
            check(role != drums.extState.end() && role->second == "drums",
                  "community track ext state");
            check(std::abs(bass.gain.load() - 0.65f) < 0.001f
                      && std::abs(bass.pan.load() - 0.1f) < 0.001f,
                  "community bass mix");
            check(drums.clips.size() == 1, "community item count");

            if (!drums.clips.empty())
            {
                const auto& clip = drums.clips.front();
                check(clip.name == "Drum Groove", "community item name");
                check(std::abs(clip.start - 2.0) < 0.001
                          && std::abs(clip.length - 8.0) < 0.001,
                      "community item timing");
                check(std::abs(clip.fadeIn - 0.5) < 0.001
                          && std::abs(clip.fadeOut - 1.0) < 0.001,
                      "community item fades");
                check(std::abs(clip.gain - 0.9f) < 0.001f, "community item gain");
                check(clip.notes.size() == 3, "community note count");

                if (clip.notes.size() == 3)
                {
                    check(clip.notes[0].pitch == 72 && clip.notes[1].pitch == 76
                              && clip.notes[2].pitch == 79,
                          "community transposed pitches");
                    check(std::abs(clip.notes[0].start) < 0.001
                              && std::abs(clip.notes[1].start - 0.5) < 0.001
                              && std::abs(clip.notes[2].start - 1.0) < 0.001,
                          "community note timing");
                    check(std::abs(clip.notes[0].velocity - 96.0f / 127.0f) < 0.01f,
                          "community note velocity");
                }
            }
        }

        check(communityProject.markers.size() == 2
                  && communityProject.markers[0].name == "Intro"
                  && communityProject.markers[1].name == "Chorus"
                  && std::abs(communityProject.markers[1].beat - 8.0) < 0.001,
              "community markers");
        check(std::abs(communityProject.loopStart.load()) < 0.001
                  && std::abs(communityProject.loopEnd.load() - 16.0) < 0.001,
              "community loop range");
        check(communityProject.extState["CommunityFixture"]["transpose"] == "12",
              "community project ext state");
        check(communityOutput.contains("COMMUNITY-FAILED-CALLS "),
              "community failed call summary");

        // Marker enumeration must read the index argument, not the project
        // argument. A wrong index makes common marker loops run forever.
        {
            tandem::Project markerProject;
            markerProject.clearTracks();
            markerProject.markers.clear();
            markerProject.bpm.store(120.0);
            markerProject.beatsPerBar.store(4);
            markerProject.bars.store(4);
            markerProject.markers.push_back(tandem::Marker { "One", 0.0 });
            markerProject.markers.push_back(tandem::Marker { "Two", 4.0 });
            tandem::ReaScriptEngine markerEngine(markerProject);
            markerEngine.setAppRoot(temp);
            juce::String markerError;
            const bool markerRan = markerEngine.runText(
                "local r = reaper\n"
                "local ok, isrgn, pos, endp, name = r.EnumProjectMarkers3(0, 1)\n"
                "assert(ok == 1 and name == 'Two' and math.abs(pos - 2.0) < 0.001)\n"
                "local ok2, _, _, _, name2 = r.EnumProjectMarkers2(0, 1)\n"
                "assert(ok2 == 1 and name2 == 'Two')\n"
                "local ok3, _, _, _, name3 = r.EnumProjectMarkers(1)\n"
                "assert(ok3 == 1 and name3 == 'Two')\n",
                "marker-enum-probe", markerError);
            check(markerRan && markerError.isEmpty(), "marker enumeration index");
        }

        // Real open-source community scripts. Each script runs against a fresh
        // project so failures show the API calls or missing features that block it.
        const juce::File communityScriptDir { juce::String(TANDEM_COMMUNITY_SCRIPT_DIR) };
        std::cout << "real community scripts:" << std::endl;

        enum class CommunityOutcome { works, limited, blocked };
        int realWorks = 0;
        int realLimited = 0;
        int realBlocked = 0;

        auto configureScriptProject = [](tandem::Project& scriptProject)
        {
            scriptProject.clearTracks();
            scriptProject.markers.clear();
            scriptProject.name = "Community Script Test";
            scriptProject.bpm.store(120.0);
            scriptProject.beatsPerBar.store(4);
            scriptProject.bars.store(4);
            scriptProject.masterGain.store(1.0f);
            scriptProject.timeSelStart.store(0.0);
            scriptProject.timeSelEnd.store(0.0);
            scriptProject.projectFile = juce::File();
        };

        auto runCommunityScript =
            [&](const juce::String& label, const juce::String& relativePath,
                CommunityOutcome expectation, const juce::String& apiOrReason,
                const std::function<void(tandem::Project&, tandem::ReaScriptEngine&, double&)>& prepare,
                const std::function<bool(tandem::Project&, tandem::ReaScriptEngine&, double&)>& verify)
        {
            const auto scriptFile = communityScriptDir.getChildFile(relativePath);
            bool passed = scriptFile.existsAsFile();
            juce::String detail;

            if (!passed)
            {
                detail = "fixture missing: " + scriptFile.getFullPathName();
            }
            else
            {
                tandem::Project scriptProject;
                configureScriptProject(scriptProject);
                tandem::ReaScriptEngine scriptEngine(scriptProject);
                scriptEngine.setAppRoot(temp);
                double cursor = 0.0;
                tandem::ReaScriptEngine::Host host;
                host.getPlayPositionSeconds = [&cursor] { return cursor; };
                host.setEditCursorSeconds = [&cursor](double seconds) { cursor = seconds; };
                host.getPlayState = [] { return 0; };
                host.play = [] {};
                host.togglePlay = [] {};
                host.stop = [] {};
                host.getUserInputs = [](const juce::String& title,
                                        const juce::StringArray& captions,
                                        const juce::StringArray& initialValues,
                                        juce::StringArray& values)
                {
                    juce::ignoreUnused(title, captions);
                    values = initialValues;

                    if (!values.isEmpty())
                        values.set(0, "25");

                    return true;
                };
                scriptEngine.setHost(std::move(host));

                if (prepare)
                    prepare(scriptProject, scriptEngine, cursor);

                scriptEngine.clearOutput();
                scriptEngine.resetModified();
                juce::String error;
                const bool ran = scriptEngine.runFile(scriptFile, error);
                juce::String deferredError;

                for (int turn = 0; turn < 4 && scriptEngine.hasDeferredCallbacks(); ++turn)
                {
                    if (scriptEngine.runDeferredCallbacks())
                        continue;

                    const auto& output = scriptEngine.getOutput();
                    const int errorPos = output.lastIndexOf("Error: ");
                    deferredError = errorPos >= 0
                                        ? output.substring(errorPos + 7)
                                              .upToFirstOccurrenceOf("\n", false, false)
                                        : juce::String("deferred callback failed");
                    break;
                }

                const bool verified = verify ? verify(scriptProject, scriptEngine, cursor) : true;
                const auto errorLine = error.upToFirstOccurrenceOf("\n", false, false);
                const bool failedDuringRun = error.contains(apiOrReason);
                const bool failedDuringDeferred = deferredError.contains(apiOrReason);

                if (expectation == CommunityOutcome::blocked)
                {
                    passed = (failedDuringRun || failedDuringDeferred) && verified;
                    const auto failureLine = failedDuringDeferred ? deferredError : errorLine;
                    detail = passed
                                 ? "blocked by missing " + apiOrReason + " | " + failureLine
                                 : "expected missing " + apiOrReason + " | ran="
                                       + juce::String(ran ? "yes" : "no") + " | "
                                       + (failureLine.isNotEmpty() ? failureLine : "no error");
                }
                else if (expectation == CommunityOutcome::works)
                {
                    passed = ran && error.isEmpty() && deferredError.isEmpty() && verified;
                    detail = passed ? "works: " + apiOrReason
                                    : "expected to work | "
                                          + (errorLine.isNotEmpty() ? errorLine
                                             : deferredError.isNotEmpty() ? deferredError
                                                                           : "result mismatch");
                }
                else
                {
                    passed = ran && error.isEmpty() && deferredError.isEmpty() && verified;
                    detail = passed ? "runs, " + apiOrReason
                                    : "expected limited run | "
                                          + (errorLine.isNotEmpty() ? errorLine
                                             : deferredError.isNotEmpty() ? deferredError
                                                                           : "result mismatch");
                }
            }

            if (passed)
            {
                if (expectation == CommunityOutcome::works)
                    ++realWorks;
                else if (expectation == CommunityOutcome::limited)
                    ++realLimited;
                else
                    ++realBlocked;
            }

            std::cout << "  " << (passed ? "" : "UNEXPECTED ")
                      << (expectation == CommunityOutcome::works ? "WORKS   "
                          : expectation == CommunityOutcome::limited ? "LIMITED "
                                                                      : "BLOCKED ")
                      << label << " -> " << detail << std::endl;
            check(passed, "community script: " + label);
        };

        runCommunityScript(
            "X-Raym set SWS global startup extstate",
            "X-Raym/X-Raym_SetSWSGlobalStartupExtStateOn.lua",
            CommunityOutcome::works,
            "sets ExtState XR_SWSGlobalStartupAction.IsRunning",
            nullptr,
            [](tandem::Project& projectToCheck, tandem::ReaScriptEngine& engine, double&)
            {
                juce::ignoreUnused(projectToCheck);
                engine.clearOutput();
                juce::String probeError;
                const bool probeRan = engine.runText(
                    "reaper.ShowConsoleMsg(reaper.GetExtState('XR_SWSGlobalStartupAction', 'IsRunning'))",
                    "community-probe", probeError);
                return probeRan && probeError.isEmpty() && engine.getOutput() == "true";
            });

        runCommunityScript(
            "Lokasenna move time selection left",
            "ReaTeam/Lokasenna_MoveTimeSelectionLeft.lua",
            CommunityOutcome::works,
            "moves time selection left; loop points stay separate",
            [](tandem::Project& scriptProject, tandem::ReaScriptEngine&, double&)
            {
                scriptProject.loopStart.store(0.0);
                scriptProject.loopEnd.store(32.0);
                scriptProject.timeSelStart.store(4.0);
                scriptProject.timeSelEnd.store(8.0);
            },
            [](tandem::Project& scriptProject, tandem::ReaScriptEngine&, double&)
            {
                return std::abs(scriptProject.timeSelStart.load()) < 0.001
                       && std::abs(scriptProject.timeSelEnd.load() - 4.0) < 0.001
                       && std::abs(scriptProject.loopStart.load()) < 0.001
                       && std::abs(scriptProject.loopEnd.load() - 32.0) < 0.001;
            });

        runCommunityScript(
            "X-Raym insert start and end marker from time selection",
            "X-Raym/X-Raym_InsertStartEndMarkersFromTimeSelection.lua",
            CommunityOutcome::works,
            "replaces old =START and =END markers with markers from time selection",
            [](tandem::Project& scriptProject, tandem::ReaScriptEngine&, double&)
            {
                scriptProject.markers.push_back(tandem::Marker { "Intro", 2.0 });
                scriptProject.markers.push_back(tandem::Marker { "=START", 4.0 });
                scriptProject.markers.push_back(tandem::Marker { "=END", 10.0 });
                scriptProject.timeSelStart.store(4.0);
                scriptProject.timeSelEnd.store(8.0);
            },
            [](tandem::Project& scriptProject, tandem::ReaScriptEngine&, double&)
            {
                return scriptProject.markers.size() == 3
                       && scriptProject.markers[0].name == "Intro"
                       && scriptProject.markers[1].name == "=START"
                       && std::abs(scriptProject.markers[1].beat - 4.0) < 0.001
                       && scriptProject.markers[2].name == "=END"
                       && std::abs(scriptProject.markers[2].beat - 8.0) < 0.001;
            });

        runCommunityScript(
            "X-Raym go to start of next region",
            "X-Raym/X-Raym_GoToStartOfNextRegion.lua",
            CommunityOutcome::limited,
            "no effect: regions are not supported, so no region is found",
            [](tandem::Project& scriptProject, tandem::ReaScriptEngine& engine, double&)
            {
                scriptProject.markers.push_back(tandem::Marker { "Marker", 8.0 });
                juce::String prepareError;
                engine.runText("reaper.SetEditCurPos(1.0, false, false)",
                               "community-prep", prepareError);
            },
            [](tandem::Project& scriptProject, tandem::ReaScriptEngine&, double& cursor)
            {
                return scriptProject.markers.size() == 1 && std::abs(cursor - 1.0) < 0.001;
            });

        runCommunityScript(
            "X-Raym insert marker at current position",
            "X-Raym/X-Raym_InsertMarkerAtCurrentPosition.lua",
            CommunityOutcome::limited,
            "no effect: Main_OnCommand ignores native action 40171",
            [](tandem::Project&, tandem::ReaScriptEngine& engine, double&)
            {
                juce::String prepareError;
                engine.runText("reaper.SetEditCurPos(1.0, false, false)",
                               "community-prep", prepareError);
            },
            [](tandem::Project& scriptProject, tandem::ReaScriptEngine&, double& cursor)
            {
                return scriptProject.markers.empty() && std::abs(cursor - 1.0) < 0.001;
            });

        runCommunityScript(
            "Lokasenna move edit cursor ahead five seconds",
            "ReaTeam/Lokasenna_MoveCursorAheadFiveSeconds.lua",
            CommunityOutcome::works,
            "moves edit cursor ahead by five seconds",
            [](tandem::Project&, tandem::ReaScriptEngine& engine, double&)
            {
                juce::String prepareError;
                engine.runText("reaper.SetEditCurPos(1.0, false, false)",
                               "community-prep", prepareError);
            },
            [](tandem::Project&, tandem::ReaScriptEngine&, double& cursor)
            {
                return std::abs(cursor - 6.0) < 0.001;
            });

        runCommunityScript(
            "Lokasenna go to marker 00",
            "ReaTeam/Lokasenna_GoToMarker00.lua",
            CommunityOutcome::works,
            "moves edit cursor to marker index 0",
            [](tandem::Project& scriptProject, tandem::ReaScriptEngine& engine, double&)
            {
                scriptProject.markers.push_back(tandem::Marker { "Marker", 8.0 });
                juce::String prepareError;
                engine.runText("reaper.SetEditCurPos(1.0, false, false)",
                               "community-prep", prepareError);
            },
            [](tandem::Project& scriptProject, tandem::ReaScriptEngine&, double& cursor)
            {
                return scriptProject.markers.size() == 1 && std::abs(cursor - 4.0) < 0.001;
            });

        runCommunityScript(
            "spk77 duplicate previous marker",
            "ReaTeam/spk77_DuplicatePreviousMarker.lua",
            CommunityOutcome::blocked,
            "GetLastMarkerAndCurRegion",
            [](tandem::Project& scriptProject, tandem::ReaScriptEngine& engine, double&)
            {
                scriptProject.markers.push_back(tandem::Marker { "Marker", 0.0 });
                juce::String prepareError;
                engine.runText("reaper.SetEditCurPos(4.0, false, false)",
                               "community-prep", prepareError);
            },
            [](tandem::Project& scriptProject, tandem::ReaScriptEngine&, double& cursor)
            {
                return scriptProject.markers.size() == 1 && std::abs(cursor - 4.0) < 0.001;
            });

        runCommunityScript(
            "spk77 set pan for selected tracks",
            "ReaTeam/spk77_SetPanForSelectedTracks.lua",
            CommunityOutcome::works,
            "reads dialog value and sets pan for selected track",
            [](tandem::Project&, tandem::ReaScriptEngine& engine, double&)
            {
                juce::String prepareError;
                engine.runText(
                    "reaper.InsertTrackAtIndex(0, true)\n"
                    "local track = reaper.GetTrack(0, 0)\n"
                    "assert(track ~= nil)\n"
                    "reaper.SetTrackSelected(track, true)\n",
                    "community-prep", prepareError);
            },
            [](tandem::Project& scriptProject, tandem::ReaScriptEngine&, double&)
            {
                return scriptProject.tracks.size() == 1
                       && std::abs(scriptProject.tracks.front()->pan.load() - 0.25f) < 0.001f;
            });

        runCommunityScript(
            "X-Raym export markers as YouTube timecode",
            "X-Raym/X-Raym_ExportMarkersYouTubeTimecode.lua",
            CommunityOutcome::blocked,
            "format_timestr_pos",
            [](tandem::Project& scriptProject, tandem::ReaScriptEngine&, double&)
            {
                scriptProject.markers.push_back(tandem::Marker { "Intro", 8.0 });
            },
            [](tandem::Project& scriptProject, tandem::ReaScriptEngine&, double&)
            {
                return scriptProject.markers.size() == 1
                       && scriptProject.markers[0].name == "Intro";
            });

        runCommunityScript(
            "X-Raym move cursor to first selected item snap offset",
            "X-Raym/X-Raym_MoveCursorToFirstSelectedItemSnapOffset.lua",
            CommunityOutcome::works,
            "moves edit cursor to item position plus snap offset",
            [](tandem::Project&, tandem::ReaScriptEngine& engine, double&)
            {
                juce::String prepareError;
                const bool prepared = engine.runText(
                    "reaper.InsertTrackAtIndex(0, true)\n"
                    "local track = reaper.GetTrack(0, 0)\n"
                    "local item = reaper.AddMediaItemToTrack(track)\n"
                    "assert(track ~= nil and item ~= nil)\n"
                    "reaper.SetMediaItemInfo_Value(item, 'D_POSITION', 2.0)\n"
                    "reaper.SetMediaItemInfo_Value(item, 'D_SNAPOFFSET', 0.5)\n"
                    "reaper.SetMediaItemSelected(item, true)\n",
                    "community-prep", prepareError);
                juce::ignoreUnused(prepared);
            },
            [](tandem::Project& scriptProject, tandem::ReaScriptEngine&, double& cursor)
            {
                return scriptProject.tracks.size() == 1
                       && scriptProject.tracks.front()->clips.size() == 1
                       && std::abs(cursor - 2.5) < 0.001;
            });

        runCommunityScript(
            "ED set envelope to maximum value in time selection",
            "ReaTeam/ED_SetEnvelopeMaximum.lua",
            CommunityOutcome::blocked,
            "Main_OnCommandEx",
            nullptr,
            [](tandem::Project& scriptProject, tandem::ReaScriptEngine&, double&)
            {
                return scriptProject.tracks.empty();
            });

        runCommunityScript(
            "X-Raym unhide tracks with items",
            "X-Raym/X-Raym_UnhideTracksWithItems.lua",
            CommunityOutcome::blocked,
            "TrackList_AdjustWindows",
            [](tandem::Project&, tandem::ReaScriptEngine& engine, double&)
            {
                juce::String prepareError;
                engine.runText(
                    "reaper.InsertTrackAtIndex(0, true)\n"
                    "local track = reaper.GetTrack(0, 0)\n"
                    "assert(track ~= nil)\n"
                    "assert(reaper.AddMediaItemToTrack(track) ~= nil)\n",
                    "community-prep", prepareError);
            },
            [](tandem::Project& scriptProject, tandem::ReaScriptEngine&, double&)
            {
                return scriptProject.tracks.size() == 1
                       && scriptProject.tracks.front()->clips.size() == 1;
            });

        // Selection, time selection, cursor movement, markers and defer use
        // a separate project so the real-script checks stay independent.
        {
            tandem::Project apiProject;
            apiProject.clearTracks();
            apiProject.markers.clear();
            apiProject.bpm.store(120.0);
            apiProject.beatsPerBar.store(4);
            apiProject.bars.store(4);
            apiProject.loopStart.store(0.0);
            apiProject.loopEnd.store(32.0);
            apiProject.timeSelStart.store(0.0);
            apiProject.timeSelEnd.store(0.0);
            apiProject.projectFile = juce::File();

            tandem::ReaScriptEngine apiEngine(apiProject);
            apiEngine.setAppRoot(temp);
            double apiCursor = 0.0;
            tandem::ReaScriptEngine::Host apiHost;
            apiHost.getPlayPositionSeconds = [&apiCursor] { return apiCursor; };
            apiHost.setEditCursorSeconds = [&apiCursor](double seconds) { apiCursor = seconds; };
            apiHost.getPlayState = [] { return 0; };
            apiHost.play = [] {};
            apiHost.togglePlay = [] {};
            apiHost.stop = [] {};
            apiHost.getUserInputs = [](const juce::String& title,
                                       const juce::StringArray& captions,
                                       const juce::StringArray& initialValues,
                                       juce::StringArray& values)
            {
                if (title == "Dialog Test" && captions.size() == 2
                    && captions[0] == "First" && captions[1] == "*Second"
                    && initialValues.size() == 2 && initialValues[0] == "a"
                    && initialValues[1] == "b")
                {
                    values.clear();
                    values.add("hello");
                    values.add("secret");
                    return true;
                }

                return false;
            };
            apiEngine.setHost(std::move(apiHost));

            const char* apiScript = R"LUA(
local r = reaper
r.InsertTrackAtIndex(0, true)
r.InsertTrackAtIndex(1, true)
local t1 = r.GetTrack(0, 0)
local t2 = r.GetTrack(0, 1)
assert(t1 ~= nil and t2 ~= nil)
local item1 = r.AddMediaItemToTrack(t1)
local item2 = r.AddMediaItemToTrack(t1)
assert(item1 ~= nil and item2 ~= nil)
assert(r.CountMediaItems(0) == 2)
assert(r.GetMediaItem(0, 0) == item1 and r.GetMediaItem(0, 1) == item2)
r.SetMediaItemInfo_Value(item1, "D_POSITION", 2.0)
r.SetMediaItemInfo_Value(item1, "D_SNAPOFFSET", 0.5)
assert(math.abs(r.GetMediaItemInfo_Value(item1, "D_POSITION") - 2.0) < 0.001)
assert(math.abs(r.GetMediaItemInfo_Value(item1, "D_SNAPOFFSET") - 0.5) < 0.001)
assert(r.CountSelectedMediaItems(0) == 0)
r.SelectAllMediaItems(0, true)
assert(r.CountSelectedMediaItems(0) == 2)
assert(r.IsMediaItemSelected(item1) and r.IsMediaItemSelected(item2))
assert(r.GetSelectedMediaItem(0, 0) == item1 and r.GetSelectedMediaItem(0, 1) == item2)
assert(r.GetMediaItemInfo_Value(item1, "B_UISEL") == 1)
r.SetMediaItemSelected(item2, false)
assert(r.CountSelectedMediaItems(0) == 1)
assert(r.GetSelectedMediaItem(0, 0) == item1 and r.GetSelectedMediaItem(0, 1) == nil)
assert(r.IsMediaItemSelected(item1) and not r.IsMediaItemSelected(item2))
assert(r.CountSelectedTracks(0) == 0)
r.SetTrackSelected(t2, true)
r.SetTrackSelected(t1, true)
assert(r.CountSelectedTracks(0) == 2)
assert(r.GetSelectedTrack(0, 0) == t1 and r.GetSelectedTrack(0, 1) == t2)
assert(r.IsTrackSelected(t1) and r.IsTrackSelected(t2))
assert(r.GetMediaTrackInfo_Value(t1, "I_SELECTED") == 1)
r.SetOnlyTrackSelected(t2)
assert(r.CountSelectedTracks(0) == 1)
assert(r.GetSelectedTrack(0, 0) == t2 and not r.IsTrackSelected(t1))
r.SetMediaTrackInfo_Value(t1, "I_SELECTED", 1)
assert(r.IsTrackSelected(t1) and r.CountSelectedTracks(0) == 2)

r.GetSet_LoopTimeRange(true, true, 1.0, 3.0, false)
r.GetSet_LoopTimeRange(true, false, 0.25, 1.5, false)
local ls, le = r.GetSet_LoopTimeRange(false, true, 0, 0, false)
local ts, te = r.GetSet_LoopTimeRange(false, false, 0, 0, false)
assert(math.abs(ls - 1.0) < 0.001 and math.abs(le - 3.0) < 0.001)
assert(math.abs(ts - 0.25) < 0.001 and math.abs(te - 1.5) < 0.001)

r.SetEditCurPos(1.0, false, false)
r.MoveEditCursor(0.5, false)
assert(math.abs(r.GetCursorPosition() - 1.5) < 0.001)
local ts2, te2 = r.GetSet_LoopTimeRange(false, false, 0, 0, false)
assert(math.abs(ts2 - 0.25) < 0.001 and math.abs(te2 - 1.5) < 0.001)
r.MoveEditCursor(-10.0, false)
assert(math.abs(r.GetCursorPosition()) < 0.001)
r.SetEditCurPos(1.0, false, false)
r.MoveEditCursor(0.5, true)
local ts3, te3 = r.GetSet_LoopTimeRange(false, false, 0, 0, false)
assert(math.abs(r.GetCursorPosition() - 1.5) < 0.001)
assert(math.abs(ts3 - 0.75) < 0.001 and math.abs(te3 - 2.0) < 0.001)

assert(r.AddProjectMarker2(0, false, 2.0, 0, "First", -1, 0) == 0)
assert(r.AddProjectMarker2(0, false, 4.0, 0, "Second", -1, 0) == 1)
r.GoToMarker(0, 0, false)
assert(math.abs(r.GetCursorPosition() - 2.0) < 0.001)
r.GoToMarker(0, 1, false)
assert(math.abs(r.GetCursorPosition() - 4.0) < 0.001)
r.GoToMarker(0, 1, true)
assert(math.abs(r.GetCursorPosition() - 2.0) < 0.001)
r.GoToMarker(0, 2, true)
assert(math.abs(r.GetCursorPosition() - 4.0) < 0.001)

local inputOk, inputValues = r.GetUserInputs("Dialog Test", 2, "First,*Second,separator=|", "a|b")
assert(inputOk and inputValues == "hello|secret")
local cancelOk, cancelValues = r.GetUserInputs("Cancel Test", 1, "Value", "original")
assert(not cancelOk and cancelValues == "original")

local emptyNotes = r.GetSetProjectNotes(0, false, "")
assert(type(emptyNotes) == "string")
local setNotes = r.GetSetProjectNotes(0, true, "Mix notes from Lua")
assert(setNotes == "Mix notes from Lua")
local readNotes = r.GetSetProjectNotes(0, false, "")
assert(readNotes == "Mix notes from Lua")

r.defer(function()
  r.SetExtState("TandemApiTest", "deferred", "yes", false)
end)
)LUA";

            juce::String apiError;
            const bool apiRan = apiEngine.runText(apiScript, "api-test", apiError);
            check(apiRan && apiError.isEmpty(), "selection and cursor API script");

            if (!apiRan)
                std::cout << "api script error: " << apiError << std::endl;

            check(apiProject.tracks.size() == 2 && apiProject.tracks[0]->clips.size() == 2,
                  "selection test items");
            check(std::abs(apiProject.loopStart.load() - 2.0) < 0.001
                      && std::abs(apiProject.loopEnd.load() - 6.0) < 0.001,
                  "loop range stays separate");
            check(std::abs(apiProject.timeSelStart.load() - 1.5) < 0.001
                      && std::abs(apiProject.timeSelEnd.load() - 4.0) < 0.001,
                  "time selection");
            check(apiProject.tracks.size() == 2 && apiProject.tracks[0]->clips.size() == 2
                      && apiProject.tracks[0]->clips[0].selected
                      && !apiProject.tracks[0]->clips[1].selected,
                  "selected item flags");
            check(apiProject.tracks.size() == 2 && apiProject.tracks[0]->selected.load()
                      && apiProject.tracks[1]->selected.load(),
                  "selected track flags");
            check(apiProject.tracks.size() == 2
                      && std::abs(apiProject.tracks[0]->clips[0].snapOffset - 1.0) < 0.001,
                  "item snap offset");
            check(std::abs(apiCursor - 4.0) < 0.001, "marker cursor position");
            check(apiProject.metadata.notes == "Mix notes from Lua",
                  "GetSetProjectNotes round trip");
            check(apiEngine.hasDeferredCallbacks(), "defer pending");
            const bool deferredOk = apiEngine.runDeferredCallbacks();
            check(deferredOk && !apiEngine.hasDeferredCallbacks(), "defer callback run");
            apiEngine.resetModified();
            juce::String deferredProbeError;
            const bool deferredProbe = apiEngine.runText(
                "assert(reaper.GetExtState('TandemApiTest', 'deferred') == 'yes')",
                "deferred-probe", deferredProbeError);
            check(deferredProbe && deferredProbeError.isEmpty(), "defer callback effect");

            apiEngine.resetModified();
            juce::String undoStateError;
            const bool undoStateRan = apiEngine.runText(
                "reaper.Undo_OnStateChangeEx('Mark changed', -1, -1)",
                "undo-state-probe", undoStateError);
            check(undoStateRan && undoStateError.isEmpty() && apiEngine.wasProjectModified(),
                  "Undo_OnStateChangeEx marks project modified");

            tandem::Project reloadedProject;
            juce::String reloadError;
            const bool reloaded = tandem::ProjectIO::applyJson(
                reloadedProject, tandem::ProjectIO::toJson(apiProject), reloadError);
            check(reloaded && std::abs(reloadedProject.timeSelStart.load() - 1.5) < 0.001
                      && std::abs(reloadedProject.timeSelEnd.load() - 4.0) < 0.001,
                  "time selection round trip");
            check(reloaded && reloadedProject.tracks.size() == 2
                      && reloadedProject.tracks[0]->clips.size() == 2
                      && std::abs(reloadedProject.tracks[0]->clips[0].snapOffset - 1.0) < 0.001,
                  "item snap offset round trip");
        }

        std::cout << "  summary: works=" << realWorks << " limited=" << realLimited
                  << " blocked=" << realBlocked << std::endl;

        check(tandem::ReaScriptEngine::supportedApiNames().size() >= 80, "API count");

        temp.deleteRecursively();
        std::cout << "script host: " << (ok ? "ok" : "fail") << std::endl;
        return ok ? 0 : 1;
    }

    static int runExportTest()
    {
        tandem::MainComponent component;
        const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory)
                              .getChildFile("tandem-export-test.wav");
        juce::String error;

        if (!component.writeMixToWav(file, error))
        {
            std::cout << "export failed: " << error << std::endl;
            return 1;
        }

        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));

        if (reader == nullptr || reader->lengthInSamples <= 0)
        {
            std::cout << "export file could not be read back" << std::endl;
            return 1;
        }

        const double seconds = static_cast<double>(reader->lengthInSamples) / reader->sampleRate;
        juce::AudioBuffer<float> sample(2, juce::jmin(44100 * 2, static_cast<int>(reader->lengthInSamples)));
        reader->read(&sample, 0, sample.getNumSamples(), 0, true, true);
        const float peak = sample.getMagnitude(0, sample.getNumSamples());

        std::cout << "wav: " << seconds << " s, " << reader->numChannels << " ch, "
                  << reader->bitsPerSample << " bit, peak " << peak << std::endl;

        file.deleteFile();
        return seconds > 10.0 && peak > 0.01f ? 0 : 1;
    }

    static int runIoTest()
    {
        tandem::Project project;
        project.markers.push_back({ "Round trip", 12.0 });
        project.metadata.artist = "Mira Hale";
        project.metadata.album = "After Hours";
        project.metadata.genre = "Synthwave";
        project.metadata.year = "2024";
        project.metadata.musicalKey = "F# minor";
        const juce::String copyrightText = juce::String::fromUTF8("\xc2\xa9 2026 Night Label");
        project.metadata.copyright = copyrightText;
        project.metadata.notes = "Line one\nLine two";
        project.metadata.lyrics = "La la";
        project.metadata.musicBrainzId = "rec-123";
        project.metadata.musicBrainzType = "recording";
        project.metadata.musicBrainzUrl = "https://musicbrainz.org/recording/rec-123";

        tandem::ModDevice lfo;
        lfo.name = "Test LFO";
        lfo.type = tandem::ModDeviceType::lfo;
        lfo.rate = 0.5f;
        lfo.depth = 0.8f;
        lfo.shape = "triangle";
        project.tracks[0]->modRack.devices.push_back(lfo);
        project.tracks[0]->modRack.routes.push_back({ 0, tandem::ModTarget::pan, -0.4f });
        project.tracks[0]->modRack.bypass = true;
        project.tracks[1]->pluginPath = "/tmp/Test Gain.vst3";
        project.tracks[1]->pluginIdentifier = "VST3-Test Gain-123";
        project.tracks[1]->pluginName = "Test Gain";
        project.tracks[1]->pluginState = "QUJD";
        project.tracks[2]->instrumentPluginPath = "/tmp/Test Synth.vst3";
        project.tracks[2]->instrumentPluginIdentifier = "VST3-Test Synth-456";
        project.tracks[2]->instrumentPluginName = "Test Synth";
        project.tracks[2]->instrumentPluginState = "REVG";

        const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory)
                              .getChildFile("tandem-roundtrip.tandemproj");
        juce::String error;

        if (!tandem::ProjectIO::save(project, file, error))
        {
            std::cout << "save failed: " << error << std::endl;
            return 1;
        }

        tandem::Project loaded;

        if (!tandem::ProjectIO::load(loaded, file, error))
        {
            std::cout << "load failed: " << error << std::endl;
            return 1;
        }

        const auto snapshot = tandem::ProjectIO::toJson(loaded);
        tandem::Project restored;

        if (!tandem::ProjectIO::applyJson(restored, snapshot, error))
        {
            std::cout << "snapshot failed: " << error << std::endl;
            return 1;
        }

        const bool ok = loaded.tracks.size() == project.tracks.size()
                        && loaded.markers.size() == project.markers.size()
                        && restored.tracks.size() == project.tracks.size()
                        && std::abs(loaded.bpm.load() - project.bpm.load()) < 0.001
                        && loaded.markers.back().name == "Round trip"
                        && loaded.tracks[0]->modRack.devices.size() == 1
                        && loaded.tracks[0]->modRack.routes.size() == 1
                        && loaded.tracks[0]->modRack.devices[0].shape == "triangle"
                        && loaded.tracks[0]->modRack.bypass
                        && loaded.tracks[1]->pluginName == "Test Gain"
                        && loaded.tracks[1]->pluginState == "QUJD"
                        && restored.tracks[1]->pluginIdentifier == "VST3-Test Gain-123"
                        && loaded.tracks[2]->instrumentPluginName == "Test Synth"
                        && loaded.tracks[2]->instrumentPluginState == "REVG"
                        && restored.tracks[2]->instrumentPluginIdentifier
                               == "VST3-Test Synth-456"
                        && loaded.metadata.artist == "Mira Hale"
                        && loaded.metadata.album == "After Hours"
                        && loaded.metadata.genre == "Synthwave"
                        && loaded.metadata.year == "2024"
                        && loaded.metadata.musicalKey == "F# minor"
                        && loaded.metadata.copyright == copyrightText
                        && loaded.metadata.notes == "Line one\nLine two"
                        && restored.metadata.lyrics == "La la"
                        && restored.metadata.musicBrainzId == "rec-123"
                        && restored.metadata.musicBrainzType == "recording"
                        && restored.metadata.musicBrainzUrl
                               == "https://musicbrainz.org/recording/rec-123";

        std::cout << "tracks: " << loaded.tracks.size() << ", markers: " << loaded.markers.size()
                  << ", bpm: " << loaded.bpm.load() << " -> " << (ok ? "ok" : "mismatch")
                  << std::endl;

        if (!ok)
            std::cout << "  metadata: artist='" << loaded.metadata.artist << "' album='"
                      << loaded.metadata.album << "' genre='" << loaded.metadata.genre
                      << "' year='" << loaded.metadata.year << "' key='"
                      << loaded.metadata.musicalKey << "' copyright='" << loaded.metadata.copyright
                      << "' notes='" << loaded.metadata.notes << "' lyrics='"
                      << loaded.metadata.lyrics << "' mbid='" << loaded.metadata.musicBrainzId
                      << "' type='" << loaded.metadata.musicBrainzType << "' url='"
                      << loaded.metadata.musicBrainzUrl << "' restoredNotes='"
                      << restored.metadata.notes << "' restoredLyrics='"
                      << restored.metadata.lyrics << "' restoredUrl='"
                      << restored.metadata.musicBrainzUrl << "'" << std::endl;

        bool musicBrainzOk = true;
        auto expectMb = [&musicBrainzOk](bool condition, const char* label)
        {
            if (!condition)
            {
                std::cout << "musicbrainz test failed: " << label << std::endl;
                musicBrainzOk = false;
            }
        };

        const auto songUrl = tandem::MusicBrainzClient::buildSearchUrl(
            "Night Transit & More", "recording", 5);
        expectMb(songUrl.startsWith("https://musicbrainz.org/ws/2/recording?"),
                 "song search URL");
        expectMb(songUrl.contains("fmt=json") && songUrl.contains("limit=5"),
                 "song URL parameters");
        expectMb(songUrl.contains("query=") && !songUrl.contains(" & More"),
                 "song URL query encoding");
        const auto albumUrl = tandem::MusicBrainzClient::buildSearchUrl("After Hours", "release");
        expectMb(albumUrl.startsWith("https://musicbrainz.org/ws/2/release?"),
                 "album search URL");

        juce::String capturedUrl;
        const juce::String recordingFixture = R"JSON(
        {
          "recordings": [
            {
              "id": "rec-1",
              "title": "Night Transit",
              "length": 215000,
              "score": 100,
              "first-release-date": "2024-05-10",
              "artist-credit": [
                { "name": "Mira Hale", "joinphrase": " feat. ", "artist": { "id": "art-1", "name": "Mira Hale" } },
                { "name": "Kai", "artist": { "id": "art-2", "name": "Kai" } }
              ],
              "releases": [
                {
                  "id": "rel-1",
                  "title": "After Hours",
                  "date": "2024-05-10",
                  "country": "US",
                  "release-group": { "primary-type": "Album", "secondary-types": ["Live"] }
                }
              ],
              "genres": [ { "name": "Synthwave" } ]
            },
            { "id": "", "title": "Invalid row" }
          ]
        }
        )JSON";

        tandem::MusicBrainzClient recordingClient(
            [&](const juce::String& url, juce::String& response, juce::String& fetchError)
            {
                capturedUrl = url;
                response = recordingFixture;
                fetchError.clear();
                return true;
            });
        juce::String mbError;
        const auto recordings = recordingClient.search("Night Transit", "recording", mbError);
        expectMb(mbError.isEmpty() && recordings.size() == 1, "recording result count");
        expectMb(capturedUrl.startsWith("https://musicbrainz.org/ws/2/recording?"),
                 "recording fetch URL");

        if (recordings.size() == 1)
        {
            const auto& result = recordings[0];
            expectMb(result.isValid() && result.entity == "recording", "recording identity");
            expectMb(result.id == "rec-1" && result.title == "Night Transit",
                     "recording title and id");
            expectMb(result.artist == "Mira Hale feat. Kai" && result.artistId == "art-1",
                     "recording artist credit");
            expectMb(result.album == "After Hours" && result.releaseId == "rel-1",
                     "recording release");
            expectMb(result.releaseType == "Album / Live", "recording release type");
            expectMb(result.date == "2024-05-10" && result.year == "2024",
                     "recording release date");
            expectMb(result.country == "US" && result.genre == "Synthwave",
                     "recording country and genre");
            expectMb(result.score == 100 && result.durationMs == 215000,
                     "recording score and duration");
            expectMb(result.url == "https://musicbrainz.org/recording/rec-1",
                     "recording URL");
            expectMb(result.subtitle().contains("After Hours")
                         && result.subtitle().contains("Album / Live"),
                     "recording subtitle");
        }

        const juce::String releaseFixture = R"JSON(
        {
          "releases": [
            {
              "id": "rel-2",
              "title": "After Hours",
              "date": "2024-05-10",
              "country": "GB",
              "score": 95,
              "release-group": { "primary-type": "Album" },
              "artist-credit": [
                { "name": "Mira Hale", "artist": { "id": "art-1", "name": "Mira Hale" } }
              ],
              "label-info": [
                { "catalog-number": "CAT-042", "label": { "name": "Night Label" } }
              ],
              "genres": [ { "name": "Electronic" } ]
            }
          ]
        }
        )JSON";

        tandem::MusicBrainzClient releaseClient(
            [&](const juce::String& url, juce::String& response, juce::String& fetchError)
            {
                capturedUrl = url;
                response = releaseFixture;
                fetchError.clear();
                return true;
            });
        const auto releases = releaseClient.search("After Hours", "release", mbError);
        expectMb(mbError.isEmpty() && releases.size() == 1, "release result count");
        expectMb(capturedUrl.startsWith("https://musicbrainz.org/ws/2/release?"),
                 "release fetch URL");

        if (releases.size() == 1)
        {
            const auto& result = releases[0];
            expectMb(result.isValid() && result.entity == "release"
                         && result.album == "After Hours",
                     "release identity");
            expectMb(result.id == "rel-2" && result.title == "After Hours"
                         && result.artist == "Mira Hale",
                     "release title and artist");
            expectMb(result.year == "2024" && result.releaseType == "Album"
                         && result.country == "GB" && result.genre == "Electronic",
                     "release metadata");
            expectMb(result.label == "Night Label" && result.catalogNumber == "CAT-042",
                     "release label info");
            expectMb(result.url == "https://musicbrainz.org/release/rel-2"
                         && result.score == 95,
                     "release URL and score");
        }

        // Real search payloads often use tags instead of genres.
        juce::String tagError;
        const auto tagResults = tandem::MusicBrainzClient::parseSearchResponse(
            R"JSON({"recordings":[{"id":"rec-tags","title":"Tag Song","artist-credit":[{"name":"Tag Artist","artist":{"id":"art-tags"}}],"tags":[{"name":"Ambient","count":3}]}]})JSON",
            "recording", tagError);
        expectMb(tagError.isEmpty() && tagResults.size() == 1
                     && tagResults[0].artist == "Tag Artist" && tagResults[0].genre == "Ambient"
                     && tagResults[0].year.isEmpty(),
                 "tags fallback and optional fields");

        juce::String apiParseError;
        const auto apiErrorResults = tandem::MusicBrainzClient::parseSearchResponse(
            R"JSON({"error":"The MusicBrainz web server is currently busy. Please try again later."})JSON",
            "recording", apiParseError);
        expectMb(apiErrorResults.isEmpty() && apiParseError.contains("currently busy"),
                 "API error message");

        // Applying matches: recording fills title and album, release keeps title,
        // and empty result fields preserve existing values.
        tandem::Project applied;
        applied.name = "Old Title";
        applied.metadata.artist = "Old Artist";
        applied.metadata.album = "Old Album";
        applied.metadata.year = "1999";
        applied.metadata.genre = "Rock";
        applied.metadata.musicalKey = "C major";
        applied.metadata.copyright = "Old Label";
        applied.metadata.notes = "Keep notes";
        applied.metadata.lyrics = "Keep lyrics";

        if (recordings.size() == 1)
        {
            tandem::applyMusicBrainzResult(applied, recordings[0]);
            expectMb(applied.name == "Night Transit" && applied.metadata.album == "After Hours"
                         && applied.metadata.artist == "Mira Hale feat. Kai"
                         && applied.metadata.year == "2024"
                         && applied.metadata.genre == "Synthwave",
                     "recording match fills song data");
            expectMb(applied.metadata.musicBrainzId == "rec-1"
                         && applied.metadata.musicBrainzType == "recording"
                         && applied.metadata.musicBrainzUrl
                                == "https://musicbrainz.org/recording/rec-1",
                     "recording match saves MusicBrainz link");
            expectMb(applied.metadata.musicalKey == "C major"
                         && applied.metadata.copyright == "Old Label"
                         && applied.metadata.notes == "Keep notes"
                         && applied.metadata.lyrics == "Keep lyrics",
                     "recording match keeps notes and lyrics");
        }

        if (releases.size() == 1)
        {
            applied.name = "Keep Song Title";
            applied.metadata.album = "Old Album";
            applied.metadata.artist = "Old Artist";
            applied.metadata.year = "1999";
            applied.metadata.genre = "Rock";
            tandem::applyMusicBrainzResult(applied, releases[0]);
            expectMb(applied.name == "Keep Song Title" && applied.metadata.album == "After Hours"
                         && applied.metadata.artist == "Mira Hale"
                         && applied.metadata.year == "2024"
                         && applied.metadata.genre == "Electronic",
                     "release match keeps title and fills album");
            expectMb(applied.metadata.musicBrainzId == "rel-2"
                         && applied.metadata.musicBrainzType == "release"
                         && applied.metadata.musicBrainzUrl
                                == "https://musicbrainz.org/release/rel-2",
                     "release match saves MusicBrainz link");
        }

        tandem::Project partialApply;
        partialApply.name = "Original Song";
        partialApply.metadata.artist = "Original Artist";
        partialApply.metadata.album = "Original Album";
        partialApply.metadata.year = "2001";
        partialApply.metadata.genre = "Jazz";
        tandem::MusicBrainzResult partialMatch;
        partialMatch.entity = "recording";
        partialMatch.id = "rec-partial";
        partialMatch.title = "Matched Song";
        partialMatch.url = "https://musicbrainz.org/recording/rec-partial";
        tandem::applyMusicBrainzResult(partialApply, partialMatch);
        expectMb(partialApply.name == "Matched Song"
                     && partialApply.metadata.artist == "Original Artist"
                     && partialApply.metadata.album == "Original Album"
                     && partialApply.metadata.year == "2001"
                     && partialApply.metadata.genre == "Jazz"
                     && partialApply.metadata.musicBrainzId == "rec-partial",
                 "empty result fields keep project values");

        tandem::Project invalidApply;
        invalidApply.name = "Unchanged";
        invalidApply.metadata.notes = "Still here";
        tandem::MusicBrainzResult invalidMatch;
        invalidMatch.entity = "recording";
        invalidMatch.id = "broken";
        tandem::applyMusicBrainzResult(invalidApply, invalidMatch);
        expectMb(invalidApply.name == "Unchanged" && invalidApply.metadata.notes == "Still here"
                     && invalidApply.metadata.musicBrainzId.isEmpty(),
                 "invalid match changes nothing");

        std::atomic<bool> cancelFlag { true };
        bool cancelFetcherCalled = false;
        tandem::MusicBrainzClient cancelledClient(
            [&](const juce::String&, juce::String& fetchResponse, juce::String& fetchError)
            {
                cancelFetcherCalled = true;
                fetchResponse = "{}";
                fetchError.clear();
                return true;
            });
        const auto cancelledSearch = cancelledClient.search("Night Transit", "recording", mbError,
                                                           &cancelFlag);
        expectMb(cancelledSearch.isEmpty() && mbError == "Search cancelled."
                     && !cancelFetcherCalled,
                 "cancelled search");

        bool fetcherCalled = false;
        tandem::MusicBrainzClient failingClient(
            [&](const juce::String&, juce::String& response, juce::String& fetchError)
            {
                fetcherCalled = true;
                response.clear();
                fetchError = "offline";
                return false;
            });
        const auto failedSearch = failingClient.search("Night Transit", "recording", mbError);
        expectMb(failedSearch.isEmpty() && mbError == "offline" && fetcherCalled,
                 "fetch failure");
        fetcherCalled = false;
        const auto emptyQuery = failingClient.search("   ", "recording", mbError);
        expectMb(emptyQuery.isEmpty() && mbError.contains("Enter") && !fetcherCalled,
                 "empty query");

        juce::String parseError;
        const auto badJson = tandem::MusicBrainzClient::parseSearchResponse("not json", "recording",
                                                                             parseError);
        expectMb(badJson.isEmpty() && parseError.contains("unreadable"), "invalid JSON");
        parseError.clear();
        const auto noRows = tandem::MusicBrainzClient::parseSearchResponse(
            "{\"recordings\":[]}", "recording", parseError);
        expectMb(noRows.isEmpty() && parseError.isEmpty(), "zero results is not an error");
        parseError.clear();
        const auto missingRows = tandem::MusicBrainzClient::parseSearchResponse(
            "{}", "release", parseError);
        expectMb(missingRows.isEmpty() && parseError.contains("no albums"),
                 "missing result list");

        // Headless panel flow: search, select a result, apply, switch lyrics, edit notes,
        // clear the query, then restore the saved undo snapshot.
        bool panelFlowOk = true;
        const char* flowStage = "initial";
        {
            tandem::Project flowProject;
            flowProject.name = "Old Song";
            flowProject.metadata.artist = "Old Artist";
            flowProject.metadata.album = "Old Album";
            flowProject.metadata.year = "1999";
            flowProject.metadata.genre = "Rock";
            flowProject.metadata.notes = "Old notes";

            const juce::String flowFixture = R"JSON(
            {
              "recordings": [
                {
                  "id": "flow-rec-1",
                  "title": "Night Transit",
                  "score": 100,
                  "first-release-date": "2025-04-12",
                  "artist-credit": [
                    { "name": "Flow Artist", "artist": { "id": "flow-art-1", "name": "Flow Artist" } }
                  ],
                  "releases": [
                    {
                      "id": "flow-rel-1",
                      "title": "Flow Album",
                      "date": "2025-04-12",
                      "release-group": { "primary-type": "Album" }
                    }
                  ],
                  "tags": [ { "name": "Dream Pop", "count": 2 } ]
                },
                {
                  "id": "flow-rec-2",
                  "title": "Night Transit (Live)",
                  "score": 90,
                  "first-release-date": "2026-01-20",
                  "artist-credit": [
                    { "name": "Flow Artist", "artist": { "id": "flow-art-1", "name": "Flow Artist" } }
                  ],
                  "releases": [
                    {
                      "id": "flow-rel-2",
                      "title": "Flow Live",
                      "date": "2026-01-20",
                      "release-group": { "primary-type": "Live" }
                    }
                  ],
                  "tags": [ { "name": "Dream Pop", "count": 2 } ]
                }
              ],
              "releases": [
                {
                  "id": "flow-rel-10",
                  "title": "Flow Album",
                  "date": "2024-02-03",
                  "country": "CA",
                  "score": 98,
                  "release-group": { "primary-type": "Album" },
                  "artist-credit": [
                    { "name": "Album Artist", "artist": { "id": "flow-art-10", "name": "Album Artist" } }
                  ],
                  "genres": [ { "name": "Indie Pop" } ]
                }
              ]
            }
            )JSON";

            juce::String requestedFlowUrl;
            tandem::MusicBrainzClient::Fetcher flowFetcher =
                [&](const juce::String& url, juce::String& fetchResponse, juce::String& fetchError)
                {
                    requestedFlowUrl = url;
                    fetchResponse = flowFixture;
                    fetchError.clear();
                    return true;
                };

            int beforeEdits = 0;
            int changes = 0;
            juce::String firstUndoSnapshot;

            {
                tandem::ProjectDataPanel panel(flowProject, flowFetcher);
                panel.onBeforeEdit = [&]
                {
                    ++beforeEdits;

                    if (beforeEdits == 1)
                        firstUndoSnapshot = tandem::ProjectIO::toJson(flowProject);
                };
                panel.onChanged = [&] { ++changes; };
                panel.setSize(1400, 372);
                panel.syncFromProject();

                auto* titleEditor = findProjectDataChild<juce::TextEditor>(
                    panel, "projectData.title");
                auto* artistEditor = findProjectDataChild<juce::TextEditor>(
                    panel, "projectData.artist");
                auto* notesEditor = findProjectDataChild<juce::TextEditor>(
                    panel, "projectData.notesEditor");
                auto* lyricsEditor = findProjectDataChild<juce::TextEditor>(
                    panel, "projectData.lyricsEditor");
                auto* searchEditor = findProjectDataChild<juce::TextEditor>(
                    panel, "projectData.searchEditor");
                auto* searchButton = findProjectDataChild<juce::TextButton>(
                    panel, "projectData.searchButton");
                auto* albumButton = findProjectDataChild<juce::TextButton>(
                    panel, "projectData.albumButton");
                auto* useButton = findProjectDataChild<juce::TextButton>(
                    panel, "projectData.useButton");
                auto* lyricsTab = findProjectDataChild<juce::TextButton>(
                    panel, "projectData.lyricsTab");

                auto pump = [](int milliseconds)
                {
                    juce::MessageManager::getInstance()->runDispatchLoopUntil(milliseconds);
                };

                panelFlowOk = titleEditor != nullptr && artistEditor != nullptr
                              && notesEditor != nullptr && lyricsEditor != nullptr
                              && searchEditor != nullptr && searchButton != nullptr
                              && albumButton != nullptr && useButton != nullptr
                              && lyricsTab != nullptr;

                if (panelFlowOk)
                    panelFlowOk = titleEditor->getText() == "Old Song"
                                  && searchEditor->getText() == "Old Song Old Artist"
                                  && notesEditor->getText() == "Old notes"
                                  && !lyricsEditor->isVisible() && !useButton->isEnabled();

                if (panelFlowOk)
                {
                    flowStage = "song search";
                    searchEditor->setText("Night Transit", true);
                    searchButton->triggerClick();
                    pump(10);

                    for (int wait = 0; wait < 300 && !searchButton->isEnabled(); ++wait)
                        pump(10);

                    panelFlowOk = searchButton->isEnabled() && useButton->isEnabled()
                                  && requestedFlowUrl.startsWith(
                                      "https://musicbrainz.org/ws/2/recording?")
                                  && flowProject.name == "Old Song"
                                  && panel.keyPressed(juce::KeyPress(juce::KeyPress::downKey))
                                  && panel.keyPressed(juce::KeyPress(juce::KeyPress::upKey));
                }

                if (panelFlowOk)
                {
                    flowStage = "song apply";
                    useButton->triggerClick();
                    pump(10);
                    panelFlowOk = flowProject.name == "Night Transit"
                                  && flowProject.metadata.artist == "Flow Artist"
                                  && flowProject.metadata.album == "Flow Album"
                                  && flowProject.metadata.year == "2025"
                                  && flowProject.metadata.genre == "Dream Pop"
                                  && flowProject.metadata.musicBrainzId == "flow-rec-1"
                                  && flowProject.metadata.musicBrainzType == "recording"
                                  && flowProject.metadata.musicBrainzUrl
                                         == "https://musicbrainz.org/recording/flow-rec-1"
                                  && flowProject.metadata.notes == "Old notes"
                                  && titleEditor->getText() == "Night Transit"
                                  && beforeEdits == 1 && changes == 1;
                }

                if (panelFlowOk)
                {
                    flowStage = "lyrics edit";
                    lyricsTab->triggerClick();
                    pump(10);
                    panelFlowOk = lyricsEditor->isVisible() && !notesEditor->isVisible();
                    lyricsEditor->setText("Flow lyrics", true);
                    pump(10);
                    panelFlowOk = panelFlowOk && flowProject.metadata.lyrics == "Flow lyrics"
                                  && beforeEdits == 2 && changes == 2;
                }

                if (panelFlowOk)
                {
                    flowStage = "empty query";
                    searchEditor->setText("   ", true);
                    searchButton->triggerClick();
                    pump(10);
                    panelFlowOk = !useButton->isEnabled()
                                  && flowProject.metadata.lyrics == "Flow lyrics";
                }

                if (panelFlowOk)
                {
                    flowStage = "undo restore";
                    juce::String undoError;
                    panelFlowOk = tandem::ProjectIO::applyJson(flowProject, firstUndoSnapshot,
                                                               undoError)
                                  && flowProject.name == "Old Song"
                                  && flowProject.metadata.artist == "Old Artist"
                                  && flowProject.metadata.album == "Old Album"
                                  && flowProject.metadata.notes == "Old notes"
                                  && flowProject.metadata.lyrics.isEmpty();
                    panel.syncFromProject();
                    panelFlowOk = panelFlowOk && titleEditor->getText() == "Old Song"
                                  && notesEditor->getText() == "Old notes"
                                  && lyricsEditor->getText().isEmpty();
                }

                if (panelFlowOk)
                {
                    flowStage = "album search";
                    albumButton->triggerClick();
                    pump(10);
                    panelFlowOk = !useButton->isEnabled()
                                  && flowProject.metadata.artist == "Old Artist";

                    searchEditor->setText("Flow Album", true);
                    searchButton->triggerClick();
                    pump(10);

                    for (int wait = 0; wait < 300 && !searchButton->isEnabled(); ++wait)
                        pump(10);

                    panelFlowOk = panelFlowOk && searchButton->isEnabled()
                                  && useButton->isEnabled()
                                  && requestedFlowUrl.startsWith(
                                      "https://musicbrainz.org/ws/2/release?");
                }

                if (panelFlowOk)
                {
                    flowStage = "album apply";
                    const int editsBeforeAlbum = beforeEdits;
                    const int changesBeforeAlbum = changes;
                    useButton->triggerClick();
                    pump(10);
                    panelFlowOk = flowProject.name == "Old Song"
                                  && flowProject.metadata.artist == "Album Artist"
                                  && flowProject.metadata.album == "Flow Album"
                                  && flowProject.metadata.year == "2024"
                                  && flowProject.metadata.genre == "Indie Pop"
                                  && flowProject.metadata.musicBrainzId == "flow-rel-10"
                                  && flowProject.metadata.musicBrainzType == "release"
                                  && flowProject.metadata.musicBrainzUrl
                                         == "https://musicbrainz.org/release/flow-rel-10"
                                  && flowProject.metadata.notes == "Old notes"
                                  && titleEditor->getText() == "Old Song"
                                  && beforeEdits == editsBeforeAlbum + 1
                                  && changes == changesBeforeAlbum + 1;
                }
            }

            if (panelFlowOk)
            {
                flowStage = "auto query";
                tandem::Project queryProject;
                queryProject.name = "Old Song";
                queryProject.metadata.artist = "Old Artist";
                tandem::ProjectDataPanel queryPanel(queryProject, flowFetcher);
                queryPanel.setSize(1400, 372);
                queryPanel.syncFromProject();

                auto* titleEditor = findProjectDataChild<juce::TextEditor>(
                    queryPanel, "projectData.title");
                auto* artistEditor = findProjectDataChild<juce::TextEditor>(
                    queryPanel, "projectData.artist");
                auto* searchEditor = findProjectDataChild<juce::TextEditor>(
                    queryPanel, "projectData.searchEditor");
                auto pump = [](int milliseconds)
                {
                    juce::MessageManager::getInstance()->runDispatchLoopUntil(milliseconds);
                };

                bool queryOk = titleEditor != nullptr && artistEditor != nullptr
                               && searchEditor != nullptr
                               && searchEditor->getText() == "Old Song Old Artist";

                if (queryOk)
                {
                    titleEditor->setText("New Song", true);
                    pump(10);
                    queryOk = queryProject.name == "New Song"
                              && searchEditor->getText() == "New Song Old Artist";
                }

                if (queryOk)
                {
                    artistEditor->setText("New Artist", true);
                    pump(10);
                    queryOk = queryProject.metadata.artist == "New Artist"
                              && searchEditor->getText() == "New Song New Artist";
                }

                if (queryOk)
                {
                    queryProject.name = "External Rename";
                    queryPanel.syncFromProject();
                    queryOk = titleEditor->getText() == "External Rename"
                              && searchEditor->getText() == "External Rename New Artist";
                }

                panelFlowOk = panelFlowOk && queryOk;
            }
        }

        if (!panelFlowOk)
            std::cout << "panel flow test failed at " << flowStage << std::endl;

        bool importOk = true;
        auto checkImport = [&importOk](bool condition, const char* label)
        {
            if (!condition)
            {
                importOk = false;
                std::cout << "import test failed: " << label << std::endl;
            }
        };

        {
            struct Bytes
            {
                std::vector<uint8_t> d;

                void u8(uint8_t v) { d.push_back(v); }
                void u16le(uint16_t v)
                {
                    d.push_back(static_cast<uint8_t>(v & 0xff));
                    d.push_back(static_cast<uint8_t>((v >> 8) & 0xff));
                }
                void u24le(uint32_t v)
                {
                    d.push_back(static_cast<uint8_t>(v & 0xff));
                    d.push_back(static_cast<uint8_t>((v >> 8) & 0xff));
                    d.push_back(static_cast<uint8_t>((v >> 16) & 0xff));
                }
                void u32le(uint32_t v)
                {
                    for (int i = 0; i < 4; ++i)
                        d.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xff));
                }
                void u64le(uint64_t v)
                {
                    for (int i = 0; i < 8; ++i)
                        d.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xff));
                }
                void be16(uint16_t v)
                {
                    d.push_back(static_cast<uint8_t>((v >> 8) & 0xff));
                    d.push_back(static_cast<uint8_t>(v & 0xff));
                }
                void be32(uint32_t v)
                {
                    for (int i = 3; i >= 0; --i)
                        d.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xff));
                }
                void be64(uint64_t v)
                {
                    for (int i = 7; i >= 0; --i)
                        d.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xff));
                }
                void bf32(float v)
                {
                    uint32_t bits = 0;
                    std::memcpy(&bits, &v, sizeof(bits));
                    be32(bits);
                }
                void lf32(float v)
                {
                    uint32_t bits = 0;
                    std::memcpy(&bits, &v, sizeof(bits));
                    u32le(bits);
                }
                void bd(double v)
                {
                    uint64_t bits = 0;
                    std::memcpy(&bits, &v, sizeof(bits));
                    be64(bits);
                }
                void raw(const void* p, size_t n)
                {
                    const auto* c = static_cast<const uint8_t*>(p);
                    d.insert(d.end(), c, c + n);
                }
                void raw(const char* s) { raw(s, std::strlen(s)); }
                void str(const juce::String& s)
                {
                    for (int i = 0; i < s.length(); ++i)
                        d.push_back(static_cast<uint8_t>(s[i]));
                }
                void zeros(size_t n) { d.insert(d.end(), n, 0); }
            };

            const auto importDir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                       .getChildFile("tandem-import-tests");
            importDir.deleteRecursively();
            importDir.createDirectory();

            auto writeBytes = [](const juce::File& f, const Bytes& bytes)
            {
                f.getParentDirectory().createDirectory();
                return f.replaceWithData(bytes.d.data(), bytes.d.size());
            };
            auto writeText = [](const juce::File& f, const juce::String& text)
            {
                f.getParentDirectory().createDirectory();
                return f.replaceWithText(text);
            };
            auto makeWav = []()
            {
                Bytes w;
                w.raw("RIFF");
                w.u32le(236);
                w.raw("WAVE");
                w.raw("fmt ");
                w.u32le(16);
                w.u16le(1);
                w.u16le(1);
                w.u32le(44100);
                w.u32le(88200);
                w.u16le(2);
                w.u16le(16);
                w.raw("data");
                w.u32le(200);
                for (int i = 0; i < 100; ++i)
                    w.u16le(static_cast<uint16_t>(1000.0 * std::sin(i * 0.2)));
                return w;
            };
            auto writeZip = [](const juce::File& zipFile,
                               const std::vector<std::pair<juce::String, Bytes>>& entries)
            {
                zipFile.deleteFile();
                juce::ZipFile::Builder builder;
                for (const auto& entry : entries)
                    builder.addEntry(std::make_unique<juce::MemoryInputStream>(
                                         entry.second.d.data(), entry.second.d.size(), true),
                                     0, entry.first, juce::Time::getCurrentTime());
                juce::FileOutputStream out(zipFile);
                if (!out.openedOk())
                    return false;
                const bool wrote = builder.writeToStream(out, nullptr);
                out.flush();
                return wrote;
            };

            const auto pattern = tandem::ProjectImport::fileChooserPattern();
            checkImport(pattern.contains("*.tandemproj") && pattern.contains("*.rpp")
                            && pattern.contains("*.flp") && pattern.contains("*.cpr")
                            && pattern.contains("*.song") && pattern.contains("*.cwp")
                            && pattern.contains("*.wrk") && pattern.contains("*.cnp")
                            && pattern.contains("*.dawproject"),
                        "file chooser pattern");
            checkImport(tandem::ProjectImport::isSupported(juce::File("song.rpp"))
                            && tandem::ProjectImport::isSupported(juce::File("song.FLP"))
                            && tandem::ProjectImport::isSupported(juce::File("song.dawproject"))
                            && !tandem::ProjectImport::isSupported(juce::File("song.tandemproj")),
                        "isSupported extensions");

            // REAPER .rpp
            {
                const auto f = importDir.getChildFile("tandem-import.rpp");
                const juce::String rpp =
                    "<REAPER_PROJECT 0.1 \"7.0\" 1\n"
                    "  TEMPO 120 3 4\n"
                    "  <NOTES 0 0\n"
                    "    |RPP project note\n"
                    "  >\n"
                    "  MARKER 1 2 \"Intro\"\n"
                    "  MARKER 2 3 \"Outro\"\n"
                    "  <TRACK\n"
                    "    NAME \"Drums\"\n"
                    "    PEAKCOL 16711680\n"
                    "    VOLPAN 0.8 0.25\n"
                    "    MUTESOLO 1 0\n"
                    "    <ITEM\n"
                    "      POSITION 1\n"
                    "      LENGTH 2\n"
                    "      <SOURCE MIDI\n"
                    "        HASDATA 1 480 QN\n"
                    "        E 0 90 3c 64\n"
                    "        E 480 80 3c 00\n"
                    "        E 0 90 40 7f\n"
                    "        E 480 80 40 00\n"
                    "      >\n"
                    "    >\n"
                    "  >\n"
                    "  <TRACK\n"
                    "    NAME \"Bass\"\n"
                    "    <ITEM\n"
                    "      POSITION 0\n"
                    "      LENGTH 2\n"
                    "      <SOURCE WAVE\n"
                    "        FILE \"missing.wav\"\n"
                    "      >\n"
                    "    >\n"
                    "  >\n"
                    ">\n";
                writeText(f, rpp);
                tandem::Project p;
                juce::String e;
                const bool loadedRpp = tandem::ProjectIO::load(p, f, e);
                checkImport(loadedRpp, "rpp loads");
                if (loadedRpp)
                {
                    checkImport(std::abs(p.bpm.load() - 120.0) < 0.001
                                    && p.beatsPerBar.load() == 3 && p.tracks.size() == 2
                                    && p.projectFile.getFileExtension() == ".tandemproj"
                                    && p.projectFile != f,
                                "rpp tempo/meter/tracks");
                    checkImport(p.tracks[0]->name == "Drums" && p.tracks[0]->mute.load()
                                    && p.tracks[0]->clips.size() == 1
                                    && p.tracks[0]->clips[0].notes.size() == 2
                                    && std::abs(p.tracks[0]->clips[0].start - 2.0) < 0.001
                                    && std::abs(p.tracks[0]->clips[0].notes[0].start) < 0.001
                                    && std::abs(p.tracks[0]->clips[0].notes[1].start - 1.0) < 0.001
                                    && p.tracks[0]->clips[0].notes[0].pitch == 60
                                    && p.tracks[0]->clips[0].notes[1].pitch == 64,
                                "rpp midi notes");
                    checkImport(p.tracks[1]->name == "Bass" && p.tracks[1]->clips.size() == 1
                                    && p.tracks[1]->clips[0].audioFile.getFileName() == "missing.wav",
                                "rpp audio item");
                    checkImport(p.markers.size() == 2 && p.markers[0].name == "Intro"
                                    && p.markers[1].name == "Outro"
                                    && std::abs(p.markers[0].beat - 4.0) < 0.001
                                    && std::abs(p.markers[1].beat - 6.0) < 0.001
                                    && p.metadata.notes.contains("RPP project note"),
                                "rpp markers/notes");
                }
            }

            // FL Studio .flp
            {
                Bytes events;
                auto writeFlVarInt = [](Bytes& b, uint32_t value)
                {
                    while (value >= 0x80u)
                    {
                        b.u8(static_cast<uint8_t>((value & 0x7fu) | 0x80u));
                        value >>= 7;
                    }
                    b.u8(static_cast<uint8_t>(value));
                };
                auto flText = [&](Bytes& b, uint8_t id, const juce::String& text)
                {
                    b.u8(id);
                    const uint32_t byteCount = static_cast<uint32_t>((text.length() + 1) * 2);
                    writeFlVarInt(b, byteCount);
                    for (int i = 0; i < text.length(); ++i)
                        b.u16le(static_cast<uint16_t>(text[i]));
                    b.u16le(0);
                };
                auto flData = [&](Bytes& b, uint8_t id, const Bytes& payload)
                {
                    b.u8(id);
                    writeFlVarInt(b, static_cast<uint32_t>(payload.d.size()));
                    b.d.insert(b.d.end(), payload.d.begin(), payload.d.end());
                };

                const juce::String flTitle = juce::String::fromUTF8("FL \xd0\xa2\xd0\xb5\xd1\x81\xd1\x82");
                events.u8(0x9c); // tempo
                events.u32le(128000);
                flText(events, 0xc2, flTitle);
                events.u8(17);
                events.u8(4);
                events.u8(18);
                events.u8(4);

                // Channel 0: sampler with one pattern note source channel.
                events.u8(64);
                events.u16le(0);
                events.u8(21);
                events.u8(0);
                flText(events, 0xc0, "Lead");
                {
                    Bytes levels;
                    levels.u32le(3200);
                    levels.u32le(10000);
                    levels.zeros(24);
                    flData(events, 0xdb, levels);
                }
                // Channel 1: audio clip channel.
                events.u8(64);
                events.u16le(1);
                events.u8(21);
                events.u8(4);
                flText(events, 0xc0, "Vox");
                flText(events, 196, "C:\\missing\\vox.wav");

                events.u8(65);
                events.u16le(0);
                flText(events, 0xc1, "Verse");
                events.u8(150);
                events.u32le(0x00332211);
                {
                    Bytes notes;
                    auto addNote = [&](uint32_t pos, uint16_t ch, uint32_t len, uint16_t key,
                                       uint8_t vel)
                    {
                        std::vector<uint8_t> rec(24, 0);
                        rec[0] = static_cast<uint8_t>(pos & 0xff);
                        rec[1] = static_cast<uint8_t>((pos >> 8) & 0xff);
                        rec[2] = static_cast<uint8_t>((pos >> 16) & 0xff);
                        rec[3] = static_cast<uint8_t>((pos >> 24) & 0xff);
                        rec[6] = static_cast<uint8_t>(ch & 0xff);
                        rec[7] = static_cast<uint8_t>((ch >> 8) & 0xff);
                        rec[8] = static_cast<uint8_t>(len & 0xff);
                        rec[9] = static_cast<uint8_t>((len >> 8) & 0xff);
                        rec[10] = static_cast<uint8_t>((len >> 16) & 0xff);
                        rec[11] = static_cast<uint8_t>((len >> 24) & 0xff);
                        rec[12] = static_cast<uint8_t>(key & 0xff);
                        rec[13] = static_cast<uint8_t>((key >> 8) & 0xff);
                        rec[21] = vel;
                        notes.d.insert(notes.d.end(), rec.begin(), rec.end());
                    };
                    addNote(0, 0, 96, 60, 100);
                    addNote(96, 0, 96, 64, 80);
                    flData(events, 0xe0, notes);
                }
                events.u8(99);
                events.u16le(0);
                {
                    Bytes trackData;
                    trackData.u32le(1);
                    trackData.u32le(0x0000ff);
                    flData(events, 0xee, trackData);
                    flText(events, 0xef, "Lead Track");
                }
                events.u8(0xa9);
                events.u32le(0);
                {
                    Bytes item;
                    item.zeros(60);
                    auto setLe32 = [&](size_t off, uint32_t v)
                    {
                        item.d[off] = static_cast<uint8_t>(v & 0xff);
                        item.d[off + 1] = static_cast<uint8_t>((v >> 8) & 0xff);
                        item.d[off + 2] = static_cast<uint8_t>((v >> 16) & 0xff);
                        item.d[off + 3] = static_cast<uint8_t>((v >> 24) & 0xff);
                    };
                    auto setLe16 = [&](size_t off, uint16_t v)
                    {
                        item.d[off] = static_cast<uint8_t>(v & 0xff);
                        item.d[off + 1] = static_cast<uint8_t>((v >> 8) & 0xff);
                    };
                    setLe32(0, 0);
                    setLe16(4, 20480);
                    setLe16(6, 20480);
                    setLe32(8, 192);
                    setLe16(12, 499);
                    setLe16(18, 0);
                    setLe32(24, 0);
                    item.d[52] = 0;
                    item.d[53] = 0;
                    item.d[54] = 0x80;
                    item.d[55] = 0x3f; // 1.0f at offset 52
                    item.zeros(60);
                    setLe32(60 + 0, 0);
                    setLe16(60 + 4, 20480);
                    setLe16(60 + 6, 1);
                    setLe32(60 + 8, 96);
                    setLe16(60 + 12, 498);
                    setLe16(60 + 18, 0);
                    setLe32(60 + 24, 0);
                    flData(events, 233, item);
                }

                Bytes flp;
                flp.raw("FLhd");
                flp.u32le(6);
                flp.u16le(0);
                flp.u16le(2);
                flp.u16le(96);
                flp.raw("FLdt");
                flp.u32le(static_cast<uint32_t>(events.d.size()));
                flp.d.insert(flp.d.end(), events.d.begin(), events.d.end());
                const auto f = importDir.getChildFile("tandem-import.flp");
                writeBytes(f, flp);
                tandem::Project p;
                juce::String e;
                const bool loadedFlp = tandem::ProjectIO::load(p, f, e);
                checkImport(loadedFlp, "flp loads");
                if (loadedFlp)
                {
                    checkImport(std::abs(p.bpm.load() - 128.0) < 0.001
                                    && p.name == flTitle && p.tracks.size() == 2,
                                "flp header/tempo/tracks");
                    checkImport(p.tracks[0]->name == "Lead" && p.tracks[0]->clips.size() == 1
                                    && p.tracks[0]->clips[0].name == "Verse"
                                    && p.tracks[0]->clips[0].notes.size() == 2
                                    && std::abs(p.tracks[0]->clips[0].length - 2.0) < 0.001
                                    && std::abs(p.tracks[0]->clips[0].notes[1].start - 1.0) < 0.001
                                    && p.tracks[0]->clips[0].notes[0].pitch == 60,
                                "flp pattern placement");
                    checkImport(p.tracks[1]->name == "Vox" && p.tracks[1]->instrument == "Audio"
                                    && p.tracks[1]->clips.size() == 1
                                    && p.tracks[1]->clips[0].audioFile.getFileName() == "vox.wav",
                                "flp audio channel");
                }
            }

            // Studio One .song
            {
                const juce::String songXml = R"XML(<?xml version="1.0" encoding="UTF-8"?>
<Song xmlns:x="http://www.presonus.com/xml" x:id="Root">
  <timeContext x:id="timeContext">
    <tempoMap x:id="tempoMap"><TempoMapSegment start="0" tempo="0.5"/></tempoMap>
    <timeSignatureMap x:id="timeSignatureMap"><TimeSignatureMapSegment start="0" numerator="3" denominator="4"/></timeSignatureMap>
  </timeContext>
  <Tracks x:id="Tracks">
    <MediaTrack name="Piano" color="#ff3366cc" mediaType="instrument" activeLayer="1">
      <channelID x:id="channelID" uid="ch1"/>
      <Layers x:id="Layers">
        <Layer x:id="Layer" id="1" layerName="Main">
          <Events x:id="Events">
            <MusicPart name="Riff" start="1" length="2" clipID="m1" offset="0" color="#ff112233"/>
          </Events>
        </Layer>
      </Layers>
    </MediaTrack>
    <MediaTrack name="Vocal" mediaType="audio">
      <channelID x:id="channelID" uid="ch2"/>
    </MediaTrack>
    <MarkerTrack name="Markers">
      <Events x:id="Events"><MarkerEvent name="Chorus" start="4"/></Events>
    </MarkerTrack>
  </Tracks>
</Song>)XML";
                const juce::String poolXml =
                    "<MediaPool xmlns:x=\"http://www.presonus.com/xml\"><MediaFile mediaID=\"m1\">"
                    "<path url=\"file:///tmp/missing.wav\"/>"
                    "<dataPath url=\"media:///Performances/t1/riff.musicx\"/>"
                    "</MediaFile></MediaPool>";
                const juce::String mixerXml =
                    "<AudioMixer xmlns:x=\"http://www.presonus.com/xml\">"
                    "<AudioChannel gain=\"0.5\" pan=\"0.25\" mute=\"1\" solo=\"1\">"
                    "<uniqueID x:id=\"uniqueID\" uid=\"ch1\"/></AudioChannel>"
                    "<AudioChannel gain=\"1.0\" pan=\"0.5\" mute=\"0\" solo=\"0\">"
                    "<uniqueID x:id=\"uniqueID\" uid=\"ch2\"/></AudioChannel>"
                    "</AudioMixer>";
                const juce::String metainfoXml =
                    "<MetaInfo>"
                    "<Attribute id=\"Document:Title\" value=\"Studio Song\"/>"
                    "<Attribute id=\"Media:Artist\" value=\"S1 Artist\"/>"
                    "<Attribute id=\"Media:Album\" value=\"S1 Album\"/>"
                    "<Attribute id=\"Document:Year\" value=\"2025\"/>"
                    "</MetaInfo>";

                Bytes perf;
                perf.u8('{');
                auto key = [&](const char* name)
                {
                    perf.u8('U');
                    perf.u8(static_cast<uint8_t>(std::strlen(name)));
                    perf.raw(name);
                };
                auto addPerfNote = [&](int start, int length, int pitch, float velocity)
                {
                    perf.u8('{');
                    key("start");
                    perf.u8('i');
                    perf.u8(static_cast<uint8_t>(start));
                    key("length");
                    perf.u8('i');
                    perf.u8(static_cast<uint8_t>(length));
                    key("pitch");
                    perf.u8('i');
                    perf.u8(static_cast<uint8_t>(pitch));
                    key("velocity");
                    perf.u8('d');
                    perf.bf32(velocity);
                    perf.u8('}');
                };
                key("events");
                perf.u8('[');
                addPerfNote(0, 1, 60, 0.8f);
                addPerfNote(1, 1, 64, 0.6f);
                perf.u8(']');
                perf.u8('}');

                std::vector<std::pair<juce::String, Bytes>> entries;
                auto addEntry = [&](const char* name, const juce::String& text)
                {
                    Bytes b;
                    b.str(text);
                    entries.push_back({ juce::String(name), std::move(b) });
                };
                addEntry("Song/song.xml", songXml);
                addEntry("Song/mediapool.xml", poolXml);
                addEntry("Devices/audiomixer.xml", mixerXml);
                addEntry("metainfo.xml", metainfoXml);
                addEntry("notes.txt", "Session notes");
                entries.push_back({ "Performances/t1/riff.musicx", std::move(perf) });
                const auto f = importDir.getChildFile("tandem-import-song.song");
                writeZip(f, entries);
                tandem::Project p;
                juce::String e;
                const bool loadedSong = tandem::ProjectIO::load(p, f, e);
                checkImport(loadedSong, "studio one song loads");
                if (loadedSong)
                {
                    checkImport(std::abs(p.bpm.load() - 120.0) < 0.001
                                    && p.beatsPerBar.load() == 3 && p.name == "Studio Song"
                                    && p.metadata.artist == "S1 Artist"
                                    && p.metadata.album == "S1 Album"
                                    && p.metadata.year == "2025"
                                    && p.metadata.notes == "Session notes",
                                "studio one tempo/meta");
                    checkImport(p.tracks.size() == 2 && p.tracks[0]->name == "Piano"
                                    && p.tracks[0]->instrument == "instrument"
                                    && std::abs(p.tracks[0]->gain.load() - 0.5f) < 0.001f
                                    && std::abs(p.tracks[0]->pan.load() + 0.5f) < 0.001f
                                    && p.tracks[0]->mute.load() && p.tracks[0]->solo.load(),
                                "studio one track/mixer");
                    checkImport(p.tracks[0]->clips.size() == 1
                                    && p.tracks[0]->clips[0].name == "Riff"
                                    && std::abs(p.tracks[0]->clips[0].start - 1.0) < 0.001
                                    && p.tracks[0]->clips[0].notes.size() == 2
                                    && p.tracks[0]->clips[0].notes[0].pitch == 60
                                    && p.tracks[0]->clips[0].notes[1].pitch == 64
                                    && std::abs(p.tracks[0]->clips[0].notes[1].start - 1.0) < 0.001
                                    && std::abs(p.tracks[0]->clips[0].notes[0].velocity - 0.8f) < 0.001f,
                                "studio one performance clip");
                    checkImport(p.markers.size() == 1 && p.markers[0].name == "Chorus"
                                    && std::abs(p.markers[0].beat - 4.0) < 0.001,
                                "studio one marker");
                }
            }

            // DAWproject .dawproject
            {
                const juce::String projectXml = R"XML(<?xml version="1.0" encoding="UTF-8"?>
<Project version="1.0">
  <Application name="Test DAW" version="1.0"/>
  <Transport><Tempo value="100"/><TimeSignature numerator="6" denominator="8"/></Transport>
  <Structure>
    <Track id="t1" name="Keys" color="#ff11aa55" contentType="notes">
      <Channel role="regular" solo="true">
        <Volume value="0.5" unit="linear"/>
        <Pan value="0.25" unit="normalized"/>
        <Mute value="true"/>
      </Channel>
    </Track>
    <Track id="t2" name="Audio" contentType="audio">
      <Channel role="regular">
        <Volume value="-6" unit="decibel"/>
        <Pan value="0.5" unit="normalized"/>
      </Channel>
    </Track>
  </Structure>
  <Arrangement>
    <Markers><Marker name="Start" time="0"/><Marker name="Verse" time="4"/></Markers>
    <Lanes timeUnit="beats">
      <Lanes track="t1">
        <Clips>
          <Clip name="Chords" time="2" duration="4" playStart="0" contentTimeUnit="beats">
            <Notes>
              <Note time="0" duration="1" key="60" vel="0.75"/>
              <Note time="1" duration="2" key="67" vel="0.5"/>
            </Notes>
          </Clip>
        </Clips>
      </Lanes>
      <Lanes track="t2">
        <Clips>
          <Clip name="Wave" time="0" duration="4" fadeInTime="0.5" fadeOutTime="0.25" fadeTimeUnit="seconds">
            <Clips><Clip time="0" duration="4"><Warps><Audio timeUnit="beats"><File path="media/kick.wav"/></Audio></Warps></Clip></Clips>
          </Clip>
        </Clips>
      </Lanes>
    </Lanes>
  </Arrangement>
</Project>)XML";
                const juce::String metadataXml = R"XML(<?xml version="1.0" encoding="UTF-8"?>
<MetaData>
  <Title>DP Song</Title>
  <Artist>DP Artist</Artist>
  <Album>DP Album</Album>
  <Year>2026</Year>
  <Genre>Electronic</Genre>
  <Comment>DP comment</Comment>
</MetaData>)XML";
                std::vector<std::pair<juce::String, Bytes>> entries;
                auto addEntry = [&](const char* name, const juce::String& text)
                {
                    Bytes b;
                    b.str(text);
                    entries.push_back({ juce::String(name), std::move(b) });
                };
                addEntry("project.xml", projectXml);
                addEntry("metadata.xml", metadataXml);
                entries.push_back({ "media/kick.wav", makeWav() });
                const auto f = importDir.getChildFile("tandem-import-dp.dawproject");
                writeZip(f, entries);
                tandem::Project p;
                juce::String e;
                const bool loadedDp = tandem::ProjectIO::load(p, f, e);
                checkImport(loadedDp, "dawproject loads");
                if (loadedDp)
                {
                    checkImport(std::abs(p.bpm.load() - 100.0) < 0.001
                                    && p.beatsPerBar.load() == 3 && p.name == "DP Song"
                                    && p.metadata.artist == "DP Artist"
                                    && p.metadata.album == "DP Album"
                                    && p.metadata.year == "2026"
                                    && p.metadata.genre == "Electronic"
                                    && p.metadata.notes.contains("DP comment"),
                                "dawproject tempo/meta");
                    checkImport(p.tracks.size() == 2 && p.tracks[0]->name == "Keys"
                                    && std::abs(p.tracks[0]->gain.load() - 0.5f) < 0.001f
                                    && std::abs(p.tracks[0]->pan.load() + 0.5f) < 0.001f
                                    && p.tracks[0]->mute.load() && p.tracks[0]->solo.load(),
                                "dawproject track/channel");
                    checkImport(p.tracks[0]->clips.size() == 1
                                    && p.tracks[0]->clips[0].name == "Chords"
                                    && std::abs(p.tracks[0]->clips[0].start - 2.0) < 0.001
                                    && p.tracks[0]->clips[0].notes.size() == 2
                                    && p.tracks[0]->clips[0].notes[0].pitch == 60
                                    && p.tracks[0]->clips[0].notes[1].pitch == 67
                                    && std::abs(p.tracks[0]->clips[0].notes[1].start - 1.0) < 0.001
                                    && std::abs(p.tracks[0]->clips[0].notes[0].velocity - 0.75f) < 0.001f,
                                "dawproject notes clip");
                    checkImport(p.tracks.size() == 2 && p.tracks[1]->name == "Audio"
                                    && std::abs(p.tracks[1]->gain.load() - 0.501187f) < 0.001f
                                    && p.tracks[1]->clips.size() == 1
                                    && p.tracks[1]->clips[0].name == "Wave"
                                    && std::abs(p.tracks[1]->clips[0].length - 4.0) < 0.001
                                    && std::abs(p.tracks[1]->clips[0].fadeIn - 0.5 * 100.0 / 60.0) < 0.001
                                    && p.tracks[1]->clips[0].audioFile.existsAsFile()
                                    && p.tracks[1]->clips[0].audioBuffer != nullptr,
                                "dawproject embedded audio clip");
                    checkImport(p.markers.size() == 2 && p.markers[1].name == "Verse"
                                    && std::abs(p.markers[1].beat - 4.0) < 0.001,
                                "dawproject markers");
                }
            }

            // Cubase .cpr
            {
                auto bomStr = [](Bytes& b, const juce::String& text)
                {
                    b.be32(static_cast<uint32_t>(text.length() + 4));
                    b.str(text);
                    b.u8(0);
                    b.u8(0xef);
                    b.u8(0xbb);
                    b.u8(0xbf);
                };
                auto rawBomStr = [](Bytes& b, const juce::String& text)
                {
                    b.be32(static_cast<uint32_t>(text.length() + 4));
                    b.str(text);
                    b.u8(0xef);
                    b.u8(0xbb);
                    b.u8(0xbf);
                };
                auto cprEvent = [&](Bytes& b, uint32_t posTicks, double lenFrames,
                                    const juce::String& display, float gain)
                {
                    b.be32(0x80000001u);
                    b.zeros(6);
                    b.bd(static_cast<double>(posTicks));
                    b.bd(lenFrames);
                    b.bd(0.0);
                    bomStr(b, display);
                    b.be32(0);
                    b.bf32(gain);
                };

                Bytes cpr;
                cpr.raw("RIFF");
                cpr.be32(0);
                cpr.raw("NUND");
                cpr.zeros(8);
                cpr.raw("MTempoTrackEvent");
                cpr.zeros(16);
                cpr.bf32(0.4f); // 150 BPM
                cpr.zeros(20);
                // Pool clip: magic, id, BOM name, then audio path record.
                cpr.u8(0x80);
                cpr.u8(0x00);
                cpr.u8(0x06);
                cpr.u8(0x36);
                cpr.be32(1);
                rawBomStr(cpr, "Kick");
                bomStr(cpr, "Audio/kick.wav");
                cpr.zeros(20);

                // Inline pool clip (PAudioClip) with a BOM audio path.
                cpr.raw("PAudioClip");
                cpr.u8(0);
                cpr.u8(0);
                cpr.u8(4);
                cpr.u32le(0);
                rawBomStr(cpr, "Pad");
                bomStr(cpr, "Audio/pad.wav");
                cpr.zeros(12);

                // Track 0 with two audio events.
                bomStr(cpr, "Drums");
                cpr.u32le(0);
                cpr.raw("\x00\x00\x02\x0b\x00\x00\x02\xf0", 8);
                cpr.be32(2);
                cprEvent(cpr, 0, 88200.0, "Kick", 0.8f);
                cprEvent(cpr, 960, 22050.0, "Snare", 1.0f);
                cpr.zeros(24);

                // Track 1 with one inline MAudioEvent definition.
                bomStr(cpr, "Synth");
                cpr.u32le(0);
                cpr.raw("\x00\x00\x02\x0b\x00\x00\x02\xf0", 8);
                cpr.be32(1);
                cpr.raw("\xff\xff\xff\xff\x00\x00\x00\x0cMAudioEvent\x00\x00\x05", 22);
                cpr.zeros(6);
                cpr.bd(480.0);
                cpr.bd(44100.0);
                cpr.bd(0.0);
                bomStr(cpr, "Pad");
                cpr.be32(0);
                cpr.bf32(0.5f);
                cpr.zeros(24);

                const auto f = importDir.getChildFile("tandem-import-cpr.cpr");
                writeBytes(f, cpr);
                const auto wav = importDir.getChildFile("Audio").getChildFile("kick.wav");
                writeBytes(wav, makeWav());
                tandem::Project p;
                juce::String e;
                const bool loadedCpr = tandem::ProjectIO::load(p, f, e);
                checkImport(loadedCpr, "cpr loads");
                if (loadedCpr)
                {
                    checkImport(std::abs(p.bpm.load() - 150.0) < 0.001 && p.tracks.size() == 2
                                    && p.tracks[0]->name == "Drums"
                                    && p.tracks[1]->name == "Synth",
                                "cpr tempo/tracks");
                    checkImport(p.tracks[0]->clips.size() == 2
                                    && p.tracks[0]->clips[0].name == "Kick"
                                    && std::abs(p.tracks[0]->clips[0].start) < 0.001
                                    && std::abs(p.tracks[0]->clips[0].length - 5.0) < 0.001
                                    && p.tracks[0]->clips[0].audioFile.existsAsFile()
                                    && p.tracks[0]->clips[0].audioBuffer != nullptr
                                    && p.tracks[0]->clips[1].name == "Snare"
                                    && std::abs(p.tracks[0]->clips[1].start - 2.0) < 0.001
                                    && std::abs(p.tracks[0]->clips[1].length - 1.25) < 0.001,
                                "cpr audio events");
                    checkImport(p.tracks.size() == 2 && p.tracks[1]->clips.size() == 1
                                    && p.tracks[1]->clips[0].name == "Pad"
                                    && std::abs(p.tracks[1]->clips[0].start - 1.0) < 0.001
                                    && std::abs(p.tracks[1]->clips[0].length - 2.5) < 0.001
                                    && std::abs(p.tracks[1]->clips[0].gain - 0.5f) < 0.001f
                                    && p.tracks[1]->clips[0].audioFile.getFileName() == "pad.wav",
                                "cpr inline event and clip");
                }
            }

            // Legacy Cakewalk .wrk
            {
                auto addChunk = [](Bytes& b, uint8_t id, const Bytes& payload)
                {
                    b.u8(id);
                    b.u32le(static_cast<uint32_t>(payload.d.size()));
                    b.d.insert(b.d.end(), payload.d.begin(), payload.d.end());
                };
                Bytes wrk;
                wrk.raw("CAKEWALK");
                wrk.u8(0);
                wrk.u8(0);
                wrk.u8(0);
                {
                    Bytes c;
                    c.u16le(480);
                    addChunk(wrk, 10, c);
                }
                {
                    Bytes c;
                    c.u16le(1);
                    c.u32le(0);
                    c.zeros(4);
                    c.u16le(140); // TEMPO chunk stores whole BPM with factor 100
                    c.zeros(8);
                    addChunk(wrk, 4, c);
                }
                {
                    Bytes c;
                    c.u16le(1);
                    c.zeros(4);
                    c.u16le(0);
                    c.u8(3);
                    c.u8(2);
                    addChunk(wrk, 5, c);
                }
                {
                    Bytes c;
                    const char* text = "WRK notes";
                    c.u16le(static_cast<uint16_t>(std::strlen(text)));
                    c.raw(text);
                    addChunk(wrk, 8, c);
                }
                {
                    Bytes c;
                    const char* name = "Drums";
                    c.u16le(0);
                    c.u8(static_cast<uint8_t>(std::strlen(name) + 1));
                    c.raw(name);
                    c.u8(0);
                    c.zeros(20);
                    addChunk(wrk, 36, c);
                }
                {
                    Bytes c;
                    const char* name = "Bass";
                    c.u16le(1);
                    c.u8(static_cast<uint8_t>(std::strlen(name)));
                    c.raw(name);
                    addChunk(wrk, 24, c);
                }
                {
                    Bytes c;
                    c.u16le(0);
                    c.u16le(2);
                    c.u24le(0);
                    c.u8(0x90);
                    c.u8(60);
                    c.u8(100);
                    c.u16le(480);
                    c.u24le(480);
                    c.u8(0x90);
                    c.u8(64);
                    c.u8(80);
                    c.u16le(240);
                    addChunk(wrk, 2, c);
                }
                {
                    Bytes c;
                    c.u32le(1);
                    c.u8(0);
                    c.u8(0);
                    c.u24le(960);
                    c.zeros(5);
                    const char* name = "Intro";
                    c.u8(static_cast<uint8_t>(std::strlen(name)));
                    c.raw(name);
                    addChunk(wrk, 21, c);
                }
                wrk.u8(255);
                const auto f = importDir.getChildFile("tandem-import.wrk");
                writeBytes(f, wrk);
                tandem::Project p;
                juce::String e;
                const bool loadedWrk = tandem::ProjectIO::load(p, f, e);
                checkImport(loadedWrk, "wrk loads");
                if (loadedWrk)
                {
                    checkImport(std::abs(p.bpm.load() - 140.0) < 0.001
                                    && p.beatsPerBar.load() == 3 && p.tracks.size() == 2
                                    && p.metadata.notes == "WRK notes",
                                "wrk tempo/meter/notes");
                    checkImport(p.tracks[0]->name == "Drums"
                                    && p.tracks[0]->clips.size() == 1
                                    && p.tracks[0]->clips[0].notes.size() == 2
                                    && std::abs(p.tracks[0]->clips[0].notes[1].start - 1.0) < 0.001
                                    && std::abs(p.tracks[0]->clips[0].notes[1].length - 0.5) < 0.001
                                    && p.tracks[1]->name == "Bass",
                                "wrk notes/tracks");
                    checkImport(p.markers.size() == 1 && p.markers[0].name == "Intro"
                                    && std::abs(p.markers[0].beat - 2.0) < 0.001,
                                "wrk marker");
                }
            }

            // Cakewalk Sonar .cwp
            {
                auto addChunk = [](Bytes& out, uint32_t id, const Bytes& payload)
                {
                    out.u32le(static_cast<uint32_t>(12 + payload.d.size()));
                    out.u32le(0);
                    out.u32le(id);
                    out.d.insert(out.d.end(), payload.d.begin(), payload.d.end());
                };
                auto addCString = [](Bytes& out, const char* text)
                {
                    const uint32_t length = static_cast<uint32_t>(std::strlen(text) + 1);
                    out.u32le(length);
                    out.raw(text, length);
                };
                auto addNoteEvent = [](Bytes& out, uint32_t tick, uint8_t pitch, uint8_t velocity,
                                       uint32_t duration)
                {
                    out.u32le(tick);
                    out.u16le(0xffff);
                    out.u8(0x90);
                    out.u8(pitch);
                    out.u8(velocity);
                    out.u32le(duration);
                    out.zeros(4);
                };
                auto addLyricEvent = [](Bytes& out, uint32_t tick, const char* text)
                {
                    out.u32le(tick);
                    out.u16le(0xffff);
                    out.u8(0x02);
                    const uint32_t length = static_cast<uint32_t>(std::strlen(text) + 1);
                    out.u32le(length);
                    out.raw(text, length);
                    out.zeros(2);
                };
                auto addEventArrayHeader = [](Bytes& out, uint32_t count, bool standardMarker)
                {
                    out.u8(0x01);

                    if (standardMarker)
                    {
                        out.u32le(0xffffffffu);
                    }
                    else
                    {
                        out.u8(0x12);
                        out.u8(0x34);
                        out.u8(0x56);
                        out.u8(0x78);
                    }

                    out.u32le(count);
                    out.zeros(2);
                };
                auto addClip = [&](Bytes& trackPayload, int32_t startTick, int32_t slipTick,
                                   int32_t lengthTicks, bool inclusive, bool standardMarker,
                                   const Bytes& events, uint32_t eventCount)
                {
                    Bytes clip;
                    clip.zeros(10);
                    clip.u32le(static_cast<uint32_t>(startTick));
                    clip.zeros(8);
                    clip.u32le(static_cast<uint32_t>(slipTick));
                    clip.zeros(6);
                    clip.u16le(inclusive ? 1 : 0);
                    clip.u32le(static_cast<uint32_t>(lengthTicks));
                    clip.zeros(10);
                    addEventArrayHeader(clip, eventCount, standardMarker);
                    clip.d.insert(clip.d.end(), events.d.begin(), events.d.end());
                    addChunk(trackPayload, 0x10100000u, clip);
                };
                auto addTrackName = [&](Bytes& trackPayload, const char* name)
                {
                    Bytes group;
                    addChunk(trackPayload, 0x100b0005u, group);
                    addCString(trackPayload, name);
                };
                auto addTrackProps = [&](Bytes& trackPayload, int32_t port, int32_t channel,
                                         const char* audioPath)
                {
                    Bytes props;
                    props.u32le(static_cast<uint32_t>(port));
                    props.u32le(static_cast<uint32_t>(channel));
                    props.zeros(64);

                    if (audioPath != nullptr)
                    {
                        const size_t length = std::strlen(audioPath) + 1;
                        props.raw(audioPath, length);
                    }

                    addChunk(trackPayload, 0x100b0000u, props);
                };
                Bytes cwp;
                cwp.zeros(24);
                cwp.raw("Cakewalk_SONAR\x1a", 15);
                cwp.zeros(64);
                cwp.u32le(960);
                cwp.zeros(20);
                addCString(cwp, "CWP Song");
                addCString(cwp, "CWP Subtitle");
                addCString(cwp, "CWP Instructions");
                addCString(cwp, "CWP Artist");
                addCString(cwp, "CWP Copyright");
                addCString(cwp, "cwp,sonar");
                addCString(cwp, "CWP project notes");
                const size_t infoEnd = cwp.d.size();

                {
                    Bytes tempo;
                    tempo.u32le(2);
                    tempo.u32le(13200);
                    tempo.u32le(0);
                    tempo.u32le(12000);
                    tempo.u32le(960);
                    addChunk(cwp, 0x10120002u, tempo);
                }

                {
                    Bytes meter;
                    meter.u32le(2);
                    meter.u32le(5);
                    meter.u8(6);
                    meter.u8(2);
                    meter.u8(0);
                    meter.u32le(1);
                    meter.u8(3);
                    meter.u8(2);
                    meter.u8(0);
                    addChunk(cwp, 0x100d0000u, meter);
                }

                {
                    Bytes trackPayload;
                    addTrackProps(trackPayload, 0, 0, "C:\\Audio\\kick.wav");
                    addTrackName(trackPayload, "Drums");
                    Bytes events;
                    addNoteEvent(events, 0, 60, 100, 480);
                    addNoteEvent(events, 960, 64, 80, 240);
                    addLyricEvent(events, 480, "Hello");
                    addClip(trackPayload, 480, 0, 1920, false, true, events, 3);
                    addChunk(cwp, 0x10030000u, trackPayload);
                    cwp.zeros(4);
                }

                const size_t secondTrackStart = cwp.d.size();

                {
                    Bytes trackPayload;
                    addTrackProps(trackPayload, 0, 1, nullptr);
                    addTrackName(trackPayload, "Caf\xe9");

                    {
                        Bytes events;
                        addNoteEvent(events, 0, 67, 90, 480);
                        addNoteEvent(events, 960, 69, 90, 480);
                        addClip(trackPayload, 0, 0, 960, false, true, events, 2);
                    }

                    {
                        Bytes events;
                        addNoteEvent(events, 0, 70, 70, 240);
                        addNoteEvent(events, 480, 71, 70, 240);
                        addNoteEvent(events, 1440, 72, 70, 240);
                        addClip(trackPayload, 1920, 480, 960, true, false, events, 3);
                    }

                    {
                        Bytes events;
                        addNoteEvent(events, 240, 74, 80, 240);
                        addClip(trackPayload, 2880, 240, 480, false, true, events, 1);
                    }

                    addChunk(cwp, 0x10030000u, trackPayload);
                    cwp.zeros(4);
                }

                const auto f = importDir.getChildFile("tandem-import.cwp");
                writeBytes(f, cwp);
                tandem::Project p;
                juce::String e;
                const bool loadedCwp = tandem::ProjectIO::load(p, f, e);
                checkImport(loadedCwp, "cwp loads");
                if (loadedCwp)
                {
                    checkImport(p.name == "CWP Song" && p.metadata.artist == "CWP Artist"
                                    && p.metadata.copyright == "CWP Copyright"
                                    && p.metadata.notes.contains("CWP project notes")
                                    && p.metadata.notes.contains("Cakewalk Sonar (.cwp)"),
                                "cwp info");
                    checkImport(std::abs(p.bpm.load() - 132.0) < 0.001
                                    && p.beatsPerBar.load() == 3,
                                "cwp tempo/meter");
                    checkImport(p.tracks.size() == 2 && p.tracks[0]->name == "Drums"
                                    && p.tracks[1]->name == juce::String::fromUTF8("Caf\xc3\xa9")
                                    && p.tracks[0]->instrument == "Cakewalk Sonar",
                                "cwp tracks");
                    if (p.tracks.size() == 2)
                    {
                        checkImport(p.tracks[0]->clips.size() == 1
                                        && p.tracks[0]->clips[0].notes.size() == 2
                                        && std::abs(p.tracks[0]->clips[0].start - 0.5) < 0.001
                                        && std::abs(p.tracks[0]->clips[0].length - 2.0) < 0.001
                                        && p.tracks[0]->clips[0].notes[0].pitch == 60
                                        && std::abs(p.tracks[0]->clips[0].notes[0].velocity - 100.0f / 127.0f)
                                               < 0.001f
                                        && std::abs(p.tracks[0]->clips[0].notes[0].start) < 0.001
                                        && std::abs(p.tracks[0]->clips[0].notes[0].length - 0.5) < 0.001
                                        && p.tracks[0]->clips[0].notes[1].pitch == 64
                                        && std::abs(p.tracks[0]->clips[0].notes[1].start - 1.0) < 0.001
                                        && std::abs(p.tracks[0]->clips[0].notes[1].length - 0.25) < 0.001,
                                    "cwp clip notes");
                        checkImport(p.tracks[1]->clips.size() == 3
                                        && std::abs(p.tracks[1]->clips[0].start) < 0.001
                                        && p.tracks[1]->clips[0].notes.size() == 1
                                        && p.tracks[1]->clips[0].notes[0].pitch == 67
                                        && std::abs(p.tracks[1]->clips[1].start - 2.5) < 0.001
                                        && p.tracks[1]->clips[1].notes.size() == 2
                                        && p.tracks[1]->clips[1].notes[0].pitch == 71
                                        && std::abs(p.tracks[1]->clips[1].notes[0].start) < 0.001
                                        && p.tracks[1]->clips[1].notes[1].pitch == 72
                                        && std::abs(p.tracks[1]->clips[1].notes[1].start - 1.0) < 0.001
                                        && std::abs(p.tracks[1]->clips[1].length - 1.25) < 0.001
                                        && std::abs(p.tracks[1]->clips[2].start - 3.25) < 0.001
                                        && std::abs(p.tracks[1]->clips[2].length - 0.5) < 0.001
                                        && p.tracks[1]->clips[2].notes.size() == 1
                                        && p.tracks[1]->clips[2].notes[0].pitch == 74
                                        && std::abs(p.tracks[1]->clips[2].notes[0].start) < 0.001,
                                    "cwp clip trim and positions");
                    }
                    checkImport(p.metadata.lyrics == "Hello"
                                    && p.metadata.notes.contains("C:\\Audio\\kick.wav"),
                                "cwp lyrics and audio references");
                }

                {
                    Bytes oldCwp;
                    oldCwp.zeros(24);
                    oldCwp.raw("Cakewalk SONAR\x1a", 15);
                    oldCwp.zeros(64);
                    Bytes oldTempo;
                    oldTempo.zeros(24);
                    oldTempo.u32le(1);
                    oldTempo.u32le(9600);
                    oldTempo.u32le(0);
                    addChunk(oldCwp, 0x10120000u, oldTempo);
                    const auto oldFile = importDir.getChildFile("tandem-import-old.cwp");
                    writeBytes(oldFile, oldCwp);
                    tandem::Project oldProject;
                    juce::String oldError;
                    const bool oldLoaded = tandem::ProjectIO::load(oldProject, oldFile, oldError);
                    checkImport(oldLoaded && std::abs(oldProject.bpm.load() - 96.0) < 0.001,
                                "cwp old tempo map");
                }

                auto checkCwpTruncation = [&](size_t length, const char* label)
                {
                    Bytes truncatedCwp;
                    truncatedCwp.d.assign(cwp.d.begin(),
                                          cwp.d.begin() + static_cast<std::ptrdiff_t>(length));
                    const auto truncatedFile = importDir.getChildFile(
                        "tandem-import-truncated-" + juce::String(static_cast<int>(length))
                        + ".cwp");
                    writeBytes(truncatedFile, truncatedCwp);
                    tandem::Project badProject;
                    badProject.name = "Keep CWP";
                    juce::String badError;
                    const bool badLoaded = tandem::ProjectIO::load(badProject, truncatedFile, badError);
                    checkImport(!badLoaded && badProject.name == "Keep CWP"
                                    && badError.contains("damaged"),
                                label);
                };
                checkCwpTruncation(80, "cwp header truncated rejected");
                checkCwpTruncation(infoEnd, "cwp info-only truncated rejected");
                checkCwpTruncation(secondTrackStart + (cwp.d.size() - secondTrackStart) / 2,
                                   "cwp mid-track truncated rejected");
            }

            // Cakewalk Next .cnp
            {
                Bytes cnp;
                cnp.zeros(32);
                cnp.d[8] = 'u';
                cnp.d[9] = 'c';
                cnp.d[10] = 'o';
                cnp.d[11] = 'd';
                auto addStr = [&](const juce::String& text)
                {
                    cnp.u32le(static_cast<uint32_t>(text.length() + 1));
                    cnp.str(text);
                    cnp.u8(0);
                };
                addStr("NextSong");
                addStr("C:\\Projects\\NextSong.cnp");
                addStr("ff112233");
                addStr("Track: Drums");
                addStr("Track: Bass");
                addStr("C:\\Audio\\kick.wav");
                addStr("12345678-1234-1234-1234-1234567890ab");
                const auto f = importDir.getChildFile("tandem-import.cnp");
                writeBytes(f, cnp);
                tandem::Project p;
                juce::String e;
                const bool loadedCnp = tandem::ProjectIO::load(p, f, e);
                checkImport(loadedCnp, "cnp loads");
                if (loadedCnp)
                {
                    checkImport(p.name == "NextSong" && p.tracks.size() == 2
                                    && p.tracks[0]->name == "Drums" && p.tracks[1]->name == "Bass"
                                    && p.tracks[0]->colour.getRed() == 0x11
                                    && p.tracks[0]->colour.getGreen() == 0x22
                                    && p.tracks[0]->colour.getBlue() == 0x33
                                    && p.metadata.notes.contains("Cakewalk Next (.cnp)")
                                    && p.metadata.notes.contains("kick.wav"),
                                "cnp partial import");
                }
            }

            // Malformed files must fail cleanly.
            const std::pair<const char*, const char*> badFiles[] = {
                { "bad.rpp", "not a reaper project" }, { "bad.flp", "not an flp" },
                { "bad.cpr", "not a cubase project" }, { "bad.song", "not a zip" },
                { "bad.cwp", "not a sonar project" }, { "bad.wrk", "not a wrk" },
                { "bad.cnp", "not a next project" }, { "bad.dawproject", "not a zip" }
            };
            for (const auto& bad : badFiles)
            {
                const auto f = importDir.getChildFile(bad.first);
                writeText(f, bad.second);
                tandem::Project p;
                p.name = "Keep Me";
                const auto trackCount = p.tracks.size();
                juce::String e;
                checkImport(!tandem::ProjectIO::load(p, f, e) && e.isNotEmpty()
                                && p.name == "Keep Me" && p.tracks.size() == trackCount,
                            (juce::String("malformed ") + bad.first + " rejected").toRawUTF8());
            }

            importDir.deleteRecursively();
            tandem::ProjectIO::recordingsFolder()
                .getChildFile("Imported")
                .getChildFile("tandem-import-dp")
                .deleteRecursively();
        }

        std::cout << "project metadata: " << (ok ? "ok" : "mismatch") << ", musicbrainz: "
                  << (musicBrainzOk ? "ok" : "failed") << ", panel flow: "
                  << (panelFlowOk ? "ok" : "failed") << ", imports: "
                  << (importOk ? "ok" : "failed") << std::endl;

        file.deleteFile();
        return ok && musicBrainzOk && panelFlowOk && importOk ? 0 : 1;
    }

    static int runSelfTest()
    {
        tandem::Project project;
        tandem::AudioEngine engine(project);

        constexpr int blockSize = 512;
        constexpr double seconds = 4.0;
        const int blocks = static_cast<int>(44100.0 * seconds / blockSize);

        engine.seek(0.0);
        engine.play(0.0);

        juce::AudioBuffer<float> buffer(2, blockSize);
        float peak = 0.0f;

        for (int block = 0; block < blocks; ++block)
        {
            buffer.clear();
            float* channels[2] = { buffer.getWritePointer(0), buffer.getWritePointer(1) };
            engine.audioDeviceIOCallbackWithContext(nullptr, 0, channels, 2, blockSize, {});
            peak = juce::jmax(peak, buffer.getMagnitude(0, blockSize));
        }

        std::cout << "engine peak: " << peak << std::endl;

        tandem::ModDevice lfo;
        lfo.name = "Test LFO";
        lfo.type = tandem::ModDeviceType::lfo;
        lfo.rate = 2.0f;
        lfo.depth = 1.0f;
        project.tracks[0]->modRack.devices.push_back(lfo);
        project.tracks[0]->modRack.routes.push_back({ 0, tandem::ModTarget::volume, -0.9f });

        engine.seek(0.0);
        engine.play(0.0);
        float modulatedPeak = 0.0f;

        for (int block = 0; block < blocks; ++block)
        {
            buffer.clear();
            float* channels[2] = { buffer.getWritePointer(0), buffer.getWritePointer(1) };
            engine.audioDeviceIOCallbackWithContext(nullptr, 0, channels, 2, blockSize, {});
            modulatedPeak = juce::jmax(modulatedPeak, buffer.getMagnitude(0, blockSize));
        }

        std::cout << "modulated peak: " << modulatedPeak << std::endl;
        std::cout << "position after " << seconds << " s: " << engine.position() << " beats"
                  << std::endl;

        return peak > 0.01f && std::abs(modulatedPeak - peak) > 0.001f
                       && engine.position() > 1.0
                   ? 0
                   : 1;
    }

    std::unique_ptr<MainWindow> mainWindow;
};

START_JUCE_APPLICATION(TandemApplication)
