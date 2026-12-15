#include "MainComponent.h"
#include "PreferencesComponent.h"
#include "ProjectIO.h"
#include "UiKit.h"

namespace tandem
{
namespace
{
juce::String padded(int value, int digits)
{
    return juce::String(value).paddedLeft('0', digits);
}

void showMessage(const juce::String& title, const juce::String& message)
{
    juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon, title, message);
}

class PluginWindow final : public juce::DocumentWindow
{
public:
    PluginWindow(const juce::String& name, juce::Component* editor)
        : juce::DocumentWindow(name, Colour::panel, juce::DocumentWindow::closeButton)
    {
        setUsingNativeTitleBar(true);
        setContentOwned(editor, true);
        setResizable(true, true);
        centreWithSize(getWidth(), getHeight());
        setVisible(true);
    }

    void closeButtonPressed() override
    {
        if (onClose)
            onClose();
    }

    std::function<void()> onClose;
};
} // namespace

//==============================================================================
MainComponent::MainComponent()
{
    setLookAndFeel(&lookAndFeel);
    setOpaque(true);
    setWantsKeyboardFocus(true);

    addAndMakeVisible(transport);
    addAndMakeVisible(arrangement);
    addAndMakeVisible(inspector);
    addChildComponent(mixer);
    addChildComponent(pianoRoll);
    addChildComponent(automation);
    addChildComponent(settingsPanel);
    addChildComponent(modulations);
    addChildComponent(projectData);

    transport.onFileMenu = [this] { showFileMenu(); };
    transport.onRecord = [this] { toggleRecording(); };
    transport.onPlay = [this]
    {
        engine.togglePlay();
        transport.refresh();
        arrangement.repaint();
    };
    transport.onStop = [this]
    {
        if (engine.isRecording())
            engine.stopRecording();

        engine.stop();
        engine.rewind();
        transport.refresh();
        arrangement.repaint();
    };
    transport.onReturnToZero = [this]
    {
        engine.rewind();
        arrangement.repaint();
    };
    transport.onToggleLoop = [this]
    {
        project.loopEnabled.store(!project.loopEnabled.load());
        transport.refresh();
        arrangement.repaint();
    };
    transport.onToggleMetronome = [this]
    {
        project.metronome.store(!project.metronome.load());
        transport.refresh();
        arrangement.repaint();
    };
    transport.onImport = [this]
    {
        fileChooser = std::make_unique<juce::FileChooser>(
            "Import audio", juce::File::getSpecialLocation(juce::File::userMusicDirectory),
            "*.wav;*.mp3;*.flac;*.ogg;*.aiff");

        juce::Component::SafePointer<MainComponent> safe(this);
        fileChooser->launchAsync(juce::FileBrowserComponent::openMode
                                     | juce::FileBrowserComponent::canSelectFiles,
                                 [safe](const juce::FileChooser& chooser)
        {
            if (safe == nullptr)
                return;

            const auto file = chooser.getResult();

            if (file == juce::File())
                return;

            double sampleRate = 44100.0;
            auto buffer = ProjectIO::decodeAudioFile(file, &sampleRate);

            if (buffer == nullptr)
            {
                showMessage("Import failed", "That file could not be decoded.");
                return;
            }

            int target = -1;

            for (int index = 0; index < static_cast<int>(safe->project.tracks.size()); ++index)
                if (safe->project.tracks[static_cast<size_t>(index)]->instrument.equalsIgnoreCase("Audio"))
                {
                    target = index;
                    break;
                }

            if (target < 0)
                return;

            safe->pushUndo();
            auto& track = *safe->project.tracks[static_cast<size_t>(target)];
            const double beats = static_cast<double>(buffer->getNumSamples()) / sampleRate
                                 / (60.0 / juce::jmax(20.0, safe->project.bpm.load()));

            Clip clip;
            clip.name = file.getFileNameWithoutExtension();
            clip.start = safe->engine.position();
            clip.length = juce::jmax(0.25, beats);
            clip.colour = track.colour;
            clip.audioFile = file;
            clip.audioBuffer = buffer;
            clip.audioSampleRate = sampleRate;

            {
                const juce::SpinLock::ScopedLockType lock(safe->project.structureLock);
                track.clips.push_back(clip);
            }

            safe->selectClip(target, static_cast<int>(track.clips.size()) - 1);
            safe->markChanged();
            safe->arrangement.focusSelectedClip();
        });
    };
    transport.onExport = [this] { exportWav(); };
    transport.onOpenPreferences = [this] { openPreferences(); };
    transport.onShowShortcuts = [this] { showShortcuts(); };
    transport.onRenameProject = [this] { renameProject(); };

    arrangement.onSelectClip = [this](int trackIndex, int clipIndex)
    {
        selectClip(trackIndex, clipIndex);
    };
    arrangement.onOpenClip = [this](int trackIndex, int clipIndex)
    {
        selectClip(trackIndex, clipIndex);
        setTab(EditorTab::pianoRoll);
    };
    arrangement.onSelectTrack = [this](int trackIndex) { selectClip(trackIndex, -1); };
    arrangement.onBeforeEdit = [this] { pushUndo(); };
    arrangement.onChanged = [this] { markChanged(); };
    arrangement.onDeleteClip = [this](int trackIndex, int clipIndex) { deleteClip(trackIndex, clipIndex); };
    arrangement.onDeleteMarker = [this](int markerIndex) { deleteMarker(markerIndex); };
    arrangement.onUndo = [this] { undo(); };
    arrangement.onRedo = [this] { redo(); };
    arrangement.onAddMarker = [this] { addMarker(); };
    arrangement.onAddTrack = [this]
    {
        pushUndo();
        auto track = std::make_unique<Track>();
        track->name = "Instrument " + juce::String(static_cast<int>(project.tracks.size()));
        track->instrument = "Keys";
        track->colour = ui::trackColours[project.tracks.size() % 7];

        {
            const juce::SpinLock::ScopedLockType lock(project.structureLock);
            project.tracks.push_back(std::move(track));
        }

        selectClip(static_cast<int>(project.tracks.size()) - 1, -1);
        markChanged();
        resized();
    };
    arrangement.onAddClip = [this]
    {
        const int trackIndex = juce::jmax(0, arrangement.getSelectedTrack());

        if (trackIndex >= static_cast<int>(project.tracks.size()))
            return;

        auto& track = *project.tracks[static_cast<size_t>(trackIndex)];

        if (track.instrument.equalsIgnoreCase("Audio"))
        {
            showMessage("Add clip", "Import an audio file onto the audio track.");
            return;
        }

        pushUndo();
        Clip clip;
        clip.name = "New clip";
        clip.start = engine.position();
        clip.length = 4.0;
        clip.colour = track.colour;

        {
            const juce::SpinLock::ScopedLockType lock(project.structureLock);
            track.clips.push_back(clip);
        }

        selectClip(trackIndex, static_cast<int>(track.clips.size()) - 1);
        markChanged();
    };
    arrangement.onSplitClip = [this]
    {
        const int trackIndex = arrangement.getSelectedTrack();
        const int clipIndex = arrangement.getSelectedClip();

        if (trackIndex < 0 || trackIndex >= static_cast<int>(project.tracks.size()))
            return;

        auto& track = *project.tracks[static_cast<size_t>(trackIndex)];

        if (clipIndex < 0 || clipIndex >= static_cast<int>(track.clips.size()))
            return;

        auto& clip = track.clips[static_cast<size_t>(clipIndex)];
        const double cut = engine.position() - clip.start;

        if (cut <= 0.05 || cut >= clip.length - 0.05)
        {
            showMessage("Split clip", "Move the playhead inside the clip to split it.");
            return;
        }

        pushUndo();
        Clip right = clip;
        right.name = clip.name + " B";
        right.start = clip.start + cut;
        right.length = clip.length - cut;

        for (auto& note : right.notes)
            note.start = juce::jmax(0.0, note.start - cut);

        {
            const juce::SpinLock::ScopedLockType lock(project.structureLock);
            clip.length = cut;
            track.clips.insert(track.clips.begin() + clipIndex + 1, right);
        }

        selectClip(trackIndex, clipIndex + 1);
        markChanged();
    };
    arrangement.onDuplicateClip = [this]
    {
        const int trackIndex = arrangement.getSelectedTrack();
        const int clipIndex = arrangement.getSelectedClip();

        if (trackIndex < 0 || trackIndex >= static_cast<int>(project.tracks.size()))
            return;

        auto& track = *project.tracks[static_cast<size_t>(trackIndex)];

        if (clipIndex < 0 || clipIndex >= static_cast<int>(track.clips.size()))
            return;

        pushUndo();
        Clip copy = track.clips[static_cast<size_t>(clipIndex)];
        copy.start += copy.length;
        copy.name += " copy";

        {
            const juce::SpinLock::ScopedLockType lock(project.structureLock);
            track.clips.push_back(copy);
        }

        selectClip(trackIndex, static_cast<int>(track.clips.size()) - 1);
        markChanged();
    };
    arrangement.onDeleteSelectedClip = [this]
    {
        deleteClip(arrangement.getSelectedTrack(), arrangement.getSelectedClip());
    };

    inspector.onBeforeEdit = [this] { pushUndo(); };
    inspector.onChanged = [this] { markChanged(); };
    inspector.onDeleteClip = [this](int clipIndex)
    {
        deleteClip(inspector.getTrackIndex(), clipIndex);
    };
    inspector.onOpenAutomation = [this] { setTab(EditorTab::automation); };
    inspector.onMoveTrack = [this](int direction) { moveTrack(inspector.getTrackIndex(), direction); };
    inspector.onDuplicateTrack = [this] { duplicateTrack(inspector.getTrackIndex()); };
    inspector.onDeleteTrack = [this] { deleteTrack(inspector.getTrackIndex()); };
    inspector.onRenameTrack = [this] { renameTrack(inspector.getTrackIndex()); };

    mixer.onBeforeEdit = [this] { pushUndo(); };
    mixer.onChanged = [this] { markChanged(); };
    mixer.onFxRequested = [this](int trackIndex) { showPluginMenu(trackIndex); };
    mixer.onAddTrack = [this] { arrangement.onAddTrack(); };
    mixer.onSelectTrack = [this](int trackIndex) { selectClip(trackIndex, -1); };

    pianoRoll.onBeforeEdit = [this] { pushUndo(); };
    pianoRoll.onChanged = [this] { markChanged(); };

    automation.onBeforeEdit = [this] { pushUndo(); };
    automation.onChanged = [this] { markChanged(); };
    automation.onOpenMixer = [this] { setTab(EditorTab::mixer); };

    settingsPanel.onOpenAudioSettings = [this] { openPreferences(); };
    settingsPanel.onClose = [this] { setTab(EditorTab::mixer); };
    settingsPanel.onBeforeEdit = [this] { pushUndo(); };
    settingsPanel.onChanged = [this] { markChanged(); resized(); };
    settingsPanel.onShowShortcuts = [this] { showShortcuts(); };
    settingsPanel.onResetSession = [this] { resetSession(); };

    modulations.onBeforeEdit = [this] { pushUndo(); };
    modulations.onChanged = [this] { markChanged(); };
    projectData.onBeforeEdit = [this] { pushUndo(); };
    projectData.onChanged = [this]
    {
        markChanged();
        transport.refresh();
    };

    pluginHost.startScan();

    deviceError = engine.openDefaultDevice();

    if (project.projectFile == juce::File())
        project.projectFile = ProjectIO::defaultProjectFile();

    setTab(EditorTab::mixer);
    selectClip(0, -1);
    updateStatus();
    startTimerHz(30);
}

