#include "MainComponent.h"
#include "MusicBrainzClient.h"
#include "UiKit.h"

#include <algorithm>
#include <atomic>
#include <thread>

namespace tandem
{
namespace
{
constexpr int fieldCount = 7;
constexpr int resultRowHeight = 42;

juce::String elapsedText(double seconds)
{
    const int total = juce::jmax(0, juce::roundToInt(seconds));
    const int minutes = total / 60;
    const int remainder = total % 60;
    return juce::String(minutes) + ":" + juce::String(remainder).paddedLeft('0', 2);
}
} // namespace

struct ProjectDataPanel::Impl
{
    struct Layout
    {
        juce::Rectangle<int> header;
        juce::Rectangle<int> infoCard, notesCard, matchCard;
        juce::Rectangle<int> infoHeader, notesHeader, matchHeader;
        juce::Rectangle<int> fieldLabels[fieldCount];
        juce::Rectangle<int> fieldEditors[fieldCount];
        juce::Rectangle<int> statsArea;
        juce::Rectangle<int> notesTab, lyricsTab;
        juce::Rectangle<int> notesEditor;
        juce::Rectangle<int> songButton, albumButton;
        juce::Rectangle<int> searchEditor, searchButton;
        juce::Rectangle<int> resultsArea;
        juce::Rectangle<int> detailArea;
        juce::Rectangle<int> useButton, openButton;
        juce::Rectangle<int> statusArea;
        juce::Rectangle<int> notesFooter;
    };

    ProjectDataPanel& owner;
    Project& project;
    MusicBrainzClient client;

    juce::TextEditor titleEditor, artistEditor, albumEditor, genreEditor, yearEditor,
        keyEditor, copyrightEditor;
    juce::TextEditor searchEditor, notesEditor, lyricsEditor;
    juce::TextButton searchButton, songButton, albumButton, useButton, openButton,
        notesTabButton, lyricsTabButton;

    std::vector<juce::TextEditor*> metadataEditors;
    std::thread worker;
    std::atomic<bool> cancelRequested { false };
    juce::Array<MusicBrainzResult> results;
    juce::String entity { "recording" };
    juce::String status { "Search MusicBrainz for a song or album." };
    bool statusIsError = false;
    bool busy = false;
    bool syncing = false;
    bool editSessionActive = false;
    bool showLyrics = false;
    bool queryEdited = false;
    int selectedResult = -1;
    int resultScroll = 0;

