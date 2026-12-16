#include "MainComponent.h"
#include "ProjectIO.h"
#include "UiKit.h"

namespace tandem
{
using ui::Icon;

namespace
{
constexpr int headerHeight = 47;
constexpr int footerHeight = 39;
constexpr int pageHeadHeight = 67;

enum class Page
{
    audioDevices, audioDriver, audioPlayback, audioProfiles, audioConfig, audioSync,
    midiDevices, midiPlayback, midiInstruments, midiControl, midiDrummap,
    fileFolders, fileAudioData, fileVst, fileInit, fileAdvanced,
    projectRecord, projectMidi, projectMetronome, projectAudiosnap, projectClock, projectSurround,
    display, themes, colors, nudge, snap, editing, keyboard, meter, analytics
};

enum class Action
{
    none, advanced, basic, bars, snap, clickSound, clickLevel, accent, density, wallpaper,
    defaultColor, nudge, newClipBeats, splitFade, tickResolution, baseOctave, showAutomation,
    defaultPreset, limiter, suspend, autosave, autosaveSeconds, metronomePlayback,
    metronomeRecord, metronomeAccent, exportRate, exportDepth, openAudioSettings,
    openShortcuts, resetSession, resetPage, cancel, apply, ok
};

struct PageDef
{
    Page page;
    const char* label;
    const char* summary;
    bool advanced;
};

struct GroupDef
{
    const char* label;
    std::vector<PageDef> pages;
};

const std::vector<GroupDef>& groups()
{
    static const std::vector<GroupDef> data = {
        { "Audio",
          { { Page::audioDevices, "Devices",
              "Audio driver and the devices used for playback and recording.", false },
            { Page::audioDriver, "Driver Settings",
              "Timing masters, mixing engine and the master bus limiter.", false },
            { Page::audioPlayback, "Playback and Recording",
              "How the audio engine behaves during playback and recording.", false },
            { Page::audioProfiles, "Audio Profiles",
              "The active audio profile and its live engine values.", true },
            { Page::audioConfig, "Configuration File",
              "The audio configuration Tandem uses on this computer.", true },
            { Page::audioSync, "Sync and Caching",
              "Buffering, latency and offline rendering.", true } } },
        { "MIDI",
          { { Page::midiDevices, "Devices", "MIDI inputs and outputs that Tandem can use.", false },
            { Page::midiPlayback, "Playback and Recording",
              "MIDI recording filters and playback options.", false },
            { Page::midiInstruments, "Instruments",
              "The instrument that new instrument tracks start with.", false },
            { Page::midiControl, "Control Surfaces", "Hardware controllers connected to Tandem.",
              false },
            { Page::midiDrummap, "Drum Map Manager",
              "The drum map that the drum instrument follows.", true } } },
        { "File",
          { { Page::fileFolders, "Folder Locations",
              "Where Tandem keeps sessions, audio and exports.", false },
            { Page::fileAudioData, "Audio Data",
              "Render format for WAV export and the recorded take format.", false },
            { Page::fileVst, "VST Settings",
              "Plug-in hosting and the built-in instrument list.", false },
            { Page::fileInit, "Initialization File", "Storage names used by this build.", true },
            { Page::fileAdvanced, "Advanced", "Autosave timing and local session data.", true } } },
        { "Project",
          { { Page::projectRecord, "Record",
              "Recording mode and the length of the arrangement.", false },
            { Page::projectMidi, "MIDI", "Tempo and time signature of the open project.", false },
            { Page::projectMetronome, "Metronome",
              "Click sound, level and when the metronome plays.", false },
            { Page::projectAudiosnap, "AudioSnap", "Time stretching of audio clips.", false },
            { Page::projectClock, "Clock", "Clock source and tick resolution.", true },
            { Page::projectSurround, "Surround", "Output channel format.", true } } },
        { "Customization",
          { { Page::display, "Display", "Note naming, automation overlay and language.", false },
            { Page::themes, "Themes",
              "Accent color, density and background of the workstation.", false },
            { Page::colors, "Colors", "Default color for new tracks.", true },
            { Page::nudge, "Nudge", "How far the N keys move the selected clip.", true },
            { Page::snap, "Snap to Grid",
              "Grid unit used by clips, notes and the timeline.", true },
            { Page::editing, "Editing", "New clip length and the fade made by a split.", true },
            { Page::keyboard, "Keyboard Shortcuts",
              "Shortcut reference for the workstation.", true },
            { Page::meter, "Audio Meter", "Scale of the channel and master meters.", true },
            { Page::analytics, "Analytics", "Usage data collection.", false } } }
    };
    return data;
}

const PageDef& defFor(Page page)
{
    for (const auto& group : groups())
        for (const auto& def : group.pages)
            if (def.page == page)
                return def;

    return groups()[4].pages[1];
}

juce::String groupLabelFor(Page page)
{
    for (const auto& group : groups())
        for (const auto& def : group.pages)
            if (def.page == page)
                return group.label;

    return {};
}

const juce::String& dot()
{
    static const juce::String value = juce::String::fromUTF8(" \xc2\xb7 ");
    return value;
}

float monoW(const juce::String& text, float size)
{
    return static_cast<float>(text.length()) * size * 0.6f;
}

float sansW(const juce::String& text, float size)
{
    return static_cast<float>(text.length()) * size * 0.52f;
}

const char* const accentLabels[4] = { "Mint", "Sky", "Amber", "Violet" };
const juce::Colour accentColours[4] = { juce::Colour(0xff68ddc5), juce::Colour(0xff86a8ff),
                                        juce::Colour(0xfff0b35f), juce::Colour(0xffc49bff) };
const char* const colorLabels[8] = { "Sky", "Mint", "Amber", "Violet",
                                     "Rose", "Lime", "Cyan", "Slate" };
const juce::Colour colorValues[8] = {
    juce::Colour(0xff7ea2ff), juce::Colour(0xff68ddc5), juce::Colour(0xfff0b35f),
    juce::Colour(0xffc49bff), juce::Colour(0xfff0718c), juce::Colour(0xff8fd16a),
    juce::Colour(0xff5fc7e8), juce::Colour(0xffb9c2cc)
};
const char* const presetOptionLabels[5] = { "Drum Machine", "Sub Bass", "Night Keys",
                                            "Glass Lead", "Air Pad" };

struct Prefs
{
    int accent = 0;
    int density = 0;
    int wallpaper = 0;
    int defaultColor = 0;
    int nudge = 0;
    int newClip = 2;
    int splitFade = 5;
    int tickRes = 2;
    int baseOctave = 1;
    int defaultPreset = 2;
    int exportRate = 0;
    int exportDepth = 0;
    bool showAutomation = true;
    bool autosave = true;
    bool limiter = true;
    bool suspendWhenHidden = false;
    bool metronomePlayback = true;
    bool metronomeRecord = true;
    bool metronomeAccent = true;
    double autosaveSeconds = 1.0;

    bool operator==(const Prefs& o) const
    {
        return accent == o.accent && density == o.density && wallpaper == o.wallpaper
               && defaultColor == o.defaultColor && nudge == o.nudge && newClip == o.newClip
               && splitFade == o.splitFade && tickRes == o.tickRes
               && baseOctave == o.baseOctave && defaultPreset == o.defaultPreset
               && exportRate == o.exportRate && exportDepth == o.exportDepth
               && showAutomation == o.showAutomation && autosave == o.autosave
               && limiter == o.limiter && suspendWhenHidden == o.suspendWhenHidden
               && metronomePlayback == o.metronomePlayback
               && metronomeRecord == o.metronomeRecord
               && metronomeAccent == o.metronomeAccent
               && std::abs(autosaveSeconds - o.autosaveSeconds) < 0.001;
    }

    bool operator!=(const Prefs& o) const { return !(*this == o); }
};

enum class RowType
{
    section, info, toggle, segment, slider, select, swatches, note, actions, buttonRow
};

struct RowButton
{
    juce::String label;
    Action action = Action::none;
    bool danger = false;
    bool primary = false;
    juce::String icon;
};

struct Row
{
    RowType type = RowType::info;
    juce::String label;
    juce::String hint;
    juce::String value;
    juce::String text;
    std::vector<juce::String> options;
    int active = 0;
    Action action = Action::none;
    float minValue = 0.0f;
    float maxValue = 1.0f;
    float number = 0.0f;
    bool flag = false;
    bool disabled = false;
    int swatchKind = 0;
    std::vector<RowButton> buttons;
};

struct PlacedRow
{
    Row row;
    int y = 0;
    int height = 0;
    juce::Rectangle<int> control;
    std::vector<juce::Rectangle<int>> options;
    std::vector<juce::Rectangle<int>> swatches;
    std::vector<juce::Rectangle<int>> buttons;
};
} // namespace

struct SettingsPanel::Impl
{
    Impl(SettingsPanel& ownerToUse, Project& projectToUse, AudioEngine& engineToUse)
        : owner(ownerToUse), project(projectToUse), engine(engineToUse)
    {
        juce::PropertiesFile::Options options;
        options.applicationName = "Tandem";
        options.filenameSuffix = "settings";
        options.folderName = "Tandem";
        options.osxLibrarySubFolder = "Application Support";
        storage = std::make_unique<juce::PropertiesFile>(options);
        loadPrefs();
    }

