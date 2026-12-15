#include <JuceHeader.h>
#include "MainComponent.h"
#include "PreferencesComponent.h"
#include "ProjectIO.h"
#include "Theme.h"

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

        tandem::ModDevice lfo;
        lfo.name = "Test LFO";
        lfo.type = tandem::ModDeviceType::lfo;
        lfo.rate = 0.5f;
        lfo.depth = 0.8f;
        lfo.shape = "triangle";
        project.tracks[0]->modRack.devices.push_back(lfo);
        project.tracks[0]->modRack.routes.push_back({ 0, tandem::ModTarget::pan, -0.4f });
        project.tracks[0]->modRack.bypass = true;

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
                        && loaded.tracks[0]->modRack.bypass;

        std::cout << "tracks: " << loaded.tracks.size() << ", markers: " << loaded.markers.size()
                  << ", bpm: " << loaded.bpm.load() << " -> " << (ok ? "ok" : "mismatch")
                  << std::endl;

        file.deleteFile();
        return ok ? 0 : 1;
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