MainComponent::~MainComponent()
{
    stopTimer();
    pluginWindows.clear();
    engine.shutdown();
    setLookAndFeel(nullptr);
}

void MainComponent::parentHierarchyChanged()
{
    if (isShowing())
        grabKeyboardFocus();
}

int MainComponent::dockHeight() const
{
    if (tab == EditorTab::pianoRoll)
        return 338;

    if (tab == EditorTab::settings)
        return 404;

    if (tab == EditorTab::modulations)
        return 338;

    if (tab == EditorTab::projectData)
        return 404;

    return ui::dockHeight;
}

juce::Rectangle<int> MainComponent::dockBounds() const
{
    return { 0, getHeight() - dockHeight(), getWidth(), dockHeight() };
}

juce::Rectangle<int> MainComponent::contentBounds() const
{
    return dockBounds().withTrimmedTop(ui::dockTabsHeight);
}

juce::Rectangle<int> MainComponent::inspectorBounds() const
{
    return { getWidth() - ui::inspectorWidth, ui::topBarHeight, ui::inspectorWidth,
             getHeight() - ui::topBarHeight - dockHeight() };
}

juce::Rectangle<int> MainComponent::arrangementBounds() const
{
    return { 0, ui::topBarHeight, getWidth() - ui::inspectorWidth,
             getHeight() - ui::topBarHeight - dockHeight() };
}

