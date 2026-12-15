#include <JuceHeader.h>
#include <atomic>
#include "MainComponent.h"
#include "PreferencesComponent.h"
#include "ProjectIO.h"
#include "MusicBrainzClient.h"
#include "Theme.h"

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

        std::cout << "project metadata: " << (ok ? "ok" : "mismatch") << ", musicbrainz: "
                  << (musicBrainzOk ? "ok" : "failed") << ", panel flow: "
                  << (panelFlowOk ? "ok" : "failed") << std::endl;

        file.deleteFile();
        return ok && musicBrainzOk && panelFlowOk ? 0 : 1;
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
