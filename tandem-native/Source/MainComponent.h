#pragma once

#include <JuceHeader.h>
#include "AudioEngine.h"
#include "MusicBrainzClient.h"
#include "PianoRollComponent.h"
#include "PluginHost.h"
#include "ReaScriptEngine.h"
#include "Theme.h"

namespace tandem
{
class TransportBar final : public juce::Component
{
public:
    TransportBar(Project& project, AudioEngine& engine);

    void paint(juce::Graphics& g) override;
    void resized() override {}
    void mouseMove(const juce::MouseEvent& event) override;
    void mouseExit(const juce::MouseEvent& event) override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;
    void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;

    void refresh();
    void setClockText(const juce::String& text) { clockText = text; repaint(); }

    std::function<void()> onFileMenu;
    std::function<void()> onRecord;
    std::function<void()> onPlay;
    std::function<void()> onStop;
    std::function<void()> onReturnToZero;
    std::function<void()> onToggleLoop;
    std::function<void()> onToggleMetronome;
    std::function<void()> onImport;
    std::function<void()> onExport;
    std::function<void()> onOpenPreferences;
    std::function<void()> onShowShortcuts;
    std::function<void()> onRenameProject;

private:
    enum class Hit { none, rewind, play, stop, record, loop, click, import, exportWav, settings, help, projectName, tempo };

    Project& project;
    AudioEngine& engine;
    Hit hovered = Hit::none;
    Hit pressed = Hit::none;
    double tempoStart = 0.0;
    double dragStartY = 0.0;
    bool draggingTempo = false;
    juce::String clockText { "001" };

    juce::Rectangle<int> boundsFor(Hit hit) const;
    Hit hitAt(int x, int y) const;
    bool compactLayout() const { return getWidth() < 1420; }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TransportBar)
};

class ArrangementView final : public juce::Component
{
public:
    ArrangementView(Project& project, AudioEngine& engine);

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;
    void mouseMove(const juce::MouseEvent& event) override;
    void mouseExit(const juce::MouseEvent& event) override;
    void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;

    void setSelection(int trackIndex, int clipIndex);
    int getSelectedTrack() const { return selectedTrack; }
    int getSelectedClip() const { return selectedClip; }
    void setHistoryState(bool undoAvailable, bool redoAvailable);
    void setPxPerBeat(double value);
    void refresh();
    void focusSelectedClip();

    std::function<void(int, int)> onSelectClip;
    std::function<void(int, int)> onOpenClip;
    std::function<void(int)> onSelectTrack;
    std::function<void()> onBeforeEdit;
    std::function<void()> onChanged;
    std::function<void(int, int)> onDeleteClip;
    std::function<void(int)> onDeleteMarker;
    std::function<void()> onAddMarker;
    std::function<void()> onSplitClip;
    std::function<void()> onDuplicateClip;
    std::function<void()> onDeleteSelectedClip;
    std::function<void()> onAddClip;
    std::function<void()> onAddTrack;
    std::function<void()> onUndo;
    std::function<void()> onRedo;

private:
    enum class DragMode { none, seek, loop, clipMove, clipResize };
    enum class HeaderHit { none, mute, solo, arm };

    Project& project;
    AudioEngine& engine;

    int selectedTrack = -1;
    int selectedClip = -1;
    bool canUndo = false;
    bool canRedo = false;
    double scrollX = 0.0;
    double pxPerBeat = 60.0;
    double hoverX = 0.0;

    DragMode dragMode = DragMode::none;
    int dragTrack = -1;
    int dragClip = -1;
    double dragClipStart = 0.0;
    double dragClipLength = 0.0;
    double dragStartX = 0.0;
    double loopAnchor = 0.0;
    HeaderHit headerHit = HeaderHit::none;

    double beatAtX(double x) const;
    double xForBeat(double beat) const;
    juce::Rectangle<float> laneBounds(int trackIndex) const;
    juce::Rectangle<float> clipBounds(int trackIndex, int clipIndex) const;
    juce::Rectangle<int> toolbarButton(int index) const;
    int toolbarHit(int x, int y) const;
    int headerButtonAt(int trackIndex, int x, int y) const;
    int markerAt(int x) const;
    int trackAt(int y) const;
    int clipAt(int trackIndex, double x) const;
    double snapValue(double beat) const;
    juce::Colour trackColour(int trackIndex) const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ArrangementView)
};