juce::Rectangle<int> MainComponent::tabBounds(int index) const
{
    const int widths[6] = { 88, 138, 128, 96, 118, 126 };
    int x = dockBounds().getX();

    for (int tabIndex = 0; tabIndex < index; ++tabIndex)
        x += widths[tabIndex];

    return { x, dockBounds().getY(), widths[index], ui::dockTabsHeight };
}

void MainComponent::paint(juce::Graphics& g)
{
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff080a0d), 0.0f, 0.0f,
                                           juce::Colour(0xff0b0e12), 0.0f,
                                           static_cast<float>(getHeight()), false));
    g.fillAll();

    // Dock tab strip.
    const auto tabs = dockBounds().withHeight(ui::dockTabsHeight);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff11151a), 0.0f,
                                           static_cast<float>(tabs.getY()),
                                           juce::Colour(0xff0d1015), 0.0f,
                                           static_cast<float>(tabs.getBottom()), false));
    g.fillRect(tabs);
    g.setColour(Colour::line);
    g.fillRect(tabs.getX(), tabs.getBottom() - 1, tabs.getWidth(), 1);
    g.setColour(Colour::line);
    g.fillRect(0, dockBounds().getY(), getWidth(), 1);

    const int activeIndex = tab == EditorTab::mixer ? 0
                             : tab == EditorTab::pianoRoll ? 1
                             : tab == EditorTab::automation ? 2
                             : tab == EditorTab::settings ? 3
                             : tab == EditorTab::modulations ? 4 : 5;

    for (int index = 0; index < 6; ++index)
    {
        auto area = tabBounds(index);
        const bool active = index == activeIndex;
        const bool hover = index == hoveredTab;

        if (active)
        {
            g.setColour(Colour::accent.withAlpha(0.025f));
            g.fillRect(area);
            g.setColour(Colour::accent);
            g.fillRect(area.getX() + 12, area.getBottom() - 2, area.getWidth() - 24, 1);
        }

        g.setColour(juce::Colour(0xff1d232b));
        g.fillRect(area.getRight() - 1, area.getY(), 1, area.getHeight());

        auto icon = ui::Icon::mixer;

        if (index == 1)
            icon = ui::Icon::piano;
        else if (index == 2)
            icon = ui::Icon::automation;
        else if (index == 3)
            icon = ui::Icon::settings;
        else if (index == 4)
            icon = ui::Icon::sliders;
        else if (index == 5)
            icon = ui::Icon::note;

        const auto colour = active ? Colour::accent
                                   : (hover ? Colour::textSoft : juce::Colour(0xff616d79));
        ui::drawIcon(g, icon, juce::Rectangle<float>(static_cast<float>(area.getX() + 14),
                                                     static_cast<float>(area.getY() + 12), 14.0f, 14.0f),
                     colour, 1.2f);
        g.setColour(colour);
        g.setFont(ui::mono(7.0f));
        const char* labels[6] = { "MIXER", "PIANO ROLL", "AUTOMATION", "SETTINGS",
                                  "MODULATIONS", "PROJECT DATA" };
        g.drawText(labels[index], area.getX() + 34, area.getY(), area.getWidth() - 38,
                   area.getHeight(), juce::Justification::centredLeft, false);

        if (index == 1 && arrangement.getSelectedTrack() >= 0
            && arrangement.getSelectedClip() >= 0
            && arrangement.getSelectedTrack() < static_cast<int>(project.tracks.size()))
        {
            auto& track = *project.tracks[static_cast<size_t>(arrangement.getSelectedTrack())];

            if (arrangement.getSelectedClip() < static_cast<int>(track.clips.size()))
            {
                const auto& clip = track.clips[static_cast<size_t>(arrangement.getSelectedClip())];

                if (!clip.isAudio())
                {
                    g.setColour(juce::Colour(0xff29313a));
                    g.fillRect(area.getX() + 89, area.getY() + 12, 1, 13);
                    g.setColour(juce::Colour(0xff586471));
                    g.setFont(ui::mono(6.0f));
                    g.drawText(clip.name, area.getX() + 93, area.getY(),
                               area.getWidth() - 95, area.getHeight(),
                               juce::Justification::centredLeft, true);
                }
            }
        }
    }

    // Dock status at the right of the tab strip.
    g.setColour(Colour::accent);
    g.fillEllipse(static_cast<float>(tabs.getRight() - 238), static_cast<float>(tabs.getY() + 17),
                  4.0f, 4.0f);
    g.setColour(juce::Colour(0xff4e5a66));
    g.setFont(ui::mono(6.0f));
    g.drawText(statusText, tabs.getRight() - 228, tabs.getY(), 216, tabs.getHeight(),
               juce::Justification::centredLeft, true);

    // The studio backdrop behind the arrangement.
    g.setColour(juce::Colour(0xff0a0d11));
    g.fillRect(dockBounds().withTrimmedTop(ui::dockTabsHeight));
}

void MainComponent::resized()
{
    transport.setBounds(0, 0, getWidth(), ui::topBarHeight);
    arrangement.setBounds(arrangementBounds());
    inspector.setBounds(inspectorBounds());

    const auto content = contentBounds();
    mixer.setBounds(content);
    pianoRoll.setBounds(content);
    automation.setBounds(content);
    settingsPanel.setBounds(content);
    modulations.setBounds(content);
    projectData.setBounds(content);
}

