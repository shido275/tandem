#include "MainComponent.h"
#include "PreferencesComponent.h"
#include "ProjectIO.h"
#include "ProjectImport.h"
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
    addChildComponent(scripts);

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
            clip.id = juce::Uuid().toString();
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
        track->colour = Colour::trackPalette[project.tracks.size() % Colour::trackPaletteSize];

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
        clip.id = juce::Uuid().toString();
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
        right.id = juce::Uuid().toString();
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
        copy.id = juce::Uuid().toString();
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
    inspector.onPluginRequested = [this](int trackIndex) { showPluginMenu(trackIndex); };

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

    reaScripts.setHost({
        [this]
        {
            return engine.position() * 60.0 / juce::jmax(20.0, project.bpm.load());
        },
        [this](double seconds)
        {
            engine.seek(seconds * juce::jmax(20.0, project.bpm.load()) / 60.0);
            transport.refresh();
            arrangement.repaint();
        },
        [this] { return engine.isPlaying() ? 1 : 0; },
        [this]
        {
            engine.play(engine.position());
            transport.refresh();
            arrangement.repaint();
        },
        [this]
        {
            engine.togglePlay();
            transport.refresh();
            arrangement.repaint();
        },
        [this]
        {
            engine.stop();
            transport.refresh();
            arrangement.repaint();
        },
        [this] { dirty = false; },
        [this](const juce::String& title,
               const juce::StringArray& captions,
               const juce::StringArray& initialValues,
               juce::StringArray& values)
        {
            const int count = captions.size();

            if (count <= 0)
                return false;

            juce::AlertWindow window(title.isNotEmpty() ? title : "Script input",
                                     "Enter values for the script.",
                                     juce::MessageBoxIconType::NoIcon,
                                     this);

            for (int index = 0; index < count; ++index)
            {
                juce::String caption = captions[index];
                const bool password = caption.startsWithChar('*');

                if (password)
                    caption = caption.substring(1);

                if (caption.isEmpty())
                    caption = "Value " + juce::String(index + 1);

                window.addTextEditor("input" + juce::String(index),
                                     initialValues[index],
                                     caption,
                                     password);
            }

            window.addButton("OK", 1, juce::KeyPress(juce::KeyPress::returnKey));
            window.addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

            if (window.runModalLoop() != 1)
                return false;

            values.clear();

            for (int index = 0; index < count; ++index)
                values.add(window.getTextEditorContents("input" + juce::String(index)));

            return true;
        }
    });

    scripts.onBeforeRun = [this]
    {
        pushUndo();
        engine.stop();
        closeAllPluginEditors();
    };
    scripts.onAfterRun = [this] { refreshAfterScript(); };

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
    engine.stop();

    for (auto& track : project.tracks)
        pluginHost.unloadAll(*track);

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

    if (tab == EditorTab::modulations || tab == EditorTab::scripts)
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
    const int widths[7] = { 88, 138, 128, 96, 118, 96, 126 };
    int x = dockBounds().getX();

    for (int tabIndex = 0; tabIndex < index; ++tabIndex)
        x += widths[tabIndex];

    return { x, dockBounds().getY(), widths[index], ui::dockTabsHeight };
}