    SettingsPanel& owner;
    Project& project;
    AudioEngine& engine;
    Prefs draft;
    Prefs applied;
    Page page = Page::themes;
    bool advanced = false;
    float treeScroll = 0.0f;
    float pageScroll = 0.0f;
    Action dragAction = Action::none;
    juce::Rectangle<int> dragRect;
    float dragMin = 0.0f;
    float dragMax = 1.0f;
    std::unique_ptr<juce::PropertiesFile> storage;

    void loadPrefs()
    {
        if (storage == nullptr)
            return;

        auto* p = storage.get();
        applied.accent = juce::jlimit(0, 3, p->getIntValue("accent", 0));
        applied.density = juce::jlimit(0, 1, p->getIntValue("density", 0));
        applied.wallpaper = juce::jlimit(0, 2, p->getIntValue("wallpaper", 0));
        applied.defaultColor = juce::jlimit(0, 7, p->getIntValue("defaultColor", 0));
        applied.nudge = juce::jlimit(0, 2, p->getIntValue("nudge", 0));
        applied.newClip = juce::jlimit(0, 3, p->getIntValue("newClip", 2));
        applied.splitFade = juce::jlimit(0, 50, p->getIntValue("splitFade", 5));
        applied.tickRes = juce::jlimit(0, 2, p->getIntValue("tickRes", 2));
        applied.baseOctave = juce::jlimit(0, 2, p->getIntValue("baseOctave", 1));
        applied.defaultPreset = juce::jlimit(0, 4, p->getIntValue("defaultPreset", 2));
        applied.exportRate = juce::jlimit(0, 1, p->getIntValue("exportRate", 0));
        applied.exportDepth = juce::jlimit(0, 1, p->getIntValue("exportDepth", 0));
        applied.showAutomation = p->getBoolValue("showAutomation", true);
        applied.autosave = p->getBoolValue("autosave", true);
        applied.limiter = p->getBoolValue("limiter", true);
        applied.suspendWhenHidden = p->getBoolValue("suspendWhenHidden", false);
        applied.metronomePlayback = p->getBoolValue("metronomePlayback", true);
        applied.metronomeRecord = p->getBoolValue("metronomeRecord", true);
        applied.metronomeAccent = p->getBoolValue("metronomeAccent", true);
        applied.autosaveSeconds = juce::jlimit(0.5, 10.0, p->getDoubleValue("autosaveSeconds", 1.0));
        draft = applied;
    }

    void savePrefs()
    {
        if (storage == nullptr)
            return;

        auto* p = storage.get();
        p->setValue("accent", applied.accent);
        p->setValue("density", applied.density);
        p->setValue("wallpaper", applied.wallpaper);
        p->setValue("defaultColor", applied.defaultColor);
        p->setValue("nudge", applied.nudge);
        p->setValue("newClip", applied.newClip);
        p->setValue("splitFade", applied.splitFade);
        p->setValue("tickRes", applied.tickRes);
        p->setValue("baseOctave", applied.baseOctave);
        p->setValue("defaultPreset", applied.defaultPreset);
        p->setValue("exportRate", applied.exportRate);
        p->setValue("exportDepth", applied.exportDepth);
        p->setValue("showAutomation", applied.showAutomation);
        p->setValue("autosave", applied.autosave);
        p->setValue("limiter", applied.limiter);
        p->setValue("suspendWhenHidden", applied.suspendWhenHidden);
        p->setValue("metronomePlayback", applied.metronomePlayback);
        p->setValue("metronomeRecord", applied.metronomeRecord);
        p->setValue("metronomeAccent", applied.metronomeAccent);
        p->setValue("autosaveSeconds", applied.autosaveSeconds);
        p->saveIfNeeded();
    }

    int treeWidth() const { return owner.getWidth() <= 1050 ? 158 : 196; }
    int bodyTop() const { return headerHeight; }
    int bodyBottom() const { return owner.getHeight() - footerHeight; }