class InspectorPanel final : public juce::Component
{
public:
    explicit InspectorPanel(Project& project);

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;
    void mouseMove(const juce::MouseEvent& event) override;
    void mouseExit(const juce::MouseEvent& event) override;
    void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;

    void setTrack(int index);
    void setClip(int clipTrackIndex, int clipIndexToUse);
    void setClipIndex(int index) { clipIndex = index; repaint(); }
    int getTrackIndex() const { return trackIndex; }
    void refresh() { repaint(); }
    void setScroll(float value) { scroll = value; repaint(); }

    std::function<void()> onBeforeEdit;
    std::function<void()> onChanged;
    std::function<void(int)> onDeleteClip;
    std::function<void()> onOpenAutomation;
    std::function<void(int)> onMoveTrack;
    std::function<void()> onDuplicateTrack;
    std::function<void()> onDeleteTrack;
    std::function<void()> onRenameTrack;
    std::function<void(int)> onPluginRequested;

private:
    enum class Target
    {
        none, volume, pan, clipGain, fadeIn, fadeOut, lowpass, reverb,
        lowGain, midGain, highGain, drive, compressor, delaySend
    };

    struct Slider
    {
        Target target = Target::none;
        juce::Rectangle<int> area;
        float minValue = 0.0f;
        float maxValue = 1.0f;
    };

    struct Layout
    {
        juce::Rectangle<int> colorBar, name, status, instrument, audioInput, armButton;
        juce::Rectangle<int> automationButton, clipCard, clipName, clipDelete;
        juce::Rectangle<int> clipFacts[3];
        juce::Rectangle<int> swatches[Colour::trackPaletteSize];
        juce::Rectangle<int> eqBand[3];
        juce::Rectangle<int> moveUp, moveDown, duplicate, deleteTrack;
        std::vector<Slider> sliders;
        int voiceTop = 0, levelTop = 0, stripTop = 0, routeTop = 0, footerTop = 0;
        int totalHeight = 0;
    };

    Project& project;
    int trackIndex = 0;
    int clipIndex = -1;
    float scroll = 0.0f;
    Target drag = Target::none;
    juce::Rectangle<int> dragArea;
    float dragMin = 0.0f;
    float dragMax = 1.0f;

    Track* track() const;
    Clip* clip() const;
    Layout computeLayout() const;
    float maxScrollFor(const Layout& layout) const;
    juce::Rectangle<int> sliderArea(const Layout& layout, Target target) const;
    void setTargetValue(Target target, float value);
    void nudgeInstrument(int direction);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(InspectorPanel)
};

class SettingsPanel final : public juce::Component
{
public:
    SettingsPanel(Project& project, AudioEngine& engine);
    ~SettingsPanel() override;

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;
    void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;
    void mouseMove(const juce::MouseEvent& event) override;

    void setPageForSnapshot(int index);

    std::function<void()> onOpenAudioSettings;
    std::function<void()> onClose;
    std::function<void()> onBeforeEdit;
    std::function<void()> onChanged;
    std::function<void()> onShowShortcuts;
    std::function<void()> onResetSession;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

class ModulationsPanel final : public juce::Component
{
public:
    explicit ModulationsPanel(Project& project);

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;
    void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;
    void mouseMove(const juce::MouseEvent& event) override;

    void setTrack(int index);
    void showDemoRack();
    void showPacks();
    void refresh() { repaint(); }

    std::function<void()> onBeforeEdit;
    std::function<void()> onChanged;

private:
    enum class View { rack, packs };
    enum class Drag { none, rate, depth, macro, routeAmount, stepBar };

    struct PackInfo
    {
        juce::String name;
        juce::String author;
        juce::String description;
        juce::String json;
        juce::File file;
        bool builtIn = false;
    };