void MainComponent::paint(juce::Graphics& g)
{
    g.setGradientFill(juce::ColourGradient(Colour::bg, 0.0f, 0.0f,
                                           Colour::well, 0.0f,
                                           static_cast<float>(getHeight()), false));
    g.fillAll();

    // Dock tab strip.
    const auto tabs = dockBounds().withHeight(ui::dockTabsHeight);
    g.setGradientFill(juce::ColourGradient(Colour::panel, 0.0f,
                                           static_cast<float>(tabs.getY()),
                                           Colour::well, 0.0f,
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
                             : tab == EditorTab::modulations ? 4
                             : tab == EditorTab::scripts ? 5 : 6;

    for (int index = 0; index < 7; ++index)
    {
        auto area = tabBounds(index);
        const bool active = index == activeIndex;
        const bool hover = index == hoveredTab;

        if (active)
        {
            g.setColour(Colour::accent.withAlpha(0.055f));
            g.fillRect(area);
            g.setColour(Colour::accent);
            g.fillRect(area.getX() + 12, area.getBottom() - 2, area.getWidth() - 24, 2);
        }
        else if (hover)
        {
            g.setColour(Colour::panelHigh.withAlpha(0.45f));
            g.fillRect(area);
        }

        g.setColour(Colour::lineSoft);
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
            icon = ui::Icon::script;
        else if (index == 6)
            icon = ui::Icon::note;

        const auto colour = active ? Colour::accent
                                   : (hover ? Colour::textSoft : Colour::dim);
        ui::drawIcon(g, icon, juce::Rectangle<float>(static_cast<float>(area.getX() + 14),
                                                     static_cast<float>(area.getY() + 12), 14.0f, 14.0f),
                     colour, 1.2f);
        g.setColour(colour);
        g.setFont(ui::mono(7.0f));
        const char* labels[7] = { "MIXER", "PIANO ROLL", "AUTOMATION", "SETTINGS",
                                  "MODULATIONS", "SCRIPTS", "PROJECT DATA" };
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
                    g.setColour(Colour::line);
                    g.fillRect(area.getX() + 89, area.getY() + 12, 1, 13);
                    g.setColour(Colour::dim);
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
    g.setColour(Colour::dim);
    g.setFont(ui::mono(6.0f));
    g.drawText(statusText, tabs.getRight() - 228, tabs.getY(), 216, tabs.getHeight(),
               juce::Justification::centredLeft, true);

    // The studio backdrop behind the arrangement.
    g.setColour(Colour::backdrop);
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
    scripts.setBounds(content);
}

void MainComponent::mouseDown(const juce::MouseEvent& event)
{
    if (!dockBounds().withHeight(ui::dockTabsHeight).contains(event.getPosition()))
        return;

    for (int index = 0; index < 7; ++index)
    {
        if (!tabBounds(index).contains(event.getPosition()))
            continue;

        setTab(index == 0 ? EditorTab::mixer : index == 1 ? EditorTab::pianoRoll
                         : index == 2 ? EditorTab::automation
                         : index == 3 ? EditorTab::settings
                         : index == 4 ? EditorTab::modulations
                         : index == 5 ? EditorTab::scripts : EditorTab::projectData);
        return;
    }
}

void MainComponent::mouseMove(const juce::MouseEvent& event)
{
    int hovered = -1;

    for (int index = 0; index < 7; ++index)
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
    if (reaScripts.isExecutingScript())
        return;

    if (reaScripts.hasDeferredCallbacks())
    {
        reaScripts.runDeferredCallbacks();

        if (reaScripts.wasProjectModified())
        {
            reaScripts.resetModified();
            refreshAfterScript();
        }

        if (tab == EditorTab::scripts)
            scripts.refresh();
    }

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

    if (tab == EditorTab::scripts)
        scripts.refresh();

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
    scripts.setVisible(tab == EditorTab::scripts);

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

    if (tab == EditorTab::scripts)
        scripts.refresh();

    if (tab == EditorTab::projectData)
        projectData.syncFromProject();

    resized();
    repaint();
}

void MainComponent::selectClip(int trackIndex, int clipIndex)
{
    {
        const juce::SpinLock::ScopedLockType lock(project.structureLock);

        for (auto& track : project.tracks)
        {
            track->selected.store(false);

            for (auto& clip : track->clips)
                clip.selected = false;
        }

        if (trackIndex >= 0 && trackIndex < static_cast<int>(project.tracks.size()))
        {
            auto& track = *project.tracks[static_cast<size_t>(trackIndex)];
            track.selected.store(true);

            if (clipIndex >= 0 && clipIndex < static_cast<int>(track.clips.size()))
                track.clips[static_cast<size_t>(clipIndex)].selected = true;
        }
    }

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
        "Open project", juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
        ProjectImport::fileChooserPattern());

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
        safe->closeAllPluginEditors();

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
    project.ensureMarkerIds();
    const int markerId = project.nextMarkerId();
    project.markers.push_back(
        { "Section " + juce::String(project.markers.size() + 1), beat, markerId });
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
    closeAllPluginEditors();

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
    closeAllPluginEditors();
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
    copy->extState = source.extState;
    copy->pluginPath = source.pluginPath;
    copy->pluginIdentifier = source.pluginIdentifier;
    copy->pluginName = source.pluginName;
    copy->pluginAra = source.pluginAra;
    copy->pluginState = source.plugin != nullptr ? PluginHost::captureState(*source.plugin)
                                                 : source.pluginState;
    copy->instrumentPluginPath = source.instrumentPluginPath;
    copy->instrumentPluginIdentifier = source.instrumentPluginIdentifier;
    copy->instrumentPluginName = source.instrumentPluginName;
    copy->instrumentPluginAra = source.instrumentPluginAra;
    copy->instrumentPluginState = source.instrumentPlugin != nullptr
                                      ? PluginHost::captureState(*source.instrumentPlugin)
                                      : source.instrumentPluginState;

    {
        const juce::SpinLock::ScopedLockType lock(project.structureLock);
        project.tracks.insert(project.tracks.begin() + trackIndex + 1, std::move(copy));
    }

    loadMissingPlugins();
    engine.preparePlugins();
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
    closeAllPluginEditors();
    pushUndo();

    {
        const juce::SpinLock::ScopedLockType lock(project.structureLock);
        project.tracks.erase(project.tracks.begin() + trackIndex);
    }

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

void MainComponent::refreshAfterScript()
{
    const int selectedTrack = arrangement.getSelectedTrack();
    const int selectedClipIndex = arrangement.getSelectedClip();

    if (project.tracks.empty())
    {
        selectClip(-1, -1);
    }
    else if (selectedTrack < 0 || selectedTrack >= static_cast<int>(project.tracks.size()))
    {
        selectClip(static_cast<int>(project.tracks.size()) - 1, -1);
    }
    else
    {
        auto& track = *project.tracks[static_cast<size_t>(selectedTrack)];

        if (selectedClipIndex >= static_cast<int>(track.clips.size()))
            selectClip(selectedTrack, -1);
        else
        {
            inspector.refresh();
            pianoRoll.refresh();
            mixer.setSelectedTrack(selectedTrack);
        }
    }

    engine.preparePlugins();
    mixer.rebuild();
    automation.refreshTracks();
    modulations.refresh();
    projectData.syncFromProject();
    transport.refresh();
    arrangement.repaint();
    markChanged();
}

void MainComponent::resetSession()
{
    engine.stop();
    closeAllPluginEditors();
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
    clip.id = juce::Uuid().toString();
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

    engine.stop();
    closeAllPluginEditors();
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

    engine.stop();
    closeAllPluginEditors();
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
    // Keep ARA documents in step with clip edits, tempo and meter changes.
    pluginHost.refreshAraInstances(project, engine.getSampleRate(), engine.getBlockSize());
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
    closeAllPluginEditors();
    mixer.rebuild();
    arrangement.setSelection(-1, -1);
    pianoRoll.setClip(nullptr, -1);
    automation.refreshTracks();
    automation.setTrack(0);
    modulations.setTrack(0);
    projectData.syncFromProject();
    inspector.setTrack(0);
    loadMissingPlugins();
    selectClip(0, -1);
    arrangement.setHistoryState(!undoStack.empty(), !redoStack.empty());
    resized();
    repaint();
}

void MainComponent::loadMissingPlugins()
{
    const auto descriptions = pluginHost.getPlugins();

    auto findDescription = [&descriptions](const juce::String& identifier,
                                           const juce::String& path)
        -> const juce::PluginDescription*
    {
        for (const auto& description : descriptions)
        {
            if (identifier.isNotEmpty()
                && (description.matchesIdentifierString(identifier)
                    || description.createIdentifierString() == identifier))
                return &description;

            if (path.isNotEmpty() && description.fileOrIdentifier == path)
                return &description;
        }

        return nullptr;
    };

    for (auto& track : project.tracks)
    {
        const bool isAudioTrack = track->instrument.equalsIgnoreCase("Audio");

        if (!isAudioTrack && track->instrumentPlugin == nullptr
            && (track->instrumentPluginIdentifier.isNotEmpty()
                || track->instrumentPluginPath.isNotEmpty()))
        {
            if (const auto* description = findDescription(track->instrumentPluginIdentifier,
                                                           track->instrumentPluginPath))
            {
                const auto savedState = track->instrumentPluginState;
                juce::String error;

                if (pluginHost.loadPlugin(*track, *description, true, engine.getSampleRate(),
                                          engine.getBlockSize(), error, track->instrumentPluginAra,
                                          project.bpm.load(), project.beatsPerBar.load(), track->name))
                {
                    if (track->instrumentPlugin != nullptr && savedState.isNotEmpty())
                    {
                        PluginHost::restoreState(*track->instrumentPlugin, savedState);
                        track->instrumentPluginState = savedState;
                    }
                }
            }
        }

        if (track->plugin == nullptr
            && (track->pluginIdentifier.isNotEmpty() || track->pluginPath.isNotEmpty()))
        {
            if (const auto* description = findDescription(track->pluginIdentifier, track->pluginPath))
            {
                const auto savedState = track->pluginState;
                juce::String error;

                if (pluginHost.loadPlugin(*track, *description, false, engine.getSampleRate(),
                                          engine.getBlockSize(), error, track->pluginAra,
                                          project.bpm.load(), project.beatsPerBar.load(), track->name))
                {
                    if (track->plugin != nullptr && savedState.isNotEmpty())
                    {
                        PluginHost::restoreState(*track->plugin, savedState);
                        track->pluginState = savedState;
                    }
                }
            }
        }
    }

    engine.preparePlugins();
}

void MainComponent::showPluginMenu(int trackIndex)
{
    if (trackIndex < 0 || trackIndex >= static_cast<int>(project.tracks.size()))
        return;

    auto& track = *project.tracks[static_cast<size_t>(trackIndex)];
    const bool isAudioTrack = track.instrument.equalsIgnoreCase("Audio");
    const auto types = pluginHost.getPlugins();
    constexpr int instrumentBase = 1;
    constexpr int effectBase = 1000;
    constexpr int maxPerType = 900;
    constexpr int rescanId = 5000;
    constexpr int openInstrumentId = 5001;
    constexpr int removeInstrumentId = 5002;
    constexpr int openEffectId = 5003;
    constexpr int removeEffectId = 5004;
    constexpr int hiddenInstrumentsId = 5005;
    constexpr int hiddenEffectsId = 5006;
    constexpr int statusId = 5007;
    constexpr int aaxBase = 20000;

    struct MenuEntry
    {
        juce::PluginDescription description;
        bool useAra = false;
        juce::String label;
    };

    struct AaxEntry
    {
        juce::String aaxName;
        juce::PluginDescription description;
    };

    juce::Array<MenuEntry> instrumentTypes;
    juce::Array<MenuEntry> effectTypes;

    auto addEntries = [&](juce::Array<MenuEntry>& target, const juce::PluginDescription& type,
                          bool allowAra)
    {
        if (target.size() >= maxPerType)
            return;

        target.add({ type, false, type.name + "  (" + type.pluginFormatName + ")" });

        if (allowAra && type.hasARAExtension && target.size() < maxPerType)
            target.add({ type, true,
                         type.name + "  (" + type.pluginFormatName + ", ARA)" });
    };

    for (const auto& type : types)
    {
        if (type.isInstrument)
        {
            if (!isAudioTrack)
                addEntries(instrumentTypes, type, false);
        }
        else
        {
            addEntries(effectTypes, type, isAudioTrack);
        }
    }

    juce::Array<AaxEntry> aaxEntries;

    for (const auto& companion : pluginHost.getAaxCompanions())
    {
        if (isAudioTrack && companion.description.isInstrument)
            continue;

        aaxEntries.add({ companion.aaxName, companion.description });
    }

    juce::PopupMenu menu;
    menu.addSectionHeader("PLUG-INS \xc2\xb7 " + track.name);
    menu.addItem(rescanId, pluginHost.isScanning() ? "Scanning plug-ins..." : "Rescan plug-ins",
                 !pluginHost.isScanning());

    if (!isAudioTrack)
    {
        juce::PopupMenu instrumentMenu;

        for (int index = 0; index < instrumentTypes.size(); ++index)
        {
            const auto& entry = instrumentTypes.getReference(index);
            const auto& type = entry.description;
            const bool current =
                track.instrumentPluginIdentifier.isNotEmpty()
                    ? (type.matchesIdentifierString(track.instrumentPluginIdentifier)
                       && track.instrumentPluginAra == entry.useAra)
                    : (type.fileOrIdentifier == track.instrumentPluginPath
                       && track.instrumentPluginAra == entry.useAra);
            instrumentMenu.addItem(instrumentBase + index, entry.label, true, current);
        }

        if (instrumentTypes.isEmpty())
            instrumentMenu.addItem(statusId,
                                   pluginHost.isScanning() ? "Scanning..."
                                                           : "No instrument plug-ins found",
                                   false, false);
        else if (instrumentTypes.size() == maxPerType)
            instrumentMenu.addItem(hiddenInstrumentsId, "More plug-ins are not shown", false, false);

        menu.addSubMenu("Instrument plug-ins", instrumentMenu);
    }

    {
        juce::PopupMenu effectMenu;

        for (int index = 0; index < effectTypes.size(); ++index)
        {
            const auto& entry = effectTypes.getReference(index);
            const auto& type = entry.description;
            const bool current =
                track.pluginIdentifier.isNotEmpty()
                    ? (type.matchesIdentifierString(track.pluginIdentifier)
                       && track.pluginAra == entry.useAra)
                    : (type.fileOrIdentifier == track.pluginPath
                       && track.pluginAra == entry.useAra);
            effectMenu.addItem(effectBase + index, entry.label, true, current);
        }

        if (effectTypes.isEmpty())
            effectMenu.addItem(statusId,
                               pluginHost.isScanning() ? "Scanning..." : "No effect plug-ins found",
                               false, false);
        else if (effectTypes.size() == maxPerType)
            effectMenu.addItem(hiddenEffectsId, "More plug-ins are not shown", false, false);

        menu.addSubMenu("Insert effects", effectMenu);
    }

    if (!aaxEntries.isEmpty())
    {
        juce::PopupMenu aaxMenu;

        for (int index = 0; index < aaxEntries.size(); ++index)
        {
            const auto& entry = aaxEntries.getReference(index);
            const auto& type = entry.description;
            aaxMenu.addItem(aaxBase + index,
                            entry.aaxName + "  \xe2\x86\x92  " + type.name + "  ("
                                + type.pluginFormatName + ")");
        }

        menu.addSubMenu("AAX plug-ins (installed VST3/AU/CLAP version)", aaxMenu);
    }

    if (track.instrumentPlugin != nullptr || track.plugin != nullptr)
    {
        menu.addSeparator();

        if (track.instrumentPlugin != nullptr)
        {
            menu.addItem(openInstrumentId,
                         "Open instrument editor \xc2\xb7 " + track.instrumentPlugin->getName());
            menu.addItem(removeInstrumentId,
                         "Remove instrument \xc2\xb7 " + track.instrumentPlugin->getName());
        }

        if (track.plugin != nullptr)
        {
            menu.addItem(openEffectId, "Open effect editor \xc2\xb7 " + track.plugin->getName());
            menu.addItem(removeEffectId, "Remove effect \xc2\xb7 " + track.plugin->getName());
        }
    }

    if (types.isEmpty() && !pluginHost.isScanning())
        menu.addItem(statusId, pluginHost.getStatus(), false, false);

    juce::Component::SafePointer<MainComponent> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options(),
                       [safe, trackIndex, instrumentTypes, effectTypes, aaxEntries,
                        rescanId, openInstrumentId, removeInstrumentId, openEffectId,
                        removeEffectId, instrumentBase, effectBase, aaxBase](int result)
    {
        if (safe == nullptr || result == 0)
            return;

        if (result == rescanId)
        {
            safe->pluginHost.startScan();
            return;
        }

        if (result == openInstrumentId)
        {
            safe->openPluginEditor(trackIndex, true);
            return;
        }

        if (result == removeInstrumentId)
        {
            safe->removePlugin(trackIndex, true);
            return;
        }

        if (result == openEffectId)
        {
            safe->openPluginEditor(trackIndex, false);
            return;
        }

        if (result == removeEffectId)
        {
            safe->removePlugin(trackIndex, false);
            return;
        }

        if (result >= instrumentBase && result < instrumentBase + instrumentTypes.size())
        {
            const auto& entry = instrumentTypes.getReference(result - instrumentBase);
            safe->loadPlugin(trackIndex, entry.description, true, entry.useAra);
            return;
        }

        if (result >= effectBase && result < effectBase + effectTypes.size())
        {
            const auto& entry = effectTypes.getReference(result - effectBase);
            safe->loadPlugin(trackIndex, entry.description, false, entry.useAra);
            return;
        }

        if (result >= aaxBase && result < aaxBase + aaxEntries.size())
        {
            const auto& description = aaxEntries.getReference(result - aaxBase).description;
            safe->loadPlugin(trackIndex, description, description.isInstrument);
            return;
        }
    });
}

void MainComponent::loadPlugin(int trackIndex, const juce::PluginDescription& description,
                               bool forInstrument, bool useAra)
{
    if (forInstrument)
        useAra = false;

    if (trackIndex < 0 || trackIndex >= static_cast<int>(project.tracks.size()))
        return;

    auto& track = *project.tracks[static_cast<size_t>(trackIndex)];

    if (forInstrument && track.instrument.equalsIgnoreCase("Audio"))
    {
        showMessage("Instrument plug-in", "Audio tracks can host effect plug-ins only.");
        return;
    }

    engine.stop();
    closePluginEditor(trackIndex, forInstrument);
    juce::String error;

    if (!pluginHost.loadPlugin(track, description, forInstrument, engine.getSampleRate(),
                               engine.getBlockSize(), error, useAra, project.bpm.load(),
                               project.beatsPerBar.load(), track.name))
    {
        showMessage("Plug-in failed", error);
        return;
    }

    engine.preparePlugins();
    markChanged();
    openPluginEditor(trackIndex, forInstrument);
}

void MainComponent::removePlugin(int trackIndex, bool forInstrument)
{
    if (trackIndex < 0 || trackIndex >= static_cast<int>(project.tracks.size()))
        return;

    engine.stop();
    closePluginEditor(trackIndex, forInstrument);
    pluginHost.unloadPlugin(*project.tracks[static_cast<size_t>(trackIndex)], forInstrument);
    engine.preparePlugins();
    markChanged();
}

void MainComponent::openPluginEditor(int trackIndex, bool forInstrument)
{
    if (trackIndex < 0 || trackIndex >= static_cast<int>(project.tracks.size()))
        return;

    auto& track = *project.tracks[static_cast<size_t>(trackIndex)];
    auto& instance = forInstrument ? track.instrumentPlugin : track.plugin;

    if (instance == nullptr)
        return;

    const int key = pluginWindowKey(trackIndex, forInstrument);

    if (pluginWindows.find(key) != pluginWindows.end())
    {
        pluginWindows[key]->toFront(true);
        return;
    }

    auto* editor = instance->createEditorIfNeeded();

    if (editor == nullptr)
    {
        showMessage("Plug-in", "This plug-in has no editor window.");
        return;
    }

    auto window = std::make_unique<PluginWindow>(track.name + " \xc2\xb7 " + instance->getName(),
                                                 editor);
    window->onClose = [this, key]
    {
        juce::MessageManager::callAsync([this, key] { pluginWindows.erase(key); });
    };

    pluginWindows[key] = std::move(window);
}

void MainComponent::closePluginEditor(int trackIndex, bool forInstrument)
{
    pluginWindows.erase(pluginWindowKey(trackIndex, forInstrument));
}

void MainComponent::closeAllPluginEditors()
{
    pluginWindows.clear();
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

    if (index == 16 || index == 17)
    {
        setTab(EditorTab::scripts);

        if (index == 17)
            scripts.showAddonsForSnapshot();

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