    Impl(ProjectDataPanel& ownerToUse, Project& projectToUse,
         MusicBrainzClient::Fetcher fetcher)
        : owner(ownerToUse), project(projectToUse), client(std::move(fetcher))
    {
        metadataEditors = { &titleEditor, &artistEditor, &albumEditor, &genreEditor,
                            &yearEditor, &keyEditor, &copyrightEditor };
        static const char* editorIds[fieldCount] = { "projectData.title",
                                                     "projectData.artist",
                                                     "projectData.album",
                                                     "projectData.genre",
                                                     "projectData.year",
                                                     "projectData.key",
                                                     "projectData.copyright" };

        for (int index = 0; index < fieldCount; ++index)
        {
            auto* editor = metadataEditors[static_cast<size_t>(index)];
            configureEditor(*editor, false);
            editor->setComponentID(editorIds[index]);
            owner.addAndMakeVisible(*editor);
        }

        configureEditor(notesEditor, true);
        configureEditor(lyricsEditor, true);
        notesEditor.setTextToShowWhenEmpty(
            "Write project notes: session setup, arrangement ideas, credits, reminders...",
            Colour::dim);
        lyricsEditor.setTextToShowWhenEmpty("Write lyrics for this song...", Colour::dim);
        notesEditor.setMultiLine(true, true);
        notesEditor.setReturnKeyStartsNewLine(true);
        notesEditor.setScrollbarsShown(true);
        notesEditor.setScrollBarThickness(7);
        lyricsEditor.setMultiLine(true, true);
        lyricsEditor.setReturnKeyStartsNewLine(true);
        lyricsEditor.setScrollbarsShown(true);
        lyricsEditor.setScrollBarThickness(7);
        notesEditor.setComponentID("projectData.notesEditor");
        lyricsEditor.setComponentID("projectData.lyricsEditor");
        owner.addAndMakeVisible(notesEditor);
        owner.addChildComponent(lyricsEditor);

        configureEditor(searchEditor, false);
        searchEditor.setComponentID("projectData.searchEditor");
        searchEditor.setTextToShowWhenEmpty("Song, artist, or album", Colour::dim);
        searchEditor.onTextChange = [this]
        {
            if (!syncing)
                queryEdited = true;
        };
        searchEditor.onReturnKey = [this] { startSearch(); };
        owner.addAndMakeVisible(searchEditor);

        configureButton(searchButton, "SEARCH");
        searchButton.setComponentID("projectData.searchButton");
        searchButton.onClick = [this] { startSearch(); };
        configureButton(songButton, "SONG");
        songButton.setComponentID("projectData.songButton");
        songButton.setClickingTogglesState(false);
        songButton.onClick = [this] { setEntity("recording"); };
        configureButton(albumButton, "ALBUM");
        albumButton.setComponentID("projectData.albumButton");
        albumButton.setClickingTogglesState(false);
        albumButton.onClick = [this] { setEntity("release"); };
        configureButton(useButton, "USE MATCH");
        useButton.setComponentID("projectData.useButton");
        useButton.onClick = [this] { applySelectedMatch(); };
        configureButton(openButton, "OPEN");
        openButton.setComponentID("projectData.openButton");
        openButton.onClick = [this] { openSelectedMatch(); };
        configureButton(notesTabButton, "NOTES");
        notesTabButton.setComponentID("projectData.notesTab");
        notesTabButton.setClickingTogglesState(false);
        notesTabButton.onClick = [this] { setShowLyrics(false); };
        configureButton(lyricsTabButton, "LYRICS");
        lyricsTabButton.setComponentID("projectData.lyricsTab");
        lyricsTabButton.setClickingTogglesState(false);
        lyricsTabButton.onClick = [this] { setShowLyrics(true); };

        titleEditor.setTextToShowWhenEmpty("Untitled song", Colour::dim);
        artistEditor.setTextToShowWhenEmpty("Artist", Colour::dim);
        albumEditor.setTextToShowWhenEmpty("Album or release", Colour::dim);
        genreEditor.setTextToShowWhenEmpty("Genre", Colour::dim);
        yearEditor.setTextToShowWhenEmpty("Year", Colour::dim);
        keyEditor.setTextToShowWhenEmpty("Key, for example D minor", Colour::dim);
        copyrightEditor.setTextToShowWhenEmpty("Copyright or label", Colour::dim);

        bindMetadataEditor(titleEditor, [this](const juce::String& text)
        {
            project.name = text;
            updateAutoQuery(false);
        });
        bindMetadataEditor(artistEditor, [this](const juce::String& text)
        {
            project.metadata.artist = text;
            updateAutoQuery(false);
        });
        bindMetadataEditor(albumEditor, [this](const juce::String& text)
        {
            project.metadata.album = text;
        });
        bindMetadataEditor(genreEditor, [this](const juce::String& text)
        {
            project.metadata.genre = text;
        });
        bindMetadataEditor(yearEditor, [this](const juce::String& text)
        {
            project.metadata.year = text;
        });
        bindMetadataEditor(keyEditor, [this](const juce::String& text)
        {
            project.metadata.musicalKey = text;
        });
        bindMetadataEditor(copyrightEditor, [this](const juce::String& text)
        {
            project.metadata.copyright = text;
        });

        notesEditor.onTextChange = [this]
        {
            if (syncing)
                return;

            beginEdit();
            project.metadata.notes = notesEditor.getText();
            notifyChanged();
        };
        lyricsEditor.onTextChange = [this]
        {
            if (syncing)
                return;

            beginEdit();
            project.metadata.lyrics = lyricsEditor.getText();
            notifyChanged();
        };
        notesEditor.onFocusLost = [this] { editSessionActive = false; };
        lyricsEditor.onFocusLost = [this] { editSessionActive = false; };

        setEntity("recording", false);
        syncFromProject(true);
        updateButtons();
    }

    ~Impl()
    {
        cancelRequested.store(true);

        if (worker.joinable())
            worker.join();
    }