void MainComponent::mouseDown(const juce::MouseEvent& event)
{
    if (!dockBounds().withHeight(ui::dockTabsHeight).contains(event.getPosition()))
        return;

    for (int index = 0; index < 6; ++index)
    {
        if (!tabBounds(index).contains(event.getPosition()))
            continue;

        setTab(index == 0 ? EditorTab::mixer : index == 1 ? EditorTab::pianoRoll
                         : index == 2 ? EditorTab::automation
                         : index == 3 ? EditorTab::settings
                         : index == 4 ? EditorTab::modulations : EditorTab::projectData);
        return;
    }
}

void MainComponent::mouseMove(const juce::MouseEvent& event)
{
    int hovered = -1;

    for (int index = 0; index < 6; ++index)
        if (tabBounds(index).contains(event.getPosition()))
            hovered = index;

    if (hovered != hoveredTab)
    {
        hoveredTab = hovered;
        repaint();
    }
}

void MainComponent::mouseExit(const juce::MouseEvent&)
{
    if (hoveredTab != -1)
    {
        hoveredTab = -1;
        repaint();
    }
}

void MainComponent::timerCallback()
{
    transport.refresh();
    transport.setClockText(clockText());
    arrangement.repaint();
    inspector.refresh();

    if (tab == EditorTab::mixer)
        mixer.refresh();

    if (tab == EditorTab::automation)
        automation.repaint();

    if (tab == EditorTab::modulations)
        modulations.refresh();

    if (tab == EditorTab::projectData)
        projectData.refresh();

    automation.refresh();
    handleRecordingResult();
    updateStatus();

    if (dirty && project.projectFile != juce::File()
        && juce::Time::getMillisecondCounterHiRes() - lastEdit.toMilliseconds() > 2000.0)
    {
        juce::String error;

        if (ProjectIO::save(project, project.projectFile, error))
            dirty = false;
    }
}

juce::String MainComponent::clockText() const
{
    const auto beatsPerBar = juce::jmax(1, project.beatsPerBar.load());
    const auto position = engine.position();
    const int bar = static_cast<int>(std::floor(position / beatsPerBar)) + 1;
    const int beat = static_cast<int>(std::floor(std::fmod(position, beatsPerBar))) + 1;
    const int tick = static_cast<int>(std::floor(std::fmod(position, 1.0) * 960.0));
    const double seconds = position * 60.0 / juce::jmax(20.0, project.bpm.load());

    return padded(bar, 3) + " " + padded(beat, 2) + " " + padded(tick, 3) + " "
           + padded(static_cast<int>(seconds / 60.0), 1) + ":"
           + padded(static_cast<int>(std::fmod(seconds, 60.0)), 2) + "."
           + padded(static_cast<int>(std::fmod(seconds, 1.0) * 100.0), 2);
}

void MainComponent::updateStatus()
{
    int trackIndex = arrangement.getSelectedTrack();

    if (trackIndex < 0 || trackIndex >= static_cast<int>(project.tracks.size()))
        trackIndex = 0;

    juce::String kind = "NO TRACK";

    if (trackIndex < static_cast<int>(project.tracks.size()))
        kind = project.tracks[static_cast<size_t>(trackIndex)]->instrument.toUpperCase();

    statusText = juce::String(static_cast<int>(std::round(project.bpm.load()))) + " BPM \xc2\xb7 4/4 \xc2\xb7 "
                 + juce::String(project.bars.load()) + " BARS \xc2\xb7 " + kind;
}

void MainComponent::openPreferences()
{
    auto* preferences = new PreferencesComponent(engine, project);
    preferences->setSize(860, 600);

    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned(preferences);
    options.dialogTitle = "Tandem Preferences";
    options.dialogBackgroundColour = Colour::panel;
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true;
    options.resizable = false;
    options.componentToCentreAround = this;
    options.launchAsync();
}

void MainComponent::setTab(EditorTab newTab)
{
    tab = newTab;
    mixer.setVisible(tab == EditorTab::mixer);
    pianoRoll.setVisible(tab == EditorTab::pianoRoll);
    automation.setVisible(tab == EditorTab::automation);
    settingsPanel.setVisible(tab == EditorTab::settings);
    modulations.setVisible(tab == EditorTab::modulations);
    projectData.setVisible(tab == EditorTab::projectData);

    if (tab == EditorTab::pianoRoll)
    {
        const int trackIndex = arrangement.getSelectedTrack();
        const int clipIndex = arrangement.getSelectedClip();

        if (trackIndex >= 0 && trackIndex < static_cast<int>(project.tracks.size()))
        {
            auto& track = *project.tracks[static_cast<size_t>(trackIndex)];

            if (clipIndex >= 0 && clipIndex < static_cast<int>(track.clips.size())
                && !track.clips[static_cast<size_t>(clipIndex)].isAudio())
                pianoRoll.setClip(&track, clipIndex);
        }
    }

    if (tab == EditorTab::automation)
    {
        automation.refreshTracks();
        automation.setTrack(juce::jmax(0, arrangement.getSelectedTrack()));
    }

    if (tab == EditorTab::modulations)
        modulations.setTrack(juce::jmax(0, arrangement.getSelectedTrack()));

    if (tab == EditorTab::projectData)
        projectData.syncFromProject();

    resized();
    repaint();
}

void MainComponent::selectClip(int trackIndex, int clipIndex)
{
    if (trackIndex < 0 || trackIndex >= static_cast<int>(project.tracks.size()))
    {
        arrangement.setSelection(-1, -1);
        inspector.setTrack(0);
        pianoRoll.setClip(nullptr, -1);
        mixer.setSelectedTrack(0);
        updateStatus();
        repaint();
        return;
    }

    auto& track = *project.tracks[static_cast<size_t>(trackIndex)];
    arrangement.setSelection(trackIndex, clipIndex);
    inspector.setTrack(trackIndex);

    if (clipIndex >= 0 && clipIndex < static_cast<int>(track.clips.size()))
        inspector.setClipIndex(clipIndex);
    else
        inspector.setClipIndex(-1);

    mixer.setSelectedTrack(trackIndex);
    automation.setTrack(trackIndex);

    if (clipIndex >= 0 && clipIndex < static_cast<int>(track.clips.size())
        && !track.clips[static_cast<size_t>(clipIndex)].isAudio())
        pianoRoll.setClip(&track, clipIndex);
    else
        pianoRoll.setClip(nullptr, -1);

    updateStatus();
    repaint();
}