    // ── Page model ──────────────────────────────────────────────────────────
    std::vector<Row> buildRows(Page current) const
    {
        std::vector<Row> rows;
        auto section = [&](const juce::String& title)
        {
            Row row;
            row.type = RowType::section;
            row.label = title;
            rows.push_back(row);
        };
        auto info = [&](const juce::String& label, const juce::String& value)
        {
            Row row;
            row.type = RowType::info;
            row.label = label;
            row.value = value;
            rows.push_back(row);
        };
        auto toggle = [&](const juce::String& label, const juce::String& hint, bool flag,
                          Action action)
        {
            Row row;
            row.type = RowType::toggle;
            row.label = label;
            row.hint = hint;
            row.flag = flag;
            row.action = action;
            rows.push_back(row);
        };
        auto segment = [&](const juce::String& label, const juce::String& hint,
                           const std::vector<juce::String>& options, int active, Action action)
        {
            Row row;
            row.type = RowType::segment;
            row.label = label;
            row.hint = hint;
            row.options = options;
            row.active = active;
            row.action = action;
            rows.push_back(row);
        };
        auto slider = [&](const juce::String& label, const juce::String& hint, float minValue,
                          float maxValue, float value, const juce::String& display,
                          Action action, bool disabled = false)
        {
            Row row;
            row.type = RowType::slider;
            row.label = label;
            row.hint = hint;
            row.minValue = minValue;
            row.maxValue = maxValue;
            row.number = value;
            row.value = display;
            row.action = action;
            row.disabled = disabled;
            rows.push_back(row);
        };
        auto selectRow = [&](const juce::String& label, const juce::String& hint,
                             const std::vector<juce::String>& options, int active, Action action)
        {
            Row row;
            row.type = RowType::select;
            row.label = label;
            row.hint = hint;
            row.options = options;
            row.active = active;
            row.action = action;
            rows.push_back(row);
        };
        auto swatches = [&](int kind, int active)
        {
            Row row;
            row.type = RowType::swatches;
            row.swatchKind = kind;
            row.active = active;
            row.action = kind == 0 ? Action::accent : Action::defaultColor;
            rows.push_back(row);
        };
        auto note = [&](const juce::String& text)
        {
            Row row;
            row.type = RowType::note;
            row.text = text;
            rows.push_back(row);
        };
        auto actionButton = [&](const juce::String& label, Action action,
                                const juce::String& icon = {})
        {
            Row row;
            row.type = RowType::actions;
            RowButton button;
            button.label = label;
            button.action = action;
            button.icon = icon;
            row.buttons.push_back(button);
            rows.push_back(row);
        };
        auto buttonRow = [&](const juce::String& label, const juce::String& hint,
                             const juce::String& buttonLabel, Action action, bool danger)
        {
            Row row;
            row.type = RowType::buttonRow;
            row.label = label;
            row.hint = hint;
            RowButton button;
            button.label = buttonLabel;
            button.action = action;
            button.danger = danger;
            row.buttons.push_back(button);
            rows.push_back(row);
        };

        auto* device = engine.devices().getCurrentAudioDevice();
        const juce::String driver = device != nullptr ? device->getTypeName() : "No audio device";
        const juce::String deviceName = device != nullptr ? device->getName() : "None";
        const juce::String rate = device != nullptr
                                      ? juce::String(device->getCurrentSampleRate() / 1000.0, 1)
                                            + " kHz"
                                      : "-";
        const juce::String buffer = device != nullptr
                                        ? juce::String(device->getCurrentBufferSizeSamples())
                                              + " samples"
                                        : "-";
        const int inputChannels = device != nullptr
                                      ? device->getActiveInputChannels().countNumberOfSetBits()
                                      : 0;
        const juce::String inputName = inputChannels > 0 ? "System input" : "Default input";
        const int bars = project.bars.load();
        const int barsIndex = bars == 4 ? 0 : bars == 16 ? 2 : bars == 32 ? 3 : 1;
        const double snap = project.snap.load();
        const int snapIndex = snap <= 0.25 ? 0 : snap <= 0.5 ? 1 : snap <= 1.0 ? 2 : 3;

        switch (current)
        {
            case Page::audioDevices:
                section("Devices");
                info("DRIVER", driver);
                info("PLAYBACK DEVICE", deviceName);
                info("RECORD DEVICE", inputName);
                info("ENGINE", device != nullptr ? rate + dot() + buffer : "Not started");
                actionButton("OPEN AUDIO SETTINGS", Action::openAudioSettings);
                note("Tandem opens the default output device when it starts. Use audio settings to "
                     "choose the driver, sample rate and buffer size.");
                break;

            case Page::audioDriver:
                section("Driver");
                info("PLAYBACK TIMING MASTER", deviceName);
                info("RECORD TIMING MASTER", inputName);
                info("MIXING ENGINE", "64-bit double, native engine");
                info("STEREO PANNING LAW", "Stereo balance");
                section("Master");
                toggle("Master limiter",
                       "Gentle 3:1 limiter on the master bus and on WAV render.", draft.limiter,
                       Action::limiter);
                break;

            case Page::audioPlayback:
                section("Engine");
                toggle("Suspend audio when Tandem is hidden",
                       "Stops playback when you switch to another window.",
                       draft.suspendWhenHidden, Action::suspend);
                info("DRIVER MODE", driver + dot() + "interactive");
                info("DITHER", "None");
                note("Tandem keeps the audio device open while the window is hidden unless this "
                     "option is on.");
                break;

            case Page::audioProfiles:
                section("Active profile");
                info("PROFILE", "Tandem Studio (built in)");
                info("SAMPLE RATE", device != nullptr ? rate : "Starts with audio");
                info("OUTPUT", "Stereo" + dot() + "2 channels");
                note("This build has one fixed audio profile. Tandem cannot load extra profiles.");
                break;

            case Page::audioConfig:
                section("Audio configuration");
                info("DRIVER", driver);
                info("LATENCY HINT", buffer);
                info("PREFERENCES", "Native app settings");
                info("SESSION STORE", "Local project file");
                note("Audio settings are stored by the native app and saved with your user "
                     "settings.");
                break;

            case Page::audioSync:
                section("Sync and caching");
                info("PLAYBACK BUFFER", buffer);
                info("OFFLINE RENDER", "Faster than real time");
                info("AUDIO CACHE", "Recorded takes in Documents/Tandem/Audio");
                note("Tandem uses the internal clock. Recorded takes are kept on disk.");
                break;

            case Page::midiDevices:
                section("MIDI devices");
                info("MIDI INPUTS", "Not enabled in this build");
                info("MIDI OUTPUTS", "Not enabled in this build");
                note("This build has no MIDI input. Use the piano roll to draw and edit notes.");
                break;

            case Page::midiPlayback:
                section("Playback and recording");
                info("RECORD FILTERS", "Notes only");
                info("ECHO CURRENT TRACK", "On (piano roll preview)");
                info("MIDI RECORDING", "Not available in this build");
                note("Piano roll notes play through the built-in instrument on their track.");
                break;

            case Page::midiInstruments:
                section("Default instrument");
                selectRow("NEW TRACK INSTRUMENT", "Used by the Add Track button.",
                          { presetOptionLabels[0], presetOptionLabels[1], presetOptionLabels[2],
                            presetOptionLabels[3], presetOptionLabels[4] },
                          draft.defaultPreset, Action::defaultPreset);
                note("The built-in instruments are Drums, Bass, Keys, Lead and Pad.");
                break;

            case Page::midiControl:
                section("Control surfaces");
                info("CONNECTED", "None");
                info("ACTIVE CONTROLLER", "None");
                note("Tandem does not support hardware control surfaces yet.");
                break;

            case Page::midiDrummap:
                section("Drum map");
                info("KICK", "36");
                info("SNARE", "38");
                info("CLAP", "39");
                info("CLOSED HAT", "42");
                info("OPEN HAT", "46");
                info("TOMS", "45" + dot() + "47" + dot() + "50");
                note("The drum instrument follows this General MIDI map.");
                break;

            case Page::fileFolders:
                section("Locations");
                info("PROJECT FILES", "Documents/Tandem");
                info("IMPORTED AUDIO", "Referenced audio files");
                info("EXPORTS", "Chosen in the export dialog");
                note("Imported audio clips keep the path of their source file. Exports are saved "
                     "wherever you choose.");
                break;

            case Page::fileAudioData:
                section("Render format");
                segment("SAMPLE RATE", "Used by WAV export.", { "44.1 kHz", "48 kHz" },
                        draft.exportRate, Action::exportRate);
                segment("BIT DEPTH", "PCM depth of the WAV file.", { "16-bit", "24-bit" },
                        draft.exportDepth, Action::exportDepth);
                info("RECORD FORMAT", "WAV" + dot() + "24-bit");
                info("IMPORT FORMATS", "WAV" + dot() + "MP3" + dot() + "FLAC" + dot() + "OGG");
                note("Export renders the full arrangement with the current master limiter "
                     "setting.");
                break;

            case Page::fileVst:
                section("Plug-ins");
                info("PLUG-IN HOST", "VST3" + dot() + "CLAP" + dot() + "AU" + dot() + "ARA");
                info("BUILT-IN INSTRUMENTS", "Drums" + dot() + "Bass" + dot() + "Keys" + dot() + "Lead"
                                              + dot() + "Pad");
                info("BUILT-IN EFFECTS", "Volume" + dot() + "pan" + dot() + "click");
                note("Host instruments and insert effects from the INS and FX tags on a mixer "
                     "strip. Audio Units are available on macOS. ARA works with ARA-capable VST3 "
                     "and AU plug-ins: choose the (ARA) entry. AAX plug-ins cannot be loaded; the "
                     "AAX menu offers the installed VST3, AU or CLAP version instead. DirectX "
                     "plug-ins are not supported.");
                break;

            case Page::fileInit:
                section("Initialization");
                info("PREFERENCES KEY", "tandem.settings");
                info("SESSION FILE", ProjectIO::defaultProjectFile().getFileName());
                info("BUILD", "Native C++ / JUCE");
                note("These names are fixed. Preferences are stored in your user settings "
                     "folder.");
                break;

            case Page::fileAdvanced:
                section("Autosave");
                toggle("Autosave this session", "Write every edit to the project file.",
                       draft.autosave, Action::autosave);
                slider("AUTOSAVE DELAY", "Wait after the last edit before saving.", 0.5f, 10.0f,
                       static_cast<float>(draft.autosaveSeconds),
                       juce::String(draft.autosaveSeconds, 1) + " s", Action::autosaveSeconds,
                       !draft.autosave);
                section("Local data");
                buttonRow("SESSION RESET", "Clears every edit, recording and import.",
                          "RESET SESSION", Action::resetSession, true);
                break;

            case Page::projectRecord:
                section("Recording");
                info("RECORD MODE", "Sound on Sound");
                info("AUTO PUNCH", "Off");
                info("TAKE HANDLING", "New clip on the armed track");
                info("INPUT", inputName);
                section("Project");
                segment("ARRANGEMENT LENGTH", "Changes the project now, not a preference.",
                        { "4", "8", "16", "32" }, barsIndex, Action::bars);
                note("Arm an audio track with its R button, then press Record. Takes are placed "
                     "at the playhead.");
                break;

            case Page::projectMidi:
                section("Project tempo");
                info("TEMPO", juce::String(project.bpm.load(), 0) + " BPM");
                info("TIME SIGNATURE", juce::String(project.beatsPerBar.load()) + "/4");
                info("DEFAULT NOTE LENGTH", "Grid unit");
                note("Change tempo and time signature in the transport. They belong to the "
                     "project, not to this device.");
                break;

            case Page::projectMetronome:
                section("General");
                toggle("Play the click during playback", "", draft.metronomePlayback,
                       Action::metronomePlayback);
                toggle("Play the click during recording", "", draft.metronomeRecord,
                       Action::metronomeRecord);
                toggle("Accent the first beat of the bar", "", draft.metronomeAccent,
                       Action::metronomeAccent);
                section("Click");
                slider("LEVEL", "", 0.0f, 1.0f, project.metronomeLevel.load(),
                       juce::String(juce::roundToInt(project.metronomeLevel.load() * 100.0f))
                           + "%",
                       Action::clickLevel);
                segment("SOUND", "", { "CLICK", "WOOD", "BEEP" },
                        juce::jlimit(0, 2, project.clickSound.load()), Action::clickSound);
                note("The metronome button in the transport is the master on and off switch.");
                break;

            case Page::projectAudiosnap:
                section("AudioSnap");
                info("STRETCH METHOD", "None");
                info("AUDIO FOLLOWS TEMPO", "No. Clips keep their recorded speed.");
                note("Changing tempo moves MIDI clips. Audio clips keep their original timing.");
                break;

            case Page::projectClock:
                section("Clock");
                info("CLOCK SOURCE", "Internal");
                segment("TICKS PER QUARTER-NOTE", "Used by the transport tick display.",
                        { "96", "480", "960" }, draft.tickRes, Action::tickResolution);
                note("MIDI sync, SMPTE and audio clock are not available in this build.");
                break;

            case Page::projectSurround:
                section("Surround");
                info("OUTPUT FORMAT", "Stereo");
                info("SURROUND BUSES", "None");
                break;

            case Page::display:
                section("Display");
                segment("BASE OCTAVE", "Name of the octave that starts at MIDI note 60.",
                        { "C3", "C4", "C5" }, draft.baseOctave, Action::baseOctave);
                toggle("Show automation overlay",
                       "Draw volume and pan automation on the timeline.", draft.showAutomation,
                       Action::showAutomation);
                info("LANGUAGE", "English");
                break;

            case Page::themes:
                section("Color theme");
                swatches(0, draft.accent);
                section("Interface");
                segment("DENSITY", "", { "NORMAL", "COMPACT" }, draft.density, Action::density);
                segment("WALLPAPER", "", { "STUDIO", "GRAPHITE", "BLACK" }, draft.wallpaper,
                        Action::wallpaper);
                break;

            case Page::colors:
                section("Track color");
                swatches(1, draft.defaultColor);
                note("New tracks use this color. Existing tracks keep their own color.");
                break;

            case Page::nudge:
                section("Nudge");
                segment("NUDGE AMOUNT", "", { "1/16", "1/8", "1/4" }, draft.nudge,
                        Action::nudge);
                note("Press N to move the selected clip right. Press Shift+N to move it left.");
                break;

            case Page::snap:
                section("Snap to grid");
                segment("GRID UNIT", "Also changes the project snap setting.",
                        { "1/16", "1/8", "1/4", "1/2" }, snapIndex, Action::snap);
                note("Snap to zero crossings and magnetic snap are not available in this build.");
                break;

            case Page::editing:
                section("Clips");
                segment("NEW CLIP LENGTH", "Length of a clip drawn on the timeline.",
                        { "1 beat", "2 beats", "4 beats", "8 beats" }, draft.newClip,
                        Action::newClipBeats);
                slider("SPLIT FADE", "Fade out and fade in at a new clip boundary.", 0.0f, 50.0f,
                       static_cast<float>(draft.splitFade), juce::String(draft.splitFade) + " ms",
                       Action::splitFade);
                break;

            case Page::keyboard:
                section("Shortcuts");
                info("NUDGE CLIP", "N" + dot() + "Shift+N");
                info("SPLIT CLIP", "S");
                info("DUPLICATE CLIP", "Ctrl+D");
                info("PREVIOUS TAB", ",");
                actionButton("OPEN SHORTCUT LIST", Action::openShortcuts, "help");
                break;

            case Page::meter:
                section("Audio meter");
                info("SCALE", "dBFS" + dot() + juce::String::fromUTF8("\xe2\x88\x92") + "60 to 0");
                info("PEAK HOLD", "Live metering only");
                info("MASTER METER", "Stereo");
                break;

            case Page::analytics:
                section("Analytics");
                info("USAGE DATA", "Off");
                info("NETWORK REQUESTS", "None from this app");
                note("Tandem sends no analytics or usage data. This setting cannot be turned on.");
                break;
        }

        return rows;
    }