    Project& project;
    int trackIndex = 0;
    View view = View::rack;
    int selectedDevice = 0;
    int selectedPack = 0;
    float deviceScroll = 0.0f;
    float packScroll = 0.0f;
    Drag drag = Drag::none;
    int dragIndex = -1;
    juce::Rectangle<int> dragArea;
    std::vector<PackInfo> packs;
    std::unique_ptr<juce::FileChooser> fileChooser;

    Track* track() const;
    void scanPacks();
    void addDevice(ModDeviceType type);
    void removeDevice(int index);
    void addRoute(int device, ModTarget target);
    void runPack(int index);
    void installPack();
    void openPackFolder();

    juce::Rectangle<int> deviceCardBounds(int index) const;
    juce::Rectangle<int> deviceToggleBounds(int index) const;
    juce::Rectangle<int> deviceRemoveBounds(int index) const;
    juce::Rectangle<int> routeBounds(int index) const;
    juce::Rectangle<int> routeAmountBounds(int index) const;
    juce::Rectangle<int> routeRemoveBounds(int index) const;
    juce::Rectangle<int> packBounds(int index) const;
    juce::Rectangle<int> packButtonBounds(int index) const;
    juce::Rectangle<int> sliderBounds(int which) const;
    juce::Rectangle<int> shapeBounds(int index) const;
    juce::Rectangle<int> stepBarBounds(int index) const;
    juce::Rectangle<int> addDeviceBounds() const;
    juce::Rectangle<int> bypassBounds() const;
    juce::Rectangle<int> viewRackBounds() const;
    juce::Rectangle<int> viewPacksBounds() const;
    juce::Rectangle<int> addRouteBounds() const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ModulationsPanel)
};

class ProjectDataPanel final : public juce::Component
{
public:
    explicit ProjectDataPanel(Project& project, MusicBrainzClient::Fetcher fetcher = {});
    ~ProjectDataPanel() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;
    bool keyPressed(const juce::KeyPress& key) override;

    void syncFromProject();
    void refresh();
    void showDemoMatchesForSnapshot();

    std::function<void()> onBeforeEdit;
    std::function<void()> onChanged;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ProjectDataPanel)
};

class ScriptsPanel final : public juce::Component
{
public:
    ScriptsPanel(Project& project, ReaScriptEngine& engine);
    ~ScriptsPanel() override;

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;
    void mouseMove(const juce::MouseEvent& event) override;

    void refresh() { repaint(); }
    void showAddonsForSnapshot();

    std::function<void()> onBeforeRun;
    std::function<void()> onAfterRun;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ScriptsPanel)
};

class MixerPanel final : public juce::Component
{
public:
    explicit MixerPanel(Project& project);

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;
    void mouseMove(const juce::MouseEvent& event) override;
    void mouseExit(const juce::MouseEvent& event) override;

    void setSelectedTrack(int index);
    void refresh() { repaint(); }
    void rebuild();

    std::function<void()> onBeforeEdit;
    std::function<void()> onChanged;
    std::function<void(int)> onFxRequested;
    std::function<void()> onAddTrack;
    std::function<void(int)> onSelectTrack;

private:
    enum class Drag { none, fader, pan, master };

    Project& project;
    int selectedTrack = 0;
    Drag drag = Drag::none;
    int dragTrack = -1;
    juce::Rectangle<int> dragArea;
    float dragValue = 0.0f;

    static constexpr int stripWidth = 98;

    juce::Rectangle<int> stripBounds(int index) const;
    juce::Rectangle<int> faderBounds(int index) const;
    juce::Rectangle<int> panBounds(int index) const;
    juce::Rectangle<int> masterFaderBounds() const;
    juce::Rectangle<int> addTrackBounds() const;
    int trackAtPoint(int x, int y) const;
    int buttonAtPoint(int trackIndex, int x, int y) const;
    juce::Rectangle<int> insertTagBounds(int trackIndex, int tagIndex) const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MixerPanel)
};

class AutomationPanel final : public juce::Component
{
public:
    explicit AutomationPanel(Project& project);

    void setTrack(int index);
    void refreshTracks();
    void refresh();

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseDrag(const juce::MouseEvent& event) override;
    void mouseUp(const juce::MouseEvent& event) override;