void MainComponent::showFileMenu()
{
    juce::PopupMenu menu;
    menu.addItem(1, "Save project");
    menu.addItem(2, "Save project as...");
    menu.addItem(3, "Open project...");
    menu.addSeparator();
    menu.addItem(4, "Import audio...");
    menu.addItem(5, "Export WAV...");
    menu.addItem(6, "Add marker at playhead");
    menu.addSeparator();
    menu.addItem(7, "Undo", !undoStack.empty());
    menu.addItem(8, "Redo", !redoStack.empty());
    menu.addSeparator();
    menu.addItem(9, "Rename session...");
    menu.addItem(10, "Preferences...");
    menu.addItem(11, "Rescan plug-ins");

    juce::Component::SafePointer<MainComponent> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options(), [safe](int result)
    {
        if (safe == nullptr || result == 0)
            return;

        switch (result)
        {
            case 1: safe->saveProject(false); break;
            case 2: safe->saveProject(true); break;
            case 3: safe->openProject(); break;
            case 4: if (safe->transport.onImport) safe->transport.onImport(); break;
            case 5: safe->exportWav(); break;
            case 6: safe->addMarker(); break;
            case 7: safe->undo(); break;
            case 8: safe->redo(); break;
            case 9: safe->renameProject(); break;
            case 10: safe->openPreferences(); break;
            case 11: safe->pluginHost.startScan(); break;
            default: break;
        }
    });
}

void MainComponent::renameProject()
{
    auto* window = new juce::AlertWindow("Rename session", "Session name",
                                         juce::MessageBoxIconType::NoIcon);
    window->addTextEditor("name", project.name);
    window->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    window->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    juce::Component::SafePointer<MainComponent> safe(this);
    window->enterModalState(true, juce::ModalCallbackFunction::create(
        [safe, window](int result)
        {
            if (safe != nullptr && result == 1)
            {
                auto name = window->getTextEditorContents("name").trim();

                if (name.isNotEmpty())
                {
                    safe->pushUndo();
                    safe->project.name = name;
                    safe->projectData.syncFromProject();
                    safe->markChanged();
                    safe->transport.refresh();
                }
            }

            delete window;
        }),
        true);
}

void MainComponent::saveProject(bool saveAs)
{
    auto write = [this](const juce::File& file)
    {
        juce::String error;

        if (!ProjectIO::save(project, file, error))
        {
            showMessage("Save failed", error);
            return;
        }

        dirty = false;
    };

    if (!saveAs && project.projectFile != juce::File())
    {
        write(project.projectFile);
        return;
    }

    fileChooser = std::make_unique<juce::FileChooser>(
        "Save Tandem project",
        project.projectFile != juce::File() ? project.projectFile : ProjectIO::defaultProjectFile(),
        "*.tandemproj");

    juce::Component::SafePointer<MainComponent> safe(this);
    fileChooser->launchAsync(juce::FileBrowserComponent::saveMode
                                 | juce::FileBrowserComponent::canSelectFiles
                                 | juce::FileBrowserComponent::warnAboutOverwriting,
                             [safe](const juce::FileChooser& chooser)
    {
        if (safe == nullptr)
            return;

        auto file = chooser.getResult();

        if (file == juce::File())
            return;

        juce::String error;

        if (!ProjectIO::save(safe->project, file.withFileExtension(".tandemproj"), error))
            showMessage("Save failed", error);
        else
            safe->dirty = false;
    });
}

void MainComponent::openProject()
{
    fileChooser = std::make_unique<juce::FileChooser>(
        "Open Tandem project", juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
        "*.tandemproj");

    juce::Component::SafePointer<MainComponent> safe(this);
    fileChooser->launchAsync(juce::FileBrowserComponent::openMode
                                 | juce::FileBrowserComponent::canSelectFiles,
                             [safe](const juce::FileChooser& chooser)
    {
        if (safe == nullptr)
            return;

        auto file = chooser.getResult();

        if (file == juce::File())
            return;

        safe->engine.stop();
        safe->engine.seek(0.0);

        juce::String error;

        if (!ProjectIO::load(safe->project, file, error))
        {
            showMessage("Open failed", error);
            return;
        }

        safe->undoStack.clear();
        safe->redoStack.clear();
        safe->rebuildAfterLoad();
        safe->dirty = false;
    });
}

void MainComponent::exportWav()
{
    fileChooser = std::make_unique<juce::FileChooser>(
        "Export mix as WAV",
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
            .getChildFile(project.name + ".wav"),
        "*.wav");

    juce::Component::SafePointer<MainComponent> safe(this);
    fileChooser->launchAsync(juce::FileBrowserComponent::saveMode
                                 | juce::FileBrowserComponent::canSelectFiles
                                 | juce::FileBrowserComponent::warnAboutOverwriting,
                             [safe](const juce::FileChooser& chooser)
    {
        if (safe == nullptr)
            return;

        auto file = chooser.getResult();

        if (file == juce::File())
            return;

        juce::String error;

        if (safe->writeMixToWav(file, error))
            showMessage("Export finished", "WAV written at 44.1 kHz, 24-bit.");
        else
            showMessage("Export failed", error);
    });
}