    // ── Layout helpers ──────────────────────────────────────────────────────
    static bool isRegularRow(RowType type)
    {
        return type == RowType::info || type == RowType::toggle || type == RowType::segment
               || type == RowType::slider || type == RowType::select
               || type == RowType::buttonRow;
    }

    static int textHeightFor(const Row& row)
    {
        return 11 + (row.hint.isEmpty() ? 0 : 15);
    }

    std::vector<PlacedRow> layoutBody(int width) const
    {
        auto rows = buildRows(page);
        std::vector<PlacedRow> placed;
        int y = 0;

        for (const auto& row : rows)
        {
            PlacedRow item;
            item.row = row;

            switch (row.type)
            {
                case RowType::section:
                    if (!placed.empty())
                        y += 11;

                    item.y = y;
                    item.height = 15;
                    y += 16;
                    break;

                case RowType::info:
                    item.y = y;
                    item.height = 26;
                    y += 26;
                    break;

                case RowType::toggle:
                {
                    const int content = juce::jmax(textHeightFor(row), 18);
                    item.y = y;
                    item.height = content + 15;
                    item.control = { width - 34, y + 7 + (content - 18) / 2, 34, 18 };
                    y += item.height;
                    break;
                }

                case RowType::segment:
                {
                    const int content = juce::jmax(textHeightFor(row), 27);
                    item.y = y;
                    item.height = content + 15;
                    std::vector<int> widths;

                    for (const auto& option : row.options)
                        widths.push_back(juce::jmax(
                            40, static_cast<int>(std::ceil(monoW(option, 8.0f) + 0.5f)) + 14));

                    int total = 6;

                    for (size_t index = 0; index < widths.size(); ++index)
                        total += widths[index] + (index == 0 ? 0 : 2);

                    const int segY = y + 7 + (content - 27) / 2;
                    int x = width - total + 3;
                    item.control = { width - total, segY, total, 27 };

                    for (size_t index = 0; index < widths.size(); ++index)
                    {
                        item.options.push_back({ x, segY + 3, widths[index], 21 });
                        x += widths[index] + 2;
                    }

                    y += item.height;
                    break;
                }

                case RowType::slider:
                {
                    const int text = textHeightFor(row);
                    item.y = y;
                    item.height = text + 38;
                    item.control = { 0, y + 7 + text + 7, width - 58, 16 };
                    y += item.height;
                    break;
                }

                case RowType::select:
                {
                    const int content = juce::jmax(textHeightFor(row), 24);
                    item.y = y;
                    item.height = content + 15;
                    item.control = { width - 142, y + 7 + (content - 24) / 2, 142, 24 };
                    y += item.height;
                    break;
                }

                case RowType::swatches:
                {
                    const int count = row.swatchKind == 0 ? 4 : 8;
                    const int cols = 4;
                    const int gridRows = (count + cols - 1) / cols;
                    const int cardW = juce::jmin((width - 18) / 4, 110);
                    item.y = y;
                    item.height = 10 + gridRows * 47 + (gridRows - 1) * 6;

                    for (int index = 0; index < count; ++index)
                    {
                        const int col = index % cols;
                        const int line = index / cols;
                        item.swatches.push_back({ col * (cardW + 6), y + 8 + line * 53, cardW, 47 });
                    }

                    y += item.height;
                    break;
                }

                case RowType::note:
                    y += 8;
                    item.y = y;
                    item.height = 14;
                    y += 14;
                    break;

                case RowType::actions:
                {
                    y += 10;
                    item.y = y;
                    item.height = 24;
                    int x = 0;

                    for (const auto& button : row.buttons)
                    {
                        const int buttonWidth = static_cast<int>(
                            std::ceil(monoW(button.label, 8.0f) + 0.5f)) + 20
                                                + (button.icon.isNotEmpty() ? 17 : 0);
                        item.buttons.push_back({ x, y, buttonWidth, 24 });
                        x += buttonWidth + 6;
                    }

                    y += 24;
                    break;
                }

                case RowType::buttonRow:
                {
                    const int content = juce::jmax(textHeightFor(row), 24);
                    item.y = y;
                    item.height = content + 15;

                    if (!row.buttons.empty())
                    {
                        const auto& button = row.buttons.front();
                        const int buttonWidth = static_cast<int>(
                            std::ceil(monoW(button.label, 8.0f) + 0.5f)) + 20;
                        item.buttons.push_back(
                            { width - buttonWidth, y + 7 + (content - 24) / 2, buttonWidth, 24 });
                    }

                    y += item.height;
                    break;
                }
            }

            placed.push_back(item);
        }

        return placed;
    }

    int bodyContentHeight() const
    {
        const auto placed = layoutBody(owner.getWidth() - treeWidth() - 32);
        return placed.empty() ? 0 : placed.back().y + placed.back().height;
    }

    float pageMaxScroll() const
    {
        const int viewHeight = bodyBottom() - bodyTop() - pageHeadHeight;
        return static_cast<float>(juce::jmax(0, 9 + bodyContentHeight() + 16 - viewHeight));
    }

    struct TreeLink
    {
        juce::Rectangle<int> rect;
        Page page;
    };

    struct TreeLayout
    {
        std::vector<TreeLink> links;
        int totalHeight = 0;
    };

    TreeLayout layoutTree() const
    {
        TreeLayout result;
        const int width = treeWidth();
        int y = 7;

        for (const auto& group : groups())
        {
            bool anyVisible = false;

            for (const auto& def : group.pages)
                if (advanced || !def.advanced)
                    anyVisible = true;

            if (!anyVisible)
                continue;

            y += 17;

            for (const auto& def : group.pages)
            {
                if (!advanced && def.advanced)
                    continue;

                result.links.push_back({ { 5, y, width - 10, 22 }, def.page });
                y += 22;
            }

            y += 6;
        }

        result.totalHeight = y + 14;
        return result;
    }

    float treeMaxScroll() const
    {
        const int viewHeight = bodyBottom() - bodyTop();
        return static_cast<float>(juce::jmax(0, layoutTree().totalHeight - viewHeight));
    }

    std::pair<juce::Rectangle<int>, juce::Rectangle<int>> modeRects() const
    {
        const int width = owner.getWidth();
        const bool dirty = draft != applied;
        const juce::String saveText = dirty ? "EDITED" : "SAVED";
        const int saveWidth = static_cast<int>(std::ceil(monoW(saveText, 7.5f) + 0.5f)) + 14;
        const int basicWidth = 42;
        const int advWidth = 56;
        const int segWidth = basicWidth + advWidth + 8;
        const int segX = width - 13 - saveWidth - 14 - segWidth;
        return { { segX + 3, 14, basicWidth, 20 }, { segX + 3 + basicWidth + 2, 14, advWidth, 20 } };
    }

    struct FooterButton
    {
        juce::Rectangle<int> rect;
        RowButton button;
        bool disabled = false;
    };