    void configureEditor(juce::TextEditor& editor, bool multiLine)
    {
        editor.setMultiLine(multiLine, multiLine);
        editor.setFont(ui::sans(11.5f));
        editor.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff0d1217));
        editor.setColour(juce::TextEditor::outlineColourId, Colour::line);
        editor.setColour(juce::TextEditor::focusedOutlineColourId, Colour::accent.withAlpha(0.65f));
    }

    void configureButton(juce::TextButton& button, const juce::String& text)
    {
        button.setButtonText(text);
        owner.addAndMakeVisible(button);
    }

    void bindMetadataEditor(juce::TextEditor& editor,
                            std::function<void(const juce::String&)> apply)
    {
        editor.onTextChange = [this, &editor, apply]
        {
            if (syncing)
                return;

            beginEdit();
            apply(editor.getText());
            notifyChanged();
        };
        editor.onFocusLost = [this] { editSessionActive = false; };
    }

    void beginEdit()
    {
        if (!editSessionActive)
        {
            editSessionActive = true;

            if (owner.onBeforeEdit)
                owner.onBeforeEdit();
        }
    }

    void notifyChanged()
    {
        if (owner.onChanged)
            owner.onChanged();
    }

    Layout computeLayout() const
    {
        Layout layout;
        auto bounds = owner.getLocalBounds().reduced(12, 9);
        layout.header = bounds.removeFromTop(33);
        bounds.removeFromTop(5);

        const int gap = 10;
        const int totalWidth = bounds.getWidth();
        const int infoWidth = juce::jmax(285, totalWidth * 36 / 100);
        const int notesWidth = juce::jmax(255, totalWidth * 29 / 100);
        const int matchWidth = juce::jmax(260, totalWidth - infoWidth - notesWidth - gap * 2);
        const int usedWidth = infoWidth + notesWidth + matchWidth + gap * 2;
        const int extra = juce::jmax(0, totalWidth - usedWidth);

        layout.infoCard = { bounds.getX(), bounds.getY(), infoWidth + extra / 3,
                            bounds.getHeight() };
        layout.notesCard = { layout.infoCard.getRight() + gap, bounds.getY(),
                             notesWidth + extra / 3, bounds.getHeight() };
        layout.matchCard = { layout.notesCard.getRight() + gap, bounds.getY(),
                             matchWidth + extra / 3, bounds.getHeight() };

        {
            auto inner = layout.infoCard.reduced(12, 10);
            layout.infoHeader = inner.removeFromTop(20);
            inner.removeFromTop(6);
            layout.statsArea = inner.removeFromBottom(44);
            inner.removeFromBottom(8);
            const int rowHeight = juce::jmax(22, inner.getHeight() / fieldCount);
            const int labelWidth = juce::jlimit(58, 82, inner.getWidth() / 4);

            for (int index = 0; index < fieldCount; ++index)
            {
                auto row = inner.removeFromTop(rowHeight);
                layout.fieldLabels[index] = row.removeFromLeft(labelWidth);
                layout.fieldEditors[index] =
                    row.withTrimmedLeft(4).withTrimmedTop(2).withTrimmedBottom(2);
            }
        }

        {
            auto inner = layout.notesCard.reduced(12, 10);
            layout.notesHeader = inner.removeFromTop(20);
            layout.lyricsTab = { layout.notesHeader.getRight() - 52, layout.notesHeader.getY(),
                                 52, 20 };
            layout.notesTab = { layout.lyricsTab.getX() - 56, layout.notesHeader.getY(), 52,
                                20 };
            layout.notesHeader = layout.notesHeader.withTrimmedRight(114);
            inner.removeFromTop(7);
            layout.notesFooter = inner.removeFromBottom(15);
            inner.removeFromBottom(3);
            layout.notesEditor = inner;
        }

        {
            auto inner = layout.matchCard.reduced(12, 10);
            layout.matchHeader = inner.removeFromTop(20);
            layout.albumButton = { layout.matchHeader.getRight() - 50, layout.matchHeader.getY(),
                                   50, 20 };
            layout.songButton = { layout.albumButton.getX() - 54, layout.matchHeader.getY(), 50,
                                  20 };
            layout.matchHeader = layout.matchHeader.withTrimmedRight(110);
            inner.removeFromTop(6);
            auto searchRow = inner.removeFromTop(24);
            layout.searchButton = searchRow.removeFromRight(68);
            searchRow.removeFromRight(6);
            layout.searchEditor = searchRow;
            inner.removeFromTop(6);
            layout.statusArea = inner.removeFromBottom(14);
            inner.removeFromBottom(4);
            auto buttonRow = inner.removeFromBottom(24);
            layout.useButton = { buttonRow.getX(), buttonRow.getY(), 96, 24 };
            layout.openButton = { layout.useButton.getRight() + 6, buttonRow.getY(), 76, 24 };
            inner.removeFromBottom(4);
            layout.detailArea = inner.removeFromBottom(34);
            inner.removeFromBottom(4);
            layout.resultsArea = inner;
        }

        return layout;
    }

    void updateBounds()
    {
        const auto layout = computeLayout();
        titleEditor.setBounds(layout.fieldEditors[0]);
        artistEditor.setBounds(layout.fieldEditors[1]);
        albumEditor.setBounds(layout.fieldEditors[2]);
        genreEditor.setBounds(layout.fieldEditors[3]);
        yearEditor.setBounds(layout.fieldEditors[4]);
        keyEditor.setBounds(layout.fieldEditors[5]);
        copyrightEditor.setBounds(layout.fieldEditors[6]);

        notesTabButton.setBounds(layout.notesTab);
        lyricsTabButton.setBounds(layout.lyricsTab);
        notesEditor.setBounds(layout.notesEditor);
        lyricsEditor.setBounds(layout.notesEditor);

        songButton.setBounds(layout.songButton);
        albumButton.setBounds(layout.albumButton);
        searchEditor.setBounds(layout.searchEditor);
        searchButton.setBounds(layout.searchButton);
        useButton.setBounds(layout.useButton);
        openButton.setBounds(layout.openButton);
    }

    void setShowLyrics(bool lyrics)
    {
        showLyrics = lyrics;
        notesEditor.setVisible(!showLyrics);
        lyricsEditor.setVisible(showLyrics);
        notesTabButton.setToggleState(!showLyrics, juce::dontSendNotification);
        lyricsTabButton.setToggleState(showLyrics, juce::dontSendNotification);
        editSessionActive = false;
        owner.repaint();
    }

    void setEntity(const juce::String& newEntity, bool clearResults = true)
    {
        entity = newEntity.equalsIgnoreCase("release") ? "release" : "recording";
        songButton.setToggleState(entity == "recording", juce::dontSendNotification);
        albumButton.setToggleState(entity == "release", juce::dontSendNotification);

        if (clearResults)
        {
            results.clear();
            selectedResult = -1;
            resultScroll = 0;
            status = entity == "recording" ? "Search MusicBrainz for a song or recording."
                                           : "Search MusicBrainz for an album or release.";
            statusIsError = false;
            updateButtons();
        }

        owner.repaint();
    }

    juce::String autoQueryText() const
    {
        auto query = project.name.trim();

        if (project.metadata.artist.trim().isNotEmpty())
            query += " " + project.metadata.artist.trim();

        return query;
    }

    void syncMetadataEditorsFromProject(bool includeNotes)
    {
        titleEditor.setText(project.name, false);
        artistEditor.setText(project.metadata.artist, false);
        albumEditor.setText(project.metadata.album, false);
        genreEditor.setText(project.metadata.genre, false);
        yearEditor.setText(project.metadata.year, false);
        keyEditor.setText(project.metadata.musicalKey, false);
        copyrightEditor.setText(project.metadata.copyright, false);

        if (includeNotes)
        {
            notesEditor.setText(project.metadata.notes, false);
            lyricsEditor.setText(project.metadata.lyrics, false);
        }
    }

    void updateAutoQuery(bool force)
    {
        if (!force && queryEdited)
            return;

        const bool wasSyncing = syncing;
        syncing = true;
        searchEditor.setText(autoQueryText(), false);
        syncing = wasSyncing;
        queryEdited = false;
    }

    void syncFromProject(bool updateQuery = false)
    {
        syncing = true;
        syncMetadataEditorsFromProject(true);

        if (updateQuery || (!queryEdited && !searchEditor.hasKeyboardFocus(false)))
            updateAutoQuery(true);

        syncing = false;
        setShowLyrics(showLyrics);
    }

    int visibleResultRows(const Layout& layout) const
    {
        return juce::jmax(1, (layout.resultsArea.getHeight() - 8) / resultRowHeight);
    }

    void updateButtons()
    {
        const bool hasSelection = selectedResult >= 0
                                  && selectedResult < static_cast<int>(results.size());
        useButton.setEnabled(hasSelection && !busy);
        openButton.setEnabled(hasSelection && !busy);
        searchButton.setEnabled(!busy);
        searchEditor.setEnabled(!busy);
        songButton.setEnabled(!busy);
        albumButton.setEnabled(!busy);
    }

    void startSearch()
    {
        if (busy)
            return;

        const auto query = searchEditor.getText().trim();

        if (query.isEmpty())
        {
            results.clear();
            selectedResult = -1;
            resultScroll = 0;
            status = "Enter a song, artist, or album to search.";
            statusIsError = true;
            updateButtons();
            owner.repaint();
            return;
        }

        if (worker.joinable())
            worker.join();

        cancelRequested.store(false);
        busy = true;
        statusIsError = false;
        status = "Searching MusicBrainz...";
        results.clear();
        selectedResult = -1;
        resultScroll = 0;
        updateButtons();
        owner.repaint();

        juce::Component::SafePointer<ProjectDataPanel> safe(&owner);
        const auto searchEntity = entity;

        worker = std::thread([this, safe, query, searchEntity]()
        {
            juce::String error;
            auto found = client.search(query, searchEntity, error, &cancelRequested);

            juce::MessageManager::callAsync([safe, found, error]()
            {
                if (safe == nullptr)
                    return;

                safe->impl->finishSearch(found, error);
            });
        });
    }

    void finishSearch(const juce::Array<MusicBrainzResult>& found, const juce::String& error)
    {
        busy = false;
        results = found;
        selectedResult = results.isEmpty() ? -1 : 0;
        resultScroll = 0;
        statusIsError = error.isNotEmpty();
        status = error.isNotEmpty() ? error
                                    : results.isEmpty()
                                          ? juce::String("No MusicBrainz matches found.")
                                          : juce::String(results.size()) + " match"
                                                + (results.size() == 1 ? "" : "es")
                                                + " found. Select a match and press Use Match.";
        updateButtons();
        owner.repaint();
    }

    void applySelectedMatch()
    {
        if (selectedResult < 0 || selectedResult >= static_cast<int>(results.size()))
            return;

        const auto match = results[selectedResult];

        if (!match.isValid())
            return;

        if (owner.onBeforeEdit)
            owner.onBeforeEdit();

        applyMusicBrainzResult(project, match);

        syncing = true;
        syncMetadataEditorsFromProject(false);
        syncing = false;

        status = "Applied MusicBrainz match to project data.";
        statusIsError = false;
        updateButtons();

        if (owner.onChanged)
            owner.onChanged();

        owner.repaint();
    }

    void openSelectedMatch()
    {
        if (selectedResult < 0 || selectedResult >= static_cast<int>(results.size()))
            return;

        const auto& match = results[selectedResult];

        if (match.url.isNotEmpty())
            juce::URL(match.url).launchInDefaultBrowser();
    }

    void selectResultAt(int y)
    {
        const auto layout = computeLayout();
        const int row = (y - layout.resultsArea.getY() - 4) / resultRowHeight;

        if (row < 0 || row >= visibleResultRows(layout))
            return;

        const int index = resultScroll + row;

        if (index >= 0 && index < static_cast<int>(results.size()))
        {
            selectedResult = index;
            updateButtons();
            owner.repaint();
        }
    }

    void ensureSelectedVisible()
    {
        const auto layout = computeLayout();
        const int visible = visibleResultRows(layout);

        if (selectedResult < resultScroll)
            resultScroll = selectedResult;
        else if (selectedResult >= resultScroll + visible)
            resultScroll = selectedResult - visible + 1;

        const int maximum = juce::jmax(0, static_cast<int>(results.size()) - visible);
        resultScroll = juce::jlimit(0, maximum, resultScroll);
    }

    bool handleKeyPress(const juce::KeyPress& key)
    {
        if (results.isEmpty() || busy)
            return false;

        if (key == juce::KeyPress::upKey || key == juce::KeyPress::downKey)
        {
            const int direction = key == juce::KeyPress::upKey ? -1 : 1;
            selectedResult = juce::jlimit(0, static_cast<int>(results.size()) - 1,
                                          selectedResult + direction);
            ensureSelectedVisible();
            updateButtons();
            owner.repaint();
            return true;
        }

        if (key == juce::KeyPress::returnKey)
        {
            applySelectedMatch();
            return true;
        }

        return false;
    }

    void handleMouseDown(const juce::MouseEvent& event)
    {
        const auto layout = computeLayout();

        if (!layout.resultsArea.contains(event.getPosition()))
            return;

        owner.grabKeyboardFocus();
        selectResultAt(event.getPosition().y);

        if (event.getNumberOfClicks() >= 2)
            applySelectedMatch();
    }

    void handleMouseWheel(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
    {
        const auto layout = computeLayout();

        if (!layout.resultsArea.contains(event.getPosition()))
            return;

        const int visible = visibleResultRows(layout);
        const int maximum = juce::jmax(0, static_cast<int>(results.size()) - visible);
        const int direction = wheel.deltaY > 0.0f ? -1 : (wheel.deltaY < 0.0f ? 1 : 0);
        resultScroll = juce::jlimit(0, maximum, resultScroll + direction);
        owner.repaint();
    }

    void showDemoMatchesForSnapshot()
    {
        setEntity("recording", false);
        results.clear();
        resultScroll = 0;
        busy = false;
        statusIsError = false;

        auto makeResult = [](const juce::String& id, const juce::String& title,
                             const juce::String& artist, const juce::String& album,
                             const juce::String& year, const juce::String& releaseType,
                             const juce::String& genre, int score, const juce::String& note)
        {
            MusicBrainzResult result;
            result.entity = "recording";
            result.id = id;
            result.title = title;
            result.artist = artist;
            result.album = album;
            result.releaseType = releaseType;
            result.date = year + "-05-10";
            result.year = year;
            result.genre = genre;
            result.disambiguation = note;
            result.score = score;
            result.durationMs = 215000;
            result.url = "https://musicbrainz.org/recording/" + id;
            return result;
        };

        results.add(makeResult("a1b2c3d4-1111-4aaa-8bbb-000000000001", "Night Transit",
                               "Mira Hale feat. Kai", "After Hours", "2024", "Album", "Synthwave",
                               100, {}));
        results.add(makeResult("a1b2c3d4-2222-4aaa-8bbb-000000000002",
                               "Night Transit (Club Mix)", "Mira Hale", "After Hours (Remixes)",
                               "2024", "EP", "Synthwave", 94, "extended mix"));
        results.add(makeResult("a1b2c3d4-3333-4aaa-8bbb-000000000003", "Night Transit",
                               "Tandem", "Demo Sessions", "2026", "Album", "Electronic", 88,
                               "demo session"));

        syncing = true;
        searchEditor.setText("Night Transit", false);
        syncing = false;
        queryEdited = false;
        selectedResult = 0;
        applySelectedMatch();
        updateButtons();
        owner.repaint();
    }

    void drawCard(juce::Graphics& g, juce::Rectangle<int> card,
                  const juce::String& title, juce::Rectangle<int> header) const
    {
        g.setColour(Colour::panelRaised);
        g.fillRoundedRectangle(card.toFloat(), 6.0f);
        g.setColour(Colour::lineSoft);
        g.drawRoundedRectangle(card.toFloat(), 6.0f, 1.0f);

        g.setFont(ui::mono(7.5f, true));
        g.setColour(Colour::textSoft);
        g.drawText(title, header, juce::Justification::centredLeft, false);
    }

    void paintInfo(juce::Graphics& g, const Layout& layout) const
    {
        drawCard(g, layout.infoCard, "SONG INFORMATION", layout.infoHeader);

        if (project.metadata.musicBrainzId.isNotEmpty())
        {
            auto tag = juce::Rectangle<int>(layout.infoHeader.getRight() - 66,
                                            layout.infoHeader.getY() + 3, 66, 14);
            ui::drawTag(g, tag.toFloat(), "MB LINKED", Colour::accent.withAlpha(0.55f),
                        Colour::accent.withAlpha(0.10f), Colour::accent);
        }

        static const char* labels[fieldCount] = { "TITLE", "ARTIST", "ALBUM", "GENRE",
                                                  "YEAR", "KEY", "COPYRIGHT" };

        for (int index = 0; index < fieldCount; ++index)
        {
            g.setFont(ui::mono(6.5f, index == 0));
            g.setColour(index == 0 ? Colour::textSoft : Colour::muted);
            g.drawText(labels[index], layout.fieldLabels[index], juce::Justification::centredLeft,
                       false);
        }

        const auto stats = layout.statsArea;
        int itemCount = 0;

        for (const auto& track : project.tracks)
            itemCount += static_cast<int>(track->clips.size());

        const double seconds = static_cast<double>(project.bars.load())
                               * static_cast<double>(project.beatsPerBar.load()) * 60.0
                               / juce::jmax(20.0, project.bpm.load());
        const juce::String values[6] = { juce::String(project.tracks.size()),
                                         juce::String(itemCount),
                                         juce::String(project.markers.size()),
                                         elapsedText(seconds),
                                         juce::String(juce::roundToInt(project.bpm.load())),
                                         juce::String(project.beatsPerBar.load()) + "/4" };
        static const char* statLabels[6] = { "TRACKS", "ITEMS", "MARKERS",
                                             "LENGTH", "TEMPO", "METER" };
        const int tileWidth = juce::jmax(36, (stats.getWidth() - 25) / 6);

        for (int index = 0; index < 6; ++index)
        {
            const auto tile = juce::Rectangle<int>(stats.getX() + index * (tileWidth + 5),
                                                   stats.getY() + 2, tileWidth,
                                                   stats.getHeight() - 2);
            g.setColour(Colour::panelHigh);
            g.fillRoundedRectangle(tile.toFloat(), 4.0f);
            g.setColour(Colour::lineSoft);
            g.drawRoundedRectangle(tile.toFloat(), 4.0f, 1.0f);
            g.setFont(ui::mono(6.0f, true));
            g.setColour(Colour::dim);
            g.drawText(statLabels[index], tile.withTrimmedTop(5), juce::Justification::centredTop,
                       false);
            g.setFont(ui::sans(12.5f, true));
            g.setColour(Colour::text);
            g.drawText(values[index], tile.withTrimmedTop(16), juce::Justification::centredTop,
                       false);
        }
    }

    void paintNotes(juce::Graphics& g, const Layout& layout) const
    {
        drawCard(g, layout.notesCard, "PROJECT NOTES", layout.notesHeader);

        g.setFont(ui::mono(6.3f));
        g.setColour(Colour::dim);
        g.drawText("Saved with project" + juce::String::fromUTF8("  \xc2\xb7  ")
                       + "ReaScript: GetSetProjectNotes",
                   layout.notesFooter, juce::Justification::centredLeft, true);
    }

    void paintMatch(juce::Graphics& g, const Layout& layout) const
    {
        drawCard(g, layout.matchCard, "MUSICBRAINZ MATCH", layout.matchHeader);

        const auto list = layout.resultsArea;
        g.setColour(juce::Colour(0xff0d1217));
        g.fillRoundedRectangle(list.toFloat(), 4.0f);
        g.setColour(Colour::lineSoft);
        g.drawRoundedRectangle(list.toFloat(), 4.0f, 1.0f);

        g.saveState();
        g.reduceClipRegion(list.reduced(1));

        if (results.isEmpty())
        {
            auto textArea = list.reduced(18, 12);
            auto titleArea = textArea.removeFromTop(juce::jmax(24, textArea.getHeight() / 2));
            g.setFont(ui::sans(14.0f, true));
            g.setColour(busy ? Colour::accent : Colour::textSoft);
            g.drawFittedText(busy ? "Searching MusicBrainz..." : "Search MusicBrainz", titleArea,
                             juce::Justification::centredBottom, 1);
            g.setFont(ui::sans(10.5f));
            g.setColour(Colour::muted);
            g.drawFittedText(busy ? "Please wait while Tandem asks the MusicBrainz server."
                                  : "Find a song or album, then use a match to fill the song "
                                    "information and save the MusicBrainz link.",
                             textArea.withTrimmedTop(6), juce::Justification::centredTop, 3);
        }
        else
        {
            const int visible = visibleResultRows(layout);

            for (int index = resultScroll;
                 index < static_cast<int>(results.size()) && index < resultScroll + visible + 1;
                 ++index)
            {
                const auto& result = results[index];
                const auto row = juce::Rectangle<int>(
                    list.getX() + 4, list.getY() + 4 + (index - resultScroll) * resultRowHeight,
                    list.getWidth() - 11, resultRowHeight - 4);
                const bool selected = index == selectedResult;

                g.setColour(selected ? Colour::panelHigh : Colour::panelRaised);
                g.fillRoundedRectangle(row.toFloat(), 4.0f);
                g.setColour(selected ? Colour::accent.withAlpha(0.55f) : Colour::lineSoft);
                g.drawRoundedRectangle(row.toFloat(), 4.0f, 1.0f);

                const auto tag = juce::Rectangle<int>(row.getRight() - 44, row.getY() + 5, 38,
                                                      12);
                const bool isSong = result.entity == "recording";
                ui::drawTag(g, tag.toFloat(), isSong ? "SONG" : "ALBUM",
                            (isSong ? Colour::accent : Colour::amber).withAlpha(0.45f),
                            (isSong ? Colour::accent : Colour::amber).withAlpha(0.1f),
                            isSong ? Colour::accent : Colour::amber);

                g.setFont(ui::sans(12.0f, true));
                g.setColour(Colour::text);
                g.drawFittedText(result.title, row.getX() + 9, row.getY() + 3,
                                 row.getWidth() - 62, 16, juce::Justification::centredLeft, 1);
                g.setFont(ui::mono(6.8f));
                g.setColour(Colour::muted);
                g.drawFittedText(result.subtitle(), row.getX() + 9, row.getY() + 21,
                                 row.getWidth() - 18, 13, juce::Justification::centredLeft, 1);
            }

            if (static_cast<int>(results.size()) > visible)
            {
                const int trackHeight = list.getHeight() - 8;
                const int thumbHeight =
                    juce::jmax(18, trackHeight * visible / static_cast<int>(results.size()));
                const int maximumScroll = static_cast<int>(results.size()) - visible;
                const int thumbY = list.getY() + 4
                                   + (trackHeight - thumbHeight) * resultScroll
                                         / juce::jmax(1, maximumScroll);
                g.setColour(Colour::line);
                g.fillRoundedRectangle(static_cast<float>(list.getRight() - 5),
                                       static_cast<float>(list.getY() + 4), 3.0f,
                                       static_cast<float>(trackHeight), 1.5f);
                g.setColour(Colour::accent.withAlpha(0.55f));
                g.fillRoundedRectangle(static_cast<float>(list.getRight() - 5),
                                       static_cast<float>(thumbY), 3.0f,
                                       static_cast<float>(thumbHeight), 1.5f);
            }
        }

        g.restoreState();

        const auto detail = layout.detailArea;

        if (selectedResult >= 0 && selectedResult < static_cast<int>(results.size()))
        {
            const auto& result = results[selectedResult];
            g.setFont(ui::sans(12.0f, true));
            g.setColour(Colour::text);
            g.drawFittedText(result.title, detail.getX(), detail.getY(), detail.getWidth(), 17,
                             juce::Justification::centredLeft, 1);
            juce::String line = result.subtitle();

            if (result.label.isNotEmpty())
                line += juce::String::fromUTF8(" \xc2\xb7 ") + result.label;

            if (result.catalogNumber.isNotEmpty())
                line += " " + result.catalogNumber;

            g.setFont(ui::mono(6.8f));
            g.setColour(Colour::muted);
            g.drawFittedText(line, detail.getX(), detail.getY() + 18, detail.getWidth(), 14,
                             juce::Justification::centredLeft, 1);
        }
        else
        {
            g.setFont(ui::mono(6.5f));
            g.setColour(Colour::dim);
            g.drawFittedText("Select a MusicBrainz match to preview its release data.",
                             detail, juce::Justification::centredLeft, 2);
        }

        g.setFont(ui::mono(7.0f));
        g.setColour(statusIsError ? Colour::danger : busy ? Colour::accent : Colour::muted);
        g.drawFittedText(status, layout.statusArea.withTrimmedRight(86),
                         juce::Justification::centredLeft, 1);
        g.setFont(ui::mono(6.5f));
        g.setColour(Colour::dim);
        g.drawText("musicbrainz.org", layout.statusArea, juce::Justification::centredRight, false);
    }

    void paint(juce::Graphics& g) const
    {
        const auto layout = computeLayout();
        paintInfo(g, layout);
        paintNotes(g, layout);
        paintMatch(g, layout);

        g.setFont(ui::mono(8.5f, true));
        g.setColour(Colour::text);
        g.drawText("PROJECT DATA", layout.header.getX(), layout.header.getY() + 1, 180, 14,
                   juce::Justification::centredLeft, false);
        g.setFont(ui::mono(6.5f));
        g.setColour(Colour::dim);
        g.drawText("SONG INFORMATION  /  PROJECT NOTES  /  METADATA", layout.header.getX(),
                   layout.header.getY() + 16, 360, 12, juce::Justification::centredLeft, false);

        const auto badge = juce::Rectangle<int>(layout.header.getRight() - 176,
                                                layout.header.getY() + 7, 176, 20);
        g.setColour(Colour::accent.withAlpha(0.08f));
        g.fillRoundedRectangle(badge.toFloat(), 10.0f);
        g.setColour(Colour::accent.withAlpha(0.45f));
        g.drawRoundedRectangle(badge.toFloat(), 10.0f, 1.0f);
        g.fillEllipse(static_cast<float>(badge.getX() + 10),
                      static_cast<float>(badge.getY() + 8), 4.0f, 4.0f);
        g.setFont(ui::mono(6.5f, true));
        g.setColour(Colour::accent);
        g.drawText("POWERED BY MUSICBRAINZ", badge.withTrimmedLeft(19),
                   juce::Justification::centredLeft, false);
    }
};