bool MainComponent::writeMixToWav(const juce::File& file, juce::String& error)
{
    engine.stop();
    engine.stopRecording();

    // Offline render: fixed 44.1 kHz so the WAV header always matches the samples.
    constexpr double sampleRate = 44100.0;
    const double lengthBeats = project.lengthBeats();
    const double bpm = project.bpm.load();
    const int totalSamples = static_cast<int>(
        std::ceil(lengthBeats * 60.0 / juce::jmax(20.0, bpm) * sampleRate));

    if (totalSamples <= 0)
    {
        error = "The project has no length to render.";
        return false;
    }

    const bool metronome = project.metronome.load();
    project.metronome.store(false);

    juce::AudioBuffer<float> output(2, totalSamples);
    output.clear();

    {
        AudioEngine exporter(project);
        exporter.preparePlugins();
        exporter.seek(0.0);
        exporter.play(0.0);

        constexpr int blockSize = 512;

        for (int start = 0; start < totalSamples; start += blockSize)
        {
            const int samples = juce::jmin(blockSize, totalSamples - start);
            juce::AudioBuffer<float> block(2, samples);
            block.clear();
            float* channels[2] = { block.getWritePointer(0), block.getWritePointer(1) };
            exporter.audioDeviceIOCallbackWithContext(nullptr, 0, channels, 2, samples, {});

            for (int channel = 0; channel < 2; ++channel)
                output.copyFrom(channel, start, block, channel, 0, samples);
        }

        exporter.stop();
    }

    project.metronome.store(metronome);
    engine.preparePlugins();

    auto stream = file.withFileExtension(".wav").createOutputStream();

    if (stream == nullptr)
    {
        error = "The WAV file could not be created.";
        return false;
    }

    juce::WavAudioFormat format;
    std::unique_ptr<juce::AudioFormatWriter> writer(format.createWriterFor(
        stream.release(), sampleRate, 2, 24, {}, 0));

    if (writer == nullptr)
    {
        error = "The WAV writer could not start.";
        return false;
    }

    if (!writer->writeFromAudioSampleBuffer(output, 0, totalSamples))
    {
        error = "The WAV file could not be written.";
        return false;
    }

    error.clear();
    return true;
}

void MainComponent::addMarker()
{
    pushUndo();
    const double beat = juce::jlimit(0.0, project.lengthBeats(), engine.position());
    project.markers.push_back({ "Section " + juce::String(project.markers.size() + 1), beat });
    std::sort(project.markers.begin(), project.markers.end(),
              [](const Marker& a, const Marker& b) { return a.beat < b.beat; });
    markChanged();
}

void MainComponent::deleteClip(int trackIndex, int clipIndex)
{
    if (trackIndex < 0 || trackIndex >= static_cast<int>(project.tracks.size()))
        return;

    auto& track = *project.tracks[static_cast<size_t>(trackIndex)];

    if (clipIndex < 0 || clipIndex >= static_cast<int>(track.clips.size()))
        return;

    pushUndo();
    {
        const juce::SpinLock::ScopedLockType lock(project.structureLock);
        track.clips.erase(track.clips.begin() + clipIndex);
    }
    selectClip(trackIndex, -1);
    markChanged();
}

void MainComponent::deleteMarker(int markerIndex)
{
    if (markerIndex < 0 || markerIndex >= static_cast<int>(project.markers.size()))
        return;

    pushUndo();
    project.markers.erase(project.markers.begin() + markerIndex);
    markChanged();
}

void MainComponent::moveTrack(int trackIndex, int direction)
{
    const int target = trackIndex + direction;

    if (trackIndex < 0 || trackIndex >= static_cast<int>(project.tracks.size()) || target < 0
        || target >= static_cast<int>(project.tracks.size()))
        return;

    pushUndo();

    {
        const juce::SpinLock::ScopedLockType lock(project.structureLock);
        std::swap(project.tracks[static_cast<size_t>(trackIndex)],
                  project.tracks[static_cast<size_t>(target)]);
    }

    selectClip(target, -1);
    mixer.rebuild();
    markChanged();
}

void MainComponent::duplicateTrack(int trackIndex)
{
    if (trackIndex < 0 || trackIndex >= static_cast<int>(project.tracks.size()))
        return;

    pushUndo();
    const auto& source = *project.tracks[static_cast<size_t>(trackIndex)];
    auto copy = std::make_unique<Track>();
    copy->name = source.name + " copy";
    copy->instrument = source.instrument;
    copy->colour = source.colour;
    copy->clips = source.clips;
    copy->gain.store(source.gain.load());
    copy->pan.store(source.pan.load());
    copy->mute.store(false);
    copy->solo.store(false);
    copy->armed.store(false);
    copy->lowpass.store(source.lowpass.load());
    copy->reverbSend.store(source.reverbSend.load());
    copy->lowGain.store(source.lowGain.load());
    copy->midGain.store(source.midGain.load());
    copy->highGain.store(source.highGain.load());
    copy->drive.store(source.drive.load());
    copy->compressor.store(source.compressor.load());
    copy->delaySend.store(source.delaySend.load());
    copy->volumeAutomation = source.volumeAutomation;
    copy->panAutomation = source.panAutomation;
    copy->modRack = source.modRack;

    {
        const juce::SpinLock::ScopedLockType lock(project.structureLock);
        project.tracks.insert(project.tracks.begin() + trackIndex + 1, std::move(copy));
    }

    selectClip(trackIndex + 1, -1);
    mixer.rebuild();
    markChanged();
}

void MainComponent::deleteTrack(int trackIndex)
{
    if (trackIndex < 0 || trackIndex >= static_cast<int>(project.tracks.size()))
        return;

    if (project.tracks.size() <= 1)
    {
        showMessage("Delete track", "Keep at least one track in the session.");
        return;
    }

    engine.stop();
    pushUndo();

    {
        const juce::SpinLock::ScopedLockType lock(project.structureLock);
        project.tracks.erase(project.tracks.begin() + trackIndex);
    }

    pluginWindows.erase(trackIndex);
    selectClip(juce::jmin(trackIndex, static_cast<int>(project.tracks.size()) - 1), -1);
    mixer.rebuild();
    markChanged();
}