    std::vector<FooterButton> footerButtons() const
    {
        const int width = owner.getWidth();
        const int y = bodyBottom() + (footerHeight - 24) / 2;
        const bool dirty = draft != applied;
        std::vector<FooterButton> result;

        auto add = [&](int x, const juce::String& label, Action action, bool primary, bool danger,
                       bool disabled, const juce::String& icon = {})
        {
            RowButton button;
            button.label = label;
            button.action = action;
            button.primary = primary;
            button.danger = danger;
            button.icon = icon;
            const int buttonWidth = static_cast<int>(std::ceil(monoW(label, 8.0f) + 0.5f)) + 20
                                    + (icon.isEmpty() ? 0 : 17);
            result.push_back({ { x, y, buttonWidth, 24 }, button, disabled });
        };

        int x = 12;
        add(x, "RESET PAGE", Action::resetPage, false, false, !hasReset(page));
        x += result.back().rect.getWidth() + 6;
        add(x, "HELP", Action::none, false, false, false, "help");
        // The HELP footer button opens the shortcut list.
        result.back().button.action = Action::openShortcuts;

        std::vector<FooterButton> right;

        auto addRight = [&](const juce::String& label, Action action, bool primary, bool disabled)
        {
            RowButton button;
            button.label = label;
            button.action = action;
            button.primary = primary;
            const int buttonWidth = static_cast<int>(std::ceil(monoW(label, 8.0f) + 0.5f)) + 20;
            right.push_back({ { 0, y, buttonWidth, 24 }, button, disabled });
        };

        addRight("CANCEL", Action::cancel, false, !dirty);
        addRight("APPLY", Action::apply, false, !dirty);
        addRight("OK", Action::ok, true, false);

        int total = 0;

        for (size_t index = 0; index < right.size(); ++index)
            total += right[index].rect.getWidth() + (index == 0 ? 0 : 6);

        int rightX = width - 12 - total;

        for (auto& item : right)
        {
            item.rect.setX(rightX);
            rightX += item.rect.getWidth() + 6;
            result.push_back(item);
        }

        return result;
    }

    // ── Actions ─────────────────────────────────────────────────────────────
    bool hasReset(Page current) const
    {
        switch (current)
        {
            case Page::audioDriver:
            case Page::audioPlayback:
            case Page::fileAudioData:
            case Page::fileAdvanced:
            case Page::projectMetronome:
            case Page::display:
            case Page::themes:
            case Page::colors:
            case Page::nudge:
            case Page::editing:
            case Page::projectClock:
            case Page::midiInstruments:
                return true;

            default:
                return false;
        }
    }

    void resetCurrentPage()
    {
        const Prefs defaults;

        switch (page)
        {
            case Page::audioDriver: draft.limiter = defaults.limiter; break;
            case Page::audioPlayback: draft.suspendWhenHidden = defaults.suspendWhenHidden; break;
            case Page::fileAudioData:
                draft.exportRate = defaults.exportRate;
                draft.exportDepth = defaults.exportDepth;
                break;
            case Page::fileAdvanced:
                draft.autosave = defaults.autosave;
                draft.autosaveSeconds = defaults.autosaveSeconds;
                break;
            case Page::projectMetronome:
                draft.metronomePlayback = defaults.metronomePlayback;
                draft.metronomeRecord = defaults.metronomeRecord;
                draft.metronomeAccent = defaults.metronomeAccent;

                if (owner.onBeforeEdit)
                    owner.onBeforeEdit();

                project.metronomeLevel.store(0.7f);
                project.clickSound.store(0);

                if (owner.onChanged)
                    owner.onChanged();

                break;
            case Page::display:
                draft.baseOctave = defaults.baseOctave;
                draft.showAutomation = defaults.showAutomation;
                break;
            case Page::themes:
                draft.accent = defaults.accent;
                draft.density = defaults.density;
                draft.wallpaper = defaults.wallpaper;
                break;
            case Page::colors: draft.defaultColor = defaults.defaultColor; break;
            case Page::nudge: draft.nudge = defaults.nudge; break;
            case Page::editing:
                draft.newClip = defaults.newClip;
                draft.splitFade = defaults.splitFade;
                break;
            case Page::projectClock: draft.tickRes = defaults.tickRes; break;
            case Page::midiInstruments: draft.defaultPreset = defaults.defaultPreset; break;
            default: break;
        }

        owner.repaint();
    }

    void doAction(Action action, int arg)
    {
        switch (action)
        {
            case Action::accent: draft.accent = juce::jlimit(0, 3, arg); break;
            case Action::density: draft.density = juce::jlimit(0, 1, arg); break;
            case Action::wallpaper: draft.wallpaper = juce::jlimit(0, 2, arg); break;
            case Action::defaultColor: draft.defaultColor = juce::jlimit(0, 7, arg); break;
            case Action::nudge: draft.nudge = juce::jlimit(0, 2, arg); break;
            case Action::newClipBeats: draft.newClip = juce::jlimit(0, 3, arg); break;
            case Action::tickResolution: draft.tickRes = juce::jlimit(0, 2, arg); break;
            case Action::baseOctave: draft.baseOctave = juce::jlimit(0, 2, arg); break;
            case Action::defaultPreset: draft.defaultPreset = juce::jlimit(0, 4, arg); break;
            case Action::exportRate: draft.exportRate = juce::jlimit(0, 1, arg); break;
            case Action::exportDepth: draft.exportDepth = juce::jlimit(0, 1, arg); break;
            case Action::limiter: draft.limiter = !draft.limiter; break;
            case Action::suspend: draft.suspendWhenHidden = !draft.suspendWhenHidden; break;
            case Action::autosave: draft.autosave = !draft.autosave; break;
            case Action::showAutomation: draft.showAutomation = !draft.showAutomation; break;
            case Action::metronomePlayback: draft.metronomePlayback = !draft.metronomePlayback; break;
            case Action::metronomeRecord: draft.metronomeRecord = !draft.metronomeRecord; break;
            case Action::metronomeAccent: draft.metronomeAccent = !draft.metronomeAccent; break;

            case Action::bars:
            {
                static const int values[4] = { 4, 8, 16, 32 };
                if (owner.onBeforeEdit)
                    owner.onBeforeEdit();

                project.bars.store(values[juce::jlimit(0, 3, arg)]);
                project.loopStart.store(juce::jmin(project.loopStart.load(),
                                                   juce::jmax(0.0, project.lengthBeats() - 1.0)));
                project.loopEnd.store(juce::jmin(project.loopEnd.load(), project.lengthBeats()));

                if (owner.onChanged)
                    owner.onChanged();

                break;
            }

            case Action::snap:
            {
                static const double values[4] = { 0.25, 0.5, 1.0, 2.0 };
                if (owner.onBeforeEdit)
                    owner.onBeforeEdit();

                project.snap.store(values[juce::jlimit(0, 3, arg)]);

                if (owner.onChanged)
                    owner.onChanged();

                break;
            }

            case Action::clickSound:
                if (owner.onBeforeEdit)
                    owner.onBeforeEdit();

                project.clickSound.store(juce::jlimit(0, 2, arg));

                if (owner.onChanged)
                    owner.onChanged();

                break;

            case Action::openAudioSettings:
                if (owner.onOpenAudioSettings)
                    owner.onOpenAudioSettings();
                break;

            case Action::openShortcuts:
                if (owner.onShowShortcuts)
                    owner.onShowShortcuts();
                break;

            case Action::resetSession:
            {
                auto* window = new juce::AlertWindow(
                    "Reset session", "This clears every edit, recording and import.",
                    juce::MessageBoxIconType::QuestionIcon);
                window->addButton("Reset session", 1);
                window->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
                juce::Component::SafePointer<SettingsPanel> safe(&owner);
                window->enterModalState(
                    true,
                    juce::ModalCallbackFunction::create(
                        [safe, window](int result)
                        {
                            if (safe != nullptr && result == 1 && safe->onResetSession)
                                safe->onResetSession();

                            delete window;
                        }),
                    true);
                break;
            }

            case Action::resetPage: resetCurrentPage(); break;

            case Action::cancel:
                draft = applied;
                break;

            case Action::apply:
                applied = draft;
                savePrefs();
                break;

            case Action::ok:
                applied = draft;
                savePrefs();
                if (owner.onClose)
                    owner.onClose();
                break;

            default:
                break;
        }

        owner.repaint();
    }

    void setSliderValue(Action action, float value)
    {
        switch (action)
        {
            case Action::clickLevel:
                project.metronomeLevel.store(juce::jlimit(0.0f, 1.0f, value));
                if (owner.onChanged)
                    owner.onChanged();
                break;

            case Action::autosaveSeconds:
                draft.autosaveSeconds = juce::jlimit(0.5, 10.0,
                                                     static_cast<double>(juce::roundToInt(value * 2.0f)) * 0.5);
                owner.repaint();
                break;

            case Action::splitFade:
                draft.splitFade = juce::jlimit(0, 50, juce::roundToInt(value));
                owner.repaint();
                break;

            default:
                break;
        }
    }