ProjectDataPanel::ProjectDataPanel(Project& projectToUse, MusicBrainzClient::Fetcher fetcher)
    : impl(std::make_unique<Impl>(*this, projectToUse, std::move(fetcher)))
{
    setWantsKeyboardFocus(true);
}

ProjectDataPanel::~ProjectDataPanel() = default;

void ProjectDataPanel::paint(juce::Graphics& g)
{
    impl->paint(g);
}

void ProjectDataPanel::resized()
{
    impl->updateBounds();
}

void ProjectDataPanel::mouseDown(const juce::MouseEvent& event)
{
    impl->handleMouseDown(event);
}

void ProjectDataPanel::mouseWheelMove(const juce::MouseEvent& event,
                                      const juce::MouseWheelDetails& wheel)
{
    impl->handleMouseWheel(event, wheel);
}

bool ProjectDataPanel::keyPressed(const juce::KeyPress& key)
{
    return impl->handleKeyPress(key);
}

void ProjectDataPanel::syncFromProject()
{
    impl->syncFromProject(false);
    impl->updateBounds();
    repaint();
}

void ProjectDataPanel::refresh()
{
    repaint();
}

void ProjectDataPanel::showDemoMatchesForSnapshot()
{
    impl->showDemoMatchesForSnapshot();
}
} // namespace tandem