void MainComponent::renameTrack(int trackIndex)
{
    if (trackIndex < 0 || trackIndex >= static_cast<int>(project.tracks.size()))
        return;

    auto* window = new juce::AlertWindow("Rename track", "Track name",
                                         juce::MessageBoxIconType::NoIcon);
    window->addTextEditor("name", project.tracks[static_cast<size_t>(trackIndex)]->name);
    window->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    window->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    juce::Component::SafePointer<MainComponent> safe(this);
    window->enterModalState(true, juce::ModalCallbackFunction::create(
        [safe, window, trackIndex](int result)
        {
            if (safe != nullptr && result == 1
                && trackIndex < static_cast<int>(safe->project.tracks.size()))
            {
                auto name = window->getTextEditorContents("name").trim();

                if (name.isNotEmpty())
                {
                    safe->pushUndo();
                    safe->project.tracks[static_cast<size_t>(trackIndex)]->name = name;
                    safe->markChanged();
                }
            }

            delete window;
        }),
        true);
}

void MainComponent::resetSession()
{
    engine.stop();
    pushUndo();
    {
        const juce::SpinLock::ScopedLockType lock(project.structureLock);
        project.resetToDemo();
    }
    project.projectFile = ProjectIO::defaultProjectFile();
    rebuildAfterLoad();
    transport.refresh();
    markChanged();
}

void MainComponent::showShortcuts()
{
    showMessage("Keyboard shortcuts",
                "Space  Play / pause\n"
                "R  Start or stop recording\n"
                "M  Add a marker at the playhead\n"
                "Ctrl/Cmd+Z  Undo\n"
                "Ctrl/Cmd+Shift+Z  Redo\n"
                "Ctrl/Cmd+S  Save project\n"
                "Ctrl/Cmd+O  Open project\n"
                "Ctrl/Cmd+E  Export WAV\n"
                "Double-click a lane to draw a clip\n"
                "Double-click a clip to edit notes");
}

void MainComponent::toggleRecording()
{
    if (engine.isRecording())
    {
        engine.stopRecording();
        engine.stop();
        transport.refresh();
        return;
    }

    juce::String error;

    if (!engine.startRecording(error))
    {
        showMessage("Recording", error);
        return;
    }

    transport.refresh();
}

void MainComponent::handleRecordingResult()
{
    auto result = engine.takeRecordingResult();

    if (!result.has_value())
        return;

    double sampleRate = 44100.0;
    auto buffer = ProjectIO::decodeAudioFile(result->file, &sampleRate);

    if (buffer == nullptr || result->trackIndex < 0
        || result->trackIndex >= static_cast<int>(project.tracks.size()))
        return;

    pushUndo();

    auto& track = *project.tracks[static_cast<size_t>(result->trackIndex)];
    const double seconds = static_cast<double>(buffer->getNumSamples()) / sampleRate;
    const double beats = seconds / (60.0 / juce::jmax(20.0, project.bpm.load()));

    Clip clip;
    clip.name = "Take " + juce::String(juce::Time::getCurrentTime().formatted("%H.%M.%S"));
    clip.start = result->startBeat;
    clip.length = beats;
    clip.colour = track.colour;
    clip.audioFile = result->file;
    clip.audioBuffer = buffer;
    clip.audioSampleRate = sampleRate;

    {
        const juce::SpinLock::ScopedLockType lock(project.structureLock);
        track.clips.push_back(clip);
        project.bars.store(juce::jmax(project.bars.load(),
                                      static_cast<int>(std::ceil((clip.start + beats)
                                                                 / project.beatsPerBar.load()))));
    }

    selectClip(result->trackIndex, static_cast<int>(track.clips.size()) - 1);
    markChanged();
}

void MainComponent::pushUndo()
{
    undoStack.push_back(ProjectIO::toJson(project));

    if (undoStack.size() > 100)
        undoStack.erase(undoStack.begin());

    redoStack.clear();
    arrangement.setHistoryState(!undoStack.empty(), !redoStack.empty());
}

void MainComponent::undo()
{
    if (undoStack.empty())
        return;

    redoStack.push_back(ProjectIO::toJson(project));
    const auto json = undoStack.back();
    undoStack.pop_back();

    juce::String error;

    if (ProjectIO::applyJson(project, json, error))
    {
        rebuildAfterLoad();
        markChanged();
    }
}

void MainComponent::redo()
{
    if (redoStack.empty())
        return;

    undoStack.push_back(ProjectIO::toJson(project));
    const auto json = redoStack.back();
    redoStack.pop_back();

    juce::String error;

    if (ProjectIO::applyJson(project, json, error))
    {
        rebuildAfterLoad();
        markChanged();
    }
}

void MainComponent::markChanged()
{
    dirty = true;
    lastEdit = juce::Time::getCurrentTime();
    arrangement.repaint();
    inspector.refresh();
    pianoRoll.refresh();
    automation.refresh();
    mixer.refresh();
    repaint();
}

void MainComponent::rebuildAfterLoad()
{
    mixer.rebuild();
    arrangement.setSelection(-1, -1);
    pianoRoll.setClip(nullptr, -1);
    automation.refreshTracks();
    automation.setTrack(0);
    modulations.setTrack(0);
    projectData.syncFromProject();
    inspector.setTrack(0);
    selectClip(0, -1);
    arrangement.setHistoryState(!undoStack.empty(), !redoStack.empty());

    const auto descriptions = pluginHost.getPlugins();

    for (auto& track : project.tracks)
    {
        if (track->pluginPath.isEmpty() || track->plugin != nullptr)
            continue;

        for (const auto& description : descriptions)
        {
            if (description.fileOrIdentifier == track->pluginPath)
            {
                juce::String error;
                pluginHost.loadPlugin(*track, description, engine.getSampleRate(),
                                      engine.getBlockSize(), error);
                break;
            }
        }
    }

    engine.preparePlugins();
    resized();
    repaint();
}