    // ── Painting ────────────────────────────────────────────────────────────
    void paintHeader(juce::Graphics& g)
    {
        const int width = owner.getWidth();
        const auto accent = Colour::accent;

        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff171d24), 0.0f, 0.0f,
                                               juce::Colour(0xff10151a), 0.0f,
                                               static_cast<float>(headerHeight), false));
        g.fillRect(0, 0, width, headerHeight);
        g.setColour(juce::Colour(0xff242c35));
        g.fillRect(0, headerHeight - 1, width, 1);

        const juce::Rectangle<float> mark(13.0f, 10.0f, 27.0f, 27.0f);
        g.setColour(ui::mix(juce::Colour(0xff12181e), accent, 0.07f));
        g.fillRoundedRectangle(mark, 6.0f);
        g.setColour(ui::mix(juce::Colour(0xff2b333d), accent, 0.26f));
        g.drawRoundedRectangle(mark, 6.0f, 1.0f);
        ui::drawIcon(g, Icon::settings, mark.reduced(7.0f), accent, 1.2f);

        g.setColour(juce::Colour(0xff5b6672));
        g.setFont(ui::mono(7.5f));
        g.drawText(juce::String("TANDEM") + dot() + "EDIT", 49, 10, 200, 9, juce::Justification::centredLeft,
                   false);
        g.setColour(juce::Colour(0xffeef3f7));
        g.setFont(ui::sans(13.0f, true));
        g.drawText("Preferences", 49, 21, 220, 17, juce::Justification::centredLeft, false);

        const bool dirty = draft != applied;
        const juce::String saveText = dirty ? "EDITED" : "SAVED";
        const int saveWidth = static_cast<int>(std::ceil(monoW(saveText, 7.5f) + 0.5f)) + 14;
        const juce::Rectangle<float> saveBadge(static_cast<float>(width - 13 - saveWidth), 15.0f,
                                              static_cast<float>(saveWidth), 18.0f);
        g.setColour(dirty ? juce::Colour(0xffc99a59).withAlpha(0.25f)
                          : ui::mix(juce::Colour(0xff2c353f), accent, 0.24f));
        g.drawRoundedRectangle(saveBadge, 3.0f, 1.0f);
        g.setColour(dirty ? juce::Colour(0xffc99a59) : accent);
        g.setFont(ui::mono(7.5f));
        g.drawText(saveText, saveBadge, juce::Justification::centred, false);

        const auto mode = modeRects();
        const juce::Rectangle<int> container(mode.first.getX() - 3, mode.first.getY() - 3,
                                             (mode.second.getRight() - mode.first.getX()) + 5, 26);
        g.setColour(juce::Colour(0xff0b1015));
        g.fillRoundedRectangle(container.toFloat(), 4.0f);
        g.setColour(juce::Colour(0xff2a333d));
        g.drawRoundedRectangle(container.toFloat(), 4.0f, 1.0f);

        auto paintMode = [&](juce::Rectangle<int> rect, const juce::String& label, bool active)
        {
            if (active)
            {
                g.setColour(ui::mix(juce::Colour(0xff161c22), accent, 0.14f));
                g.fillRoundedRectangle(rect.toFloat(), 3.0f);
            }

            g.setColour(active ? accent : juce::Colour(0xff69747f));
            g.setFont(ui::mono(8.0f));
            g.drawText(label, rect, juce::Justification::centred, false);
        };

        paintMode(mode.first, "BASIC", !advanced);
        paintMode(mode.second, "ADVANCED", advanced);
    }

    void paintTree(juce::Graphics& g)
    {
        const int width = treeWidth();
        const int top = bodyTop();
        const int height = bodyBottom() - top;
        const auto accent = Colour::accent;

        g.setColour(juce::Colour(0xff090d11));
        g.fillRect(0, top, width, height);

        const auto tree = layoutTree();
        const float maxScroll = treeMaxScroll();
        treeScroll = juce::jlimit(0.0f, maxScroll, treeScroll);

        g.saveState();
        g.reduceClipRegion(0, top, width, height);
        g.addTransform(juce::AffineTransform::translation(0.0f, static_cast<float>(top) - treeScroll));

        int y = 7;
        for (const auto& group : groups())
        {
            bool anyVisible = false;

            for (const auto& def : group.pages)
                if (advanced || !def.advanced)
                    anyVisible = true;

            if (!anyVisible)
                continue;

            ui::drawIcon(g, Icon::chevronDown,
                         juce::Rectangle<float>(11.0f, static_cast<float>(y + 4), 10.0f, 10.0f),
                         juce::Colour(0xff4f5a65), 1.1f);
            g.setColour(juce::Colour(0xff8e9aa6));
            g.setFont(ui::mono(8.0f));
            g.drawText(juce::String(group.label).toUpperCase(), 24, y + 4, width - 32, 10,
                       juce::Justification::centredLeft, false);
            y += 17;

            for (const auto& def : group.pages)
            {
                if (!advanced && def.advanced)
                    continue;

                const bool active = def.page == page;
                const juce::Rectangle<float> link(5.0f, static_cast<float>(y),
                                                  static_cast<float>(width - 10), 22.0f);

                if (active)
                {
                    g.setColour(ui::mix(juce::Colour(0xff131a20), accent, 0.10f));
                    g.fillRoundedRectangle(link, 3.0f);
                    g.setColour(accent);
                    g.fillRect(5.0f, static_cast<float>(y), 2.0f, 22.0f);
                }

                g.setColour(active ? juce::Colour(0xfff1f6f9) : juce::Colour(0xff8c98a4));
                g.setFont(ui::sans(10.5f));
                g.drawText(def.label, 22, y, width - 30 - (def.advanced ? 26 : 0), 22,
                           juce::Justification::centredLeft, true);

                if (def.advanced)
                {
                    g.setColour(active ? accent : juce::Colour(0xff4d5863));
                    g.setFont(ui::mono(6.5f));
                    g.drawText("ADV", width - 34, y, 24, 22, juce::Justification::centredRight,
                               false);
                }

                y += 22;
            }

            y += 6;
        }

        g.restoreState();

        g.setColour(juce::Colour(0xff222a32));
        g.fillRect(width - 1, top, 1, height);

        if (maxScroll > 0.5f)
        {
            const float total = static_cast<float>(tree.totalHeight);
            const float thumbHeight = juce::jmax(28.0f, height * (height / total));
            const float thumbY = top + (treeScroll / maxScroll) * (height - thumbHeight);
            g.setColour(juce::Colour(0xff2c353f));
            g.fillRoundedRectangle(static_cast<float>(width - 6), thumbY, 4.0f, thumbHeight, 2.0f);
        }
    }

    void paintPageBackground(juce::Graphics& g)
    {
        const int width = owner.getWidth();
        const int x = treeWidth();
        const int top = bodyTop();
        const int height = bodyBottom() - top;
        const auto accent = Colour::accent;

        g.setColour(juce::Colour(0xff0d1116));
        g.fillRect(x, top, width - x, height);
        g.setGradientFill(juce::ColourGradient(ui::mix(juce::Colour(0xff0d1116), accent, 0.05f),
                                               static_cast<float>(width), static_cast<float>(top),
                                               juce::Colour(0xff0d1116),
                                               static_cast<float>(width) - 320.0f,
                                               static_cast<float>(top) + 220.0f, false));
        g.fillRect(x, top, width - x, juce::jmin(240, height));
    }

    void paintPageHead(juce::Graphics& g)
    {
        const int x = treeWidth();
        const int width = owner.getWidth() - x;
        const int top = bodyTop();
        const auto& def = defFor(page);
        const auto accent = Colour::accent;

        g.setColour(juce::Colour(0xff5f6a76));
        g.setFont(ui::mono(7.5f));
        const juce::String crumb = (groupLabelFor(page) + dot() + def.label).toUpperCase();
        g.drawText(crumb, x + 16, top + 10, width - 160, 10, juce::Justification::centredLeft,
                   true);

        g.setColour(juce::Colour(0xffeef3f7));
        g.setFont(ui::sans(15.0f, true));
        g.drawText(def.label, x + 16, top + 22, width - 160, 19, juce::Justification::centredLeft,
                   true);

        g.setColour(juce::Colour(0xff6d7884));
        g.setFont(ui::sans(10.0f));
        g.drawText(def.summary, x + 16, top + 44, juce::jmin(560, width - 160), 14,
                   juce::Justification::centredLeft, true);

        g.setColour(juce::Colour(0xff55606c));
        g.setFont(ui::mono(7.5f));
        g.drawText(advanced ? "ADVANCED VIEW" : "BASIC VIEW", x + width - 160, top + 12, 144, 10,
                   juce::Justification::centredRight, false);

        g.setColour(juce::Colour(0xff232b34));
        g.fillRect(x, top + pageHeadHeight - 1, width, 1);
        juce::ignoreUnused(accent);
    }

    void paintButton(juce::Graphics& g, juce::Rectangle<int> rect, const juce::String& label,
                     const juce::String& icon, bool primary, bool danger, bool disabled)
    {
        const auto accent = Colour::accent;
        const float alpha = disabled ? 0.4f : 1.0f;
        const auto border = primary ? ui::mix(juce::Colour(0x00000000), accent, 0.45f)
                            : danger ? juce::Colour(0xfff16a7c).withAlpha(0.3f)
                                     : juce::Colour(0xff303a45);
        const auto fill = primary ? ui::mix(juce::Colour(0xff111920), accent, 0.16f)
                                  : juce::Colour(0xff12181e);
        const auto textColour = primary ? accent
                               : danger ? juce::Colour(0xffd48993)
                                        : juce::Colour(0xffa8b4bf);
        g.setColour(fill.withMultipliedAlpha(alpha));
        g.fillRoundedRectangle(rect.toFloat(), 3.0f);
        g.setColour(border.withMultipliedAlpha(alpha));
        g.drawRoundedRectangle(rect.toFloat(), 3.0f, 1.0f);

        const float textWidth = monoW(label, 8.0f);
        const float totalWidth = textWidth + (icon.isEmpty() ? 0.0f : 17.0f);
        const float startX = static_cast<float>(rect.getCentreX()) - totalWidth * 0.5f;

        if (icon == "help")
            ui::drawIcon(g, Icon::help,
                         juce::Rectangle<float>(startX, static_cast<float>(rect.getY() + 6), 13.0f,
                                                13.0f),
                         textColour.withMultipliedAlpha(alpha), 1.1f);

        g.setColour(textColour.withMultipliedAlpha(alpha));
        g.setFont(ui::mono(8.0f));
        g.drawText(label, static_cast<int>(startX + (icon.isEmpty() ? 0.0f : 17.0f)), rect.getY(),
                   static_cast<int>(textWidth) + 4, rect.getHeight(),
                   juce::Justification::centredLeft, false);
    }

    void paintRow(juce::Graphics& g, const PlacedRow& pr, bool hasBorder, int width)
    {
        const auto& row = pr.row;
        const int y = pr.y;
        const auto accent = Colour::accent;
        const auto borderColour = juce::Colour(0xff232b34);

        auto drawLabelAndHint = [&]()
        {
            g.setColour(juce::Colour(0xffc3cdd6));
            g.setFont(ui::mono(9.0f));
            g.drawText(row.label, 0, y + 7, width, 11, juce::Justification::centredLeft, true);

            if (row.hint.isNotEmpty())
            {
                g.setColour(juce::Colour(0xff6b7682));
                g.setFont(ui::sans(9.5f));
                g.drawText(row.hint, 0, y + 21, width, 13, juce::Justification::centredLeft, true);
            }
        };

        switch (row.type)
        {
            case RowType::section:
                g.setColour(juce::Colour(0xff8b97a3));
                g.setFont(ui::mono(8.0f));
                g.drawText(row.label.toUpperCase(), 0, y, width, 10,
                           juce::Justification::centredLeft, false);
                g.setColour(borderColour);
                g.fillRect(0, y + 14, width, 1);
                break;

            case RowType::info:
                g.setColour(juce::Colour(0xffc3cdd6));
                g.setFont(ui::mono(9.0f));
                g.drawText(row.label, 0, y + 7, width / 2, 11, juce::Justification::centredLeft,
                           true);
                g.setColour(juce::Colour(0xff9fabb6));
                g.setFont(ui::mono(9.5f));
                g.drawText(row.value, width / 2, y + 7, width / 2, 11,
                           juce::Justification::centredRight, true);
                break;

            case RowType::toggle:
                drawLabelAndHint();
                g.setColour(row.flag ? ui::mix(juce::Colour(0xff10151a), accent, 0.13f)
                                     : juce::Colour(0xff10151a));
                g.fillRoundedRectangle(pr.control.toFloat(), 9.0f);
                g.setColour(row.flag ? ui::mix(juce::Colour(0xff333d47), accent, 0.38f)
                                     : juce::Colour(0xff333d47));
                g.drawRoundedRectangle(pr.control.toFloat(), 9.0f, 1.0f);
                g.setColour(row.flag ? accent : juce::Colour(0xff65717d));
                g.fillEllipse(static_cast<float>(row.flag ? pr.control.getRight() - 14
                                                          : pr.control.getX() + 2),
                              static_cast<float>(pr.control.getY() + 2), 12.0f, 12.0f);
                break;

            case RowType::segment:
                drawLabelAndHint();
                g.setColour(juce::Colour(0xff0a0f13));
                g.fillRoundedRectangle(pr.control.toFloat(), 4.0f);
                g.setColour(juce::Colour(0xff2b343e));
                g.drawRoundedRectangle(pr.control.toFloat(), 4.0f, 1.0f);

                for (size_t index = 0; index < pr.options.size(); ++index)
                {
                    const bool active = static_cast<int>(index) == row.active;

                    if (active)
                    {
                        g.setColour(ui::mix(juce::Colour(0xff161b21), accent, 0.13f));
                        g.fillRoundedRectangle(pr.options[index].toFloat(), 2.0f);
                    }

                    g.setColour(active ? accent : juce::Colour(0xff6f7a86));
                    g.setFont(ui::mono(8.0f));
                    g.drawText(row.options[index], pr.options[index],
                               juce::Justification::centred, false);
                }
                break;

            case RowType::select:
                drawLabelAndHint();
                g.setColour(juce::Colour(0xff0a0f13));
                g.fillRoundedRectangle(pr.control.toFloat(), 3.0f);
                g.setColour(juce::Colour(0xff2b343e));
                g.drawRoundedRectangle(pr.control.toFloat(), 3.0f, 1.0f);
                g.setColour(juce::Colour(0xffbfc9d2));
                g.setFont(ui::sans(10.0f));
                g.drawText(row.active >= 0 && row.active < static_cast<int>(row.options.size())
                               ? row.options[static_cast<size_t>(row.active)]
                               : juce::String(),
                           pr.control.getX() + 8, pr.control.getY(), pr.control.getWidth() - 26,
                           pr.control.getHeight(), juce::Justification::centredLeft, true);
                ui::drawIcon(g, Icon::chevronDown,
                             juce::Rectangle<float>(
                                 static_cast<float>(pr.control.getRight() - 17),
                                 static_cast<float>(pr.control.getY() + 8), 9.0f, 9.0f),
                             juce::Colour(0xff5f6b77), 1.0f);
                break;

            case RowType::slider:
            {
                drawLabelAndHint();
                const float alpha = row.disabled ? 0.4f : 1.0f;
                const float cy = static_cast<float>(pr.control.getCentreY());
                g.setColour(juce::Colour(0xff35404b).withMultipliedAlpha(alpha));
                g.fillRoundedRectangle(static_cast<float>(pr.control.getX()), cy - 1.5f,
                                       static_cast<float>(pr.control.getWidth()), 3.0f, 2.0f);
                const float normalized = row.maxValue > row.minValue
                                             ? juce::jlimit(0.0f, 1.0f,
                                                            (row.number - row.minValue)
                                                                / (row.maxValue - row.minValue))
                                             : 0.0f;
                const float thumbX = static_cast<float>(pr.control.getX())
                                     + static_cast<float>(pr.control.getWidth()) * normalized;
                g.setColour(accent.withMultipliedAlpha(alpha));
                g.fillEllipse(thumbX - 5.0f, cy - 5.0f, 10.0f, 10.0f);
                g.setColour(juce::Colour(0xff9aa6b1).withMultipliedAlpha(alpha));
                g.setFont(ui::mono(9.0f));
                g.drawText(row.value, width - 48, static_cast<int>(cy) - 7, 48, 14,
                           juce::Justification::centredRight, false);
                break;
            }

            case RowType::swatches:
            {
                const int count = row.swatchKind == 0 ? 4 : 8;

                for (int index = 0; index < count && index < static_cast<int>(pr.swatches.size());
                     ++index)
                {
                    const auto& rect = pr.swatches[static_cast<size_t>(index)];
                    const auto colour = row.swatchKind == 0 ? accentColours[index]
                                                            : colorValues[index];
                    const bool active = index == row.active;

                    g.setColour(ui::mix(juce::Colour(0xff0e1318), colour, active ? 0.06f : 0.0f));
                    g.fillRoundedRectangle(rect.toFloat(), 4.0f);
                    g.setColour(active ? ui::mix(juce::Colour(0xff29323b), colour, 0.55f)
                                       : juce::Colour(0xff29323b));
                    g.drawRoundedRectangle(rect.toFloat(), 4.0f, 1.0f);

                    const float cx = static_cast<float>(rect.getCentreX());
                    g.setColour(colour.withAlpha(active ? 0.24f : 0.12f));
                    g.fillEllipse(cx - 11.0f, static_cast<float>(rect.getY() + 4), 22.0f, 22.0f);
                    g.setColour(colour);
                    g.fillEllipse(cx - 8.0f, static_cast<float>(rect.getY() + 7), 16.0f, 16.0f);

                    g.setColour(active ? juce::Colour(0xffd3dce4) : juce::Colour(0xff6c7783));
                    g.setFont(ui::mono(8.0f));
                    g.drawText(row.swatchKind == 0 ? accentLabels[index] : colorLabels[index],
                               rect.getX(), rect.getY() + 28, rect.getWidth(), 11,
                               juce::Justification::centred, false);
                }
                break;
            }

            case RowType::note:
                g.setColour(juce::Colour(0xff65707c));
                g.setFont(ui::sans(9.5f));
                g.drawText(row.text, 0, y, width, 14, juce::Justification::centredLeft, true);
                break;

            case RowType::actions:
            case RowType::buttonRow:
                if (row.type == RowType::buttonRow)
                    drawLabelAndHint();

                for (size_t index = 0; index < pr.buttons.size()
                                         && index < row.buttons.size();
                     ++index)
                {
                    const auto& button = row.buttons[index];
                    paintButton(g, pr.buttons[index], button.label, button.icon, button.primary,
                                button.danger, row.disabled);
                }
                break;
        }

        if (hasBorder && isRegularRow(row.type))
        {
            g.setColour(borderColour.withAlpha(0.55f));
            g.fillRect(0, y + pr.height - 1, width, 1);
        }
    }

    void paintBody(juce::Graphics& g)
    {
        const int width = owner.getWidth();
        const int x = treeWidth();
        const int top = bodyTop() + pageHeadHeight;
        const int viewWidth = width - x;
        const int viewHeight = bodyBottom() - top;

        paintPageBackground(g);
        paintPageHead(g);

        const auto placed = layoutBody(viewWidth - 32);
        const float maxScroll = pageMaxScroll();
        pageScroll = juce::jlimit(0.0f, maxScroll, pageScroll);

        g.saveState();
        g.reduceClipRegion(x, top, viewWidth, viewHeight);
        g.addTransform(juce::AffineTransform::translation(static_cast<float>(x + 16),
                                                         static_cast<float>(top + 9) - pageScroll));

        const int contentWidth = viewWidth - 32;

        for (size_t index = 0; index < placed.size(); ++index)
        {
            const bool hasBorder = index + 1 < placed.size() && isRegularRow(placed[index].row.type)
                                   && isRegularRow(placed[index + 1].row.type);
            paintRow(g, placed[index], hasBorder, contentWidth);
        }

        g.restoreState();

        if (maxScroll > 0.5f)
        {
            const float total = static_cast<float>(9 + bodyContentHeight() + 16);
            const float thumbHeight = juce::jmax(28.0f, viewHeight * (viewHeight / total));
            const float thumbY = top + (pageScroll / maxScroll) * (viewHeight - thumbHeight);
            g.setColour(juce::Colour(0xff2c353f));
            g.fillRoundedRectangle(static_cast<float>(width - 6), thumbY, 4.0f, thumbHeight,
                                   2.0f);
        }
    }

    void paintFooter(juce::Graphics& g)
    {
        const int width = owner.getWidth();
        const int top = bodyBottom();
        g.setColour(juce::Colour(0xff0b0f13));
        g.fillRect(0, top, width, footerHeight);
        g.setColour(juce::Colour(0xff262e37));
        g.fillRect(0, top, width, 1);

        for (const auto& item : footerButtons())
            paintButton(g, item.rect, item.button.label, item.button.icon, item.button.primary,
                        item.button.danger, item.disabled);
    }

    void paint(juce::Graphics& g)
    {
        g.fillAll(juce::Colour(0xff0a0e12));
        paintHeader(g);
        paintTree(g);
        paintBody(g);
        paintFooter(g);
    }

    // ── Input ───────────────────────────────────────────────────────────────
    void mouseDown(const juce::MouseEvent& event)
    {
        const int width = owner.getWidth();
        dragAction = Action::none;

        if (event.y < headerHeight)
        {
            const auto mode = modeRects();

            if (mode.first.contains(event.getPosition()))
            {
                advanced = false;

                if (defFor(page).advanced)
                {
                    page = Page::themes;
                    pageScroll = 0.0f;
                    treeScroll = 0.0f;
                }

                owner.repaint();
                return;
            }

            if (mode.second.contains(event.getPosition()))
            {
                advanced = true;
                owner.repaint();
                return;
            }

            return;
        }

        if (event.y >= bodyBottom())
        {
            for (const auto& item : footerButtons())
            {
                if (item.disabled || !item.rect.contains(event.getPosition()))
                    continue;

                doAction(item.button.action, 0);
                return;
            }

            return;
        }

        if (event.x < treeWidth())
        {
            const auto tree = layoutTree();

            for (const auto& link : tree.links)
            {
                const juce::Rectangle<int> hit(link.rect.getX(),
                                               link.rect.getY() + bodyTop()
                                                   - juce::roundToInt(treeScroll),
                                               link.rect.getWidth(), link.rect.getHeight());

                if (hit.contains(event.getPosition()))
                {
                    if (page != link.page)
                    {
                        page = link.page;
                        pageScroll = 0.0f;
                        owner.repaint();
                    }

                    return;
                }
            }

            return;
        }

        const int tree = treeWidth();
        const int contentX = tree + 16;
        const int contentTop = bodyTop() + pageHeadHeight + 9;
        const int cx = event.x - contentX;
        const int cy = event.y - contentTop + juce::roundToInt(pageScroll);
        const auto placed = layoutBody(width - tree - 32);

        for (const auto& pr : placed)
        {
            if (cy < pr.y || cy >= pr.y + pr.height)
                continue;

            const auto& row = pr.row;

            switch (row.type)
            {
                case RowType::toggle:
                    if (pr.control.expanded(4).contains(cx, cy))
                        doAction(row.action, 0);
                    break;

                case RowType::segment:
                    for (size_t index = 0; index < pr.options.size(); ++index)
                        if (pr.options[index].expanded(2).contains(cx, cy))
                        {
                            doAction(row.action, static_cast<int>(index));
                            break;
                        }
                    break;

                case RowType::select:
                    if (pr.control.contains(cx, cy) && !row.options.empty())
                    {
                        juce::PopupMenu menu;

                        for (size_t index = 0; index < row.options.size(); ++index)
                            menu.addItem(static_cast<int>(index) + 1, row.options[index], true,
                                         static_cast<int>(index) == row.active);

                        const Action action = row.action;
                        juce::Component::SafePointer<SettingsPanel> safe(&owner);
                        menu.showMenuAsync(juce::PopupMenu::Options(), [safe, action](int result)
                        {
                            if (safe != nullptr && result > 0)
                                safe->impl->doAction(action, result - 1);
                        });
                    }
                    break;

                case RowType::slider:
                    if (!row.disabled && pr.control.expanded(0, 6).contains(cx, cy))
                    {
                        dragAction = row.action;
                        dragRect = { contentX + pr.control.getX(),
                                     contentTop + pr.control.getY()
                                         - juce::roundToInt(pageScroll),
                                     pr.control.getWidth(), pr.control.getHeight() };
                        dragMin = row.minValue;
                        dragMax = row.maxValue;

                        if (dragAction == Action::clickLevel && owner.onBeforeEdit)
                            owner.onBeforeEdit();

                        const float normalized =
                            juce::jlimit(0.0f, 1.0f,
                                         static_cast<float>(cx - pr.control.getX())
                                             / static_cast<float>(juce::jmax(1, pr.control.getWidth())));
                        setSliderValue(dragAction, dragMin + normalized * (dragMax - dragMin));
                    }
                    break;

                case RowType::swatches:
                    for (size_t index = 0; index < pr.swatches.size(); ++index)
                        if (pr.swatches[index].contains(cx, cy))
                        {
                            doAction(row.action, static_cast<int>(index));
                            break;
                        }
                    break;

                case RowType::actions:
                case RowType::buttonRow:
                    for (size_t index = 0; index < pr.buttons.size()
                                             && index < row.buttons.size();
                         ++index)
                        if (pr.buttons[index].expanded(2).contains(cx, cy))
                        {
                            doAction(row.buttons[index].action, 0);
                            break;
                        }
                    break;

                default:
                    break;
            }

            return;
        }
    }

    void mouseDrag(const juce::MouseEvent& event)
    {
        if (dragAction == Action::none || dragRect.getWidth() <= 0)
            return;

        const float normalized = juce::jlimit(
            0.0f, 1.0f,
            static_cast<float>(event.x - dragRect.getX()) / static_cast<float>(dragRect.getWidth()));
        setSliderValue(dragAction, dragMin + normalized * (dragMax - dragMin));
    }

    void mouseUp() { dragAction = Action::none; }

    void mouseWheel(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
    {
        if (event.x < treeWidth())
        {
            treeScroll = juce::jlimit(0.0f, treeMaxScroll(), treeScroll - wheel.deltaY * 160.0f);
        }
        else
        {
            pageScroll = juce::jlimit(0.0f, pageMaxScroll(), pageScroll - wheel.deltaY * 200.0f);
        }

        owner.repaint();
    }

    void setPageForSnapshot(int index)
    {
        treeScroll = 0.0f;
        pageScroll = 0.0f;

        switch (index)
        {
            case 1: page = Page::projectMetronome; break;
            case 2: page = Page::projectRecord; break;
            case 3: page = Page::audioDevices; break;
            case 4: page = Page::fileAdvanced; break;
            case 5: page = Page::projectMetronome; pageScroll = 10000.0f; break;
            case 6: page = Page::fileAdvanced; pageScroll = 10000.0f; break;
            default: page = Page::themes; advanced = false; break;
        }
        owner.repaint();
    }
};

SettingsPanel::SettingsPanel(Project& projectToUse, AudioEngine& engineToUse)
    : impl(std::make_unique<Impl>(*this, projectToUse, engineToUse))
{
}

SettingsPanel::~SettingsPanel() = default;

void SettingsPanel::paint(juce::Graphics& g) { impl->paint(g); }

void SettingsPanel::mouseDown(const juce::MouseEvent& event) { impl->mouseDown(event); }

void SettingsPanel::mouseDrag(const juce::MouseEvent& event) { impl->mouseDrag(event); }

void SettingsPanel::mouseUp(const juce::MouseEvent&) { impl->mouseUp(); }

void SettingsPanel::mouseWheelMove(const juce::MouseEvent& event,
                                   const juce::MouseWheelDetails& wheel)
{
    impl->mouseWheel(event, wheel);
}

void SettingsPanel::mouseMove(const juce::MouseEvent&)
{
    setMouseCursor(juce::MouseCursor::NormalCursor);
}

void SettingsPanel::setPageForSnapshot(int index) { impl->setPageForSnapshot(index); }
} // namespace tandem