    std::function<void()> onBeforeEdit;
    std::function<void()> onChanged;
    std::function<void()> onOpenMixer;

private:
    Project& project;
    int trackIndex = 0;
    int selectedLane = -1;
    int selectedPoint = -1;
    int dragLane = -1;

    Track* getTrack() const;
    juce::Rectangle<int> metaArea(int lane) const;
    juce::Rectangle<int> graphArea(int lane) const;
    juce::Rectangle<int> rulerArea() const;
    std::vector<AutomationPoint>& pointsFor(int lane) const;
    double beatForX(int lane, double x) const;
    double xForBeat(int lane, double beat) const;
    float valueForY(int lane, double y) const;
    float yForValue(int lane, float value) const;
    int pointAt(int lane, int x, int y) const;
    void notifyChange();
};

class MainComponent final : public juce::Component,
                            private juce::Timer
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& event) override;
    void mouseMove(const juce::MouseEvent& event) override;
    void mouseExit(const juce::MouseEvent& event) override;
    bool keyPressed(const juce::KeyPress& key) override;
    void parentHierarchyChanged() override;

    // Used by the off-screen build check to render each editor tab.
    void showEditorForSnapshot(int index);
    bool writeMixToWav(const juce::File& file, juce::String& error);

private:
    enum class EditorTab { mixer, pianoRoll, automation, settings, modulations, scripts, projectData };

    void timerCallback() override;
    void openPreferences();
    void showFileMenu();
    void renameProject();
    void saveProject(bool saveAs);
    void openProject();
    void exportWav();
    void addMarker();
    void deleteClip(int trackIndex, int clipIndex);
    void deleteMarker(int markerIndex);
    void moveTrack(int trackIndex, int direction);
    void duplicateTrack(int trackIndex);
    void deleteTrack(int trackIndex);
    void renameTrack(int trackIndex);
    void resetSession();
    void showShortcuts();
    void refreshAfterScript();
    void toggleRecording();
    void handleRecordingResult();
    void pushUndo();
    void undo();
    void redo();
    void markChanged();
    void rebuildAfterLoad();
    void selectClip(int trackIndex, int clipIndex);
    void setTab(EditorTab newTab);
    void showPluginMenu(int trackIndex);
    void loadPlugin(int trackIndex, const juce::PluginDescription& description, bool forInstrument,
                    bool useAra = false);
    void removePlugin(int trackIndex, bool forInstrument);
    void openPluginEditor(int trackIndex, bool forInstrument);
    void closePluginEditor(int trackIndex, bool forInstrument);
    void closeAllPluginEditors();
    void loadMissingPlugins();
    static int pluginWindowKey(int trackIndex, bool forInstrument)
    {
        return trackIndex * 2 + (forInstrument ? 0 : 1);
    }
    void updateStatus();
    juce::String clockText() const;

    Project project;
    AudioEngine engine { project };
    PluginHost pluginHost;
    ReaScriptEngine reaScripts { project };
    LookAndFeel lookAndFeel;

    TransportBar transport { project, engine };
    ArrangementView arrangement { project, engine };
    MixerPanel mixer { project };
    InspectorPanel inspector { project };
    PianoRollComponent pianoRoll { project };
    AutomationPanel automation { project };
    SettingsPanel settingsPanel { project, engine };
    ModulationsPanel modulations { project };
    ProjectDataPanel projectData { project };
    ScriptsPanel scripts { project, reaScripts };

    EditorTab tab = EditorTab::mixer;
    std::vector<juce::String> undoStack;
    std::vector<juce::String> redoStack;
    std::unique_ptr<juce::FileChooser> fileChooser;
    std::map<int, std::unique_ptr<juce::DocumentWindow>> pluginWindows;
    juce::String deviceError;
    juce::String statusText;
    juce::Time lastEdit;
    bool dirty = false;
    int hoveredTab = -1;

    juce::Rectangle<int> tabBounds(int index) const;
    int dockHeight() const;
    juce::Rectangle<int> dockBounds() const;
    juce::Rectangle<int> inspectorBounds() const;
    juce::Rectangle<int> arrangementBounds() const;
    juce::Rectangle<int> contentBounds() const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MainComponent)
};
} // namespace tandem