void MainComponent::showPluginMenu(int trackIndex)
{
    if (trackIndex < 0 || trackIndex >= static_cast<int>(project.tracks.size()))
        return;

    auto& track = *project.tracks[static_cast<size_t>(trackIndex)];
    auto types = pluginHost.getPlugins();

    juce::PopupMenu menu;
    menu.addSectionHeader("INSERT \xc2\xb7 " + track.name);
    menu.addItem(1000, pluginHost.isScanning() ? "Scanning plug-ins..." : "Rescan plug-ins",
                 !pluginHost.isScanning());

    int itemId = 1;

    for (const auto& type : types)
    {
        if (itemId > 200)
            break;

        menu.addItem(itemId++, type.name + "  (" + type.pluginFormatName + ")", true,
                     type.fileOrIdentifier == track.pluginPath);
    }

    if (types.isEmpty() && !pluginHost.isScanning())
        menu.addItem(3000, pluginHost.getStatus(), false, false);

    if (track.plugin != nullptr)
    {
        menu.addSeparator();
        menu.addItem(2000, "Open plug-in editor");
        menu.addItem(2001, "Remove plug-in");
    }

    juce::Component::SafePointer<MainComponent> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options(), [safe, trackIndex, types](int result)
    {
        if (safe == nullptr || result == 0)
            return;

        if (result == 1000)
        {
            safe->pluginHost.startScan();
            return;
        }

        if (result == 2000)
        {
            safe->openPluginEditor(trackIndex);
            return;
        }

        if (result == 2001)
        {
            if (trackIndex < static_cast<int>(safe->project.tracks.size()))
            {
                safe->engine.stop();
                safe->pluginHost.unloadPlugin(
                    *safe->project.tracks[static_cast<size_t>(trackIndex)]);
                safe->pluginWindows.erase(trackIndex);
                safe->markChanged();
            }
            return;
        }

        if (result >= 1 && result <= types.size())
            safe->loadPlugin(trackIndex, types[result - 1]);
    });
}

void MainComponent::loadPlugin(int trackIndex, const juce::PluginDescription& description)
{
    if (trackIndex < 0 || trackIndex >= static_cast<int>(project.tracks.size()))
        return;

    engine.stop();
    juce::String error;

    if (!pluginHost.loadPlugin(*project.tracks[static_cast<size_t>(trackIndex)], description,
                              engine.getSampleRate(), engine.getBlockSize(), error))
    {
        showMessage("Plug-in failed", error);
        return;
    }

    engine.preparePlugins();
    markChanged();
    openPluginEditor(trackIndex);
}

void MainComponent::openPluginEditor(int trackIndex)
{
    if (trackIndex < 0 || trackIndex >= static_cast<int>(project.tracks.size()))
        return;

    auto& track = *project.tracks[static_cast<size_t>(trackIndex)];

    if (track.plugin == nullptr)
        return;

    if (pluginWindows.find(trackIndex) != pluginWindows.end())
    {
        pluginWindows[trackIndex]->toFront(true);
        return;
    }

    auto* editor = track.plugin->createEditorIfNeeded();

    if (editor == nullptr)
    {
        showMessage("Plug-in", "This plug-in has no editor window.");
        return;
    }

    auto window = std::make_unique<PluginWindow>(track.name + " \xc2\xb7 " + track.plugin->getName(), editor);
    auto* windowPointer = window.get();
    window->onClose = [this, trackIndex, windowPointer]
    {
        juce::ignoreUnused(windowPointer);
        juce::MessageManager::callAsync([this, trackIndex]
                                        { pluginWindows.erase(trackIndex); });
    };

    pluginWindows[trackIndex] = std::move(window);
}

void MainComponent::showEditorForSnapshot(int index)
{
    selectClip(2, 0);

    if (index == 13)
    {
        selectClip(5, -1);
        setTab(EditorTab::mixer);
        resized();
        repaint();
        return;
    }

    if (index == 12)
    {
        setTab(EditorTab::mixer);
        resized();
        inspector.setScroll(10000.0f);
        inspector.repaint();
        repaint();
        return;
    }

    if (index == 14 || index == 15)
    {
        setTab(EditorTab::modulations);
        modulations.setTrack(2);
        modulations.showDemoRack();

        if (index == 15)
            modulations.showPacks();

        resized();
        repaint();
        return;
    }

    if (index == 19)
    {
        setTab(EditorTab::projectData);
        projectData.showDemoMatchesForSnapshot();
        resized();
        repaint();
        return;
    }

    if (index == 18)
    {
        setTab(EditorTab::projectData);
        resized();
        repaint();
        return;
    }

    if (index >= 5)
    {
        setTab(EditorTab::settings);
        settingsPanel.setPageForSnapshot(index == 10 ? 5 : index == 11 ? 6 : index - 5);
        resized();
        settingsPanel.setPageForSnapshot(index == 10 ? 5 : index == 11 ? 6 : index - 5);
        settingsPanel.repaint();
        repaint();
        return;
    }

    setTab(index == 1 ? EditorTab::pianoRoll
                      : index == 2 ? EditorTab::automation
                                   : index == 3 ? EditorTab::settings : EditorTab::mixer);
    resized();

    if (index == 4)
        inspector.setScroll(420.0f);

    repaint();
}

bool MainComponent::keyPressed(const juce::KeyPress& key)
{
    if (auto* editor = dynamic_cast<juce::TextEditor*>(juce::Component::getCurrentlyFocusedComponent()))
    {
        juce::ignoreUnused(editor);
        return false;
    }

    const bool mod = key.getModifiers().isCommandDown();
    const auto character = key.getTextCharacter();

    if (mod && (character == 'z' || character == 'Z'))
    {
        if (key.getModifiers().isShiftDown())
            redo();
        else
            undo();
        return true;
    }

    if (mod && (character == 'y' || character == 'Y'))
    {
        redo();
        return true;
    }

    if (mod && (character == 's' || character == 'S'))
    {
        saveProject(false);
        return true;
    }

    if (mod && (character == 'o' || character == 'O'))
    {
        openProject();
        return true;
    }

    if (mod && (character == 'e' || character == 'E'))
    {
        exportWav();
        return true;
    }

    if (key == juce::KeyPress::spaceKey)
    {
        engine.togglePlay();
        transport.refresh();
        arrangement.repaint();
        return true;
    }

    if (key == juce::KeyPress::homeKey)
    {
        engine.rewind();
        arrangement.repaint();
        return true;
    }

    if ((character == 'r' || character == 'R') && !mod)
    {
        toggleRecording();
        return true;
    }

    if ((character == 'm' || character == 'M') && !mod)
    {
        addMarker();
        return true;
    }

    if (key == juce::KeyPress::escapeKey)
    {
        selectClip(-1, -1);
        return true;
    }

    return false;
}
} // namespace tandem
