#include "ReaScriptEngine.h"
#include "ProjectIO.h"

#include <lua.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>

namespace tandem
{
namespace
{
constexpr double ppqPerBeat = 960.0;
constexpr uintptr_t itemShift = 20;
constexpr uintptr_t itemMask = (uintptr_t(1) << itemShift) - 1;
constexpr int maxScriptBars = 4096;

juce::File defaultAppRoot()
{
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
        .getChildFile("Tandem");
}

const juce::Colour scriptTrackColours[] = {
    juce::Colour(0xfff0a35f), juce::Colour(0xff68c9a6), juce::Colour(0xff7ea2ff),
    juce::Colour(0xfff37996), juce::Colour(0xffb18cf2), juce::Colour(0xff93a0ad),
    juce::Colour(0xffe5cf6b)
};
} // namespace

struct ReaScriptEngine::Impl
{
    struct ApiEntry
    {
        const char* name;
        lua_CFunction function;
    };

    Project& project;
    Host host;
    juce::File appRoot;
    juce::File resourcePath;
    bool resourcePathSet = false;
    juce::String console;
    bool modified = false;
    double fallbackPositionSeconds = 0.0;
    int fallbackPlayState = 0;
    double projectSampleRate = 44100.0;
    bool extStateLoaded = false;
    std::map<juce::String, std::map<juce::String, juce::String>> extState;
    lua_State* deferredState = nullptr;
    std::vector<int> deferredRefs;
    bool executing = false;

    struct ExecutionGuard
    {
        bool& flag;

        explicit ExecutionGuard(bool& value)
            : flag(value)
        {
            flag = true;
        }

        ~ExecutionGuard() { flag = false; }
    };

    explicit Impl(Project& projectToUse)
        : project(projectToUse), appRoot(defaultAppRoot()), resourcePath(appRoot)
    {
    }

    ~Impl() { releaseDeferredState(); }

    void releaseDeferredState()
    {
        if (deferredState != nullptr)
            lua_close(deferredState);

        deferredState = nullptr;
        deferredRefs.clear();
    }

    //==========================================================================
    // Small helpers

    static Impl* self(lua_State* L)
    {
        return static_cast<Impl*>(lua_touserdata(L, lua_upvalueindex(1)));
    }

    double bpm() const { return juce::jmax(20.0, project.bpm.load()); }
    double beatsPerBar() const { return static_cast<double>(juce::jmax(1, project.beatsPerBar.load())); }
    double secondsForBeats(double beats) const { return beats * 60.0 / bpm(); }
    double beatsForSeconds(double seconds) const { return seconds * bpm() / 60.0; }

    double playPositionSeconds() const
    {
        return host.getPlayPositionSeconds ? host.getPlayPositionSeconds() : fallbackPositionSeconds;
    }

    void seekSeconds(double seconds)
    {
        seconds = juce::jmax(0.0, seconds);
        fallbackPositionSeconds = seconds;

        if (host.setEditCursorSeconds)
            host.setEditCursorSeconds(seconds);
    }

    int playState() const
    {
        return host.getPlayState ? host.getPlayState() : fallbackPlayState;
    }

    void startPlayback()
    {
        if (host.play)
            host.play();
        else
            fallbackPlayState = 1;
    }

    void togglePlayback()
    {
        if (host.togglePlay)
            host.togglePlay();
        else
            fallbackPlayState = fallbackPlayState == 1 ? 0 : 1;
    }

    void stopPlayback()
    {
        if (host.stop)
            host.stop();
        else
            fallbackPlayState = 0;
    }

    void appendOutput(const juce::String& text)
    {
        console += text;

        if (console.length() > 65536)
            console = console.substring(console.length() - 32768);
    }

    void markModified() { modified = true; }

    static void pushHandle(lua_State* L, uintptr_t handle)
    {
        lua_pushlightuserdata(L, reinterpret_cast<void*>(handle));
    }

    static uintptr_t toHandle(lua_State* L, int index)
    {
        if (lua_islightuserdata(L, index))
            return reinterpret_cast<uintptr_t>(lua_touserdata(L, index));

        if (lua_isnumber(L, index))
            return static_cast<uintptr_t>(static_cast<int64_t>(lua_tonumber(L, index)));

        return 0;
    }

    static double num(lua_State* L, int index, double fallback = 0.0)
    {
        return lua_isnoneornil(L, index) ? fallback : lua_tonumber(L, index);
    }

    static bool flag(lua_State* L, int index, bool fallback = false)
    {
        return lua_isnoneornil(L, index) ? fallback : lua_toboolean(L, index) != 0;
    }

    static int integer(lua_State* L, int index, int fallback = 0)
    {
        return lua_isnoneornil(L, index) ? fallback : static_cast<int>(lua_tointeger(L, index));
    }

    static juce::String string(lua_State* L, int index)
    {
        if (lua_isnoneornil(L, index))
            return {};

        size_t length = 0;
        const char* text = luaL_tolstring(L, index, &length);
        juce::String result = juce::String::fromUTF8(text != nullptr ? text : "",
                                                     static_cast<int>(length));
        lua_pop(L, 1);
        return result;
    }

    Track* trackFromArg(lua_State* L, int index, int* trackIndex = nullptr)
    {
        const uintptr_t handle = toHandle(L, index);

        if (handle == 0 || (handle >> itemShift) != 0)
            return nullptr;

        const int ti = static_cast<int>(handle - 1);

        if (ti < 0 || ti >= static_cast<int>(project.tracks.size()))
            return nullptr;

        if (trackIndex != nullptr)
            *trackIndex = ti;

        return project.tracks[static_cast<size_t>(ti)].get();
    }

    bool itemFromArg(lua_State* L, int index, Track*& track, Clip*& clip, int& ti, int& ci)
    {
        const uintptr_t handle = toHandle(L, index);

        if (handle == 0 || (handle >> itemShift) == 0)
            return false;

        ti = static_cast<int>(((handle >> itemShift) & 0xfff) - 1);
        ci = static_cast<int>((handle & itemMask) - 1);

        if (ti < 0 || ti >= static_cast<int>(project.tracks.size()))
            return false;

        track = project.tracks[static_cast<size_t>(ti)].get();

        if (ci < 0 || ci >= static_cast<int>(track->clips.size()))
            return false;

        clip = &track->clips[static_cast<size_t>(ci)];
        return true;
    }

    static uintptr_t itemHandle(int trackIndex, int clipIndex)
    {
        return (static_cast<uintptr_t>(trackIndex + 1) << itemShift)
               | static_cast<uintptr_t>(clipIndex + 1);
    }

    static uintptr_t trackHandle(int trackIndex)
    {
        return static_cast<uintptr_t>(trackIndex + 1);
    }

    void extendBarsFor(const Clip& clip)
    {
        const double end = clip.start + clip.length;
        const int needed = static_cast<int>(std::ceil(end / beatsPerBar()));

        if (needed > project.bars.load())
            project.bars.store(juce::jlimit(1, maxScriptBars, needed));
    }

    static int nativeColour(const juce::Colour& colour)
    {
        return (static_cast<int>(colour.getRed()) & 0xff)
               | ((static_cast<int>(colour.getGreen()) & 0xff) << 8)
               | ((static_cast<int>(colour.getBlue()) & 0xff) << 16) | 0x1000000;
    }

    static juce::Colour colourFromNative(double value)
    {
        const uint32_t v = static_cast<uint32_t>(static_cast<int64_t>(value));
        return juce::Colour::fromRGB(static_cast<uint8_t>(v & 0xff),
                                     static_cast<uint8_t>((v >> 8) & 0xff),
                                     static_cast<uint8_t>((v >> 16) & 0xff));
    }

    juce::File extStateFile() const { return appRoot.getChildFile("reaper-extstate.json"); }

    void loadExtState()
    {
        if (extStateLoaded)
            return;

        extStateLoaded = true;
        extState.clear();
        const auto file = extStateFile();

        if (!file.existsAsFile())
            return;

        auto parsed = juce::JSON::parse(file.loadFileAsString());

        if (auto* array = parsed.getArray())
            for (const auto& item : *array)
                if (auto* object = item.getDynamicObject())
                {
                    const auto section = object->getProperty("section").toString();
                    const auto key = object->getProperty("key").toString();

                    if (section.isNotEmpty() && key.isNotEmpty())
                        extState[section][key] = object->getProperty("value").toString();
                }
    }

    void saveExtState() const
    {
        juce::Array<juce::var> array;

        for (const auto& section : extState)
            for (const auto& entry : section.second)
            {
                auto* object = new juce::DynamicObject();
                object->setProperty("section", section.first);
                object->setProperty("key", entry.first);
                object->setProperty("value", entry.second);
                array.add(juce::var(object));
            }

        appRoot.createDirectory();
        extStateFile().replaceWithText(juce::JSON::toString(juce::var(array)));
    }

    //==========================================================================
    // Lua runtime helpers

    static int luaTraceback(lua_State* L)
    {
        const char* message = lua_tostring(L, 1);

        if (message == nullptr)
        {
            if (luaL_callmeta(L, 1, "__tostring") && lua_type(L, -1) == LUA_TSTRING)
                return 1;

            message = lua_pushfstring(L, "(error object is a %s value)", luaL_typename(L, 1));
        }

        luaL_traceback(L, L, message, 1);
        return 1;
    }

    static int luaOsExit(lua_State* L)
    {
        return luaL_error(L, "os.exit is disabled in Tandem scripts.");
    }

    static int luaPrint(lua_State* L)
    {
        auto* engine = self(L);
        const int count = lua_gettop(L);
        juce::String line;

        for (int index = 1; index <= count; ++index)
        {
            if (index > 1)
                line += "\t";

            size_t length = 0;
            const char* text = luaL_tolstring(L, index, &length);
            line += juce::String::fromUTF8(text != nullptr ? text : "", static_cast<int>(length));
            lua_pop(L, 1);
        }

        line += "\n";

        if (engine != nullptr)
            engine->appendOutput(line);

        return 0;
    }

    bool run(const juce::String& code,
             const juce::File& sourceFile,
             const juce::String& chunkLabel,
             juce::String& error)
    {
        error.clear();

        if (executing)
        {
            error = "A script is already running.";
            appendOutput("Error: " + error + "\n");
            return false;
        }

        releaseDeferredState();
        ExecutionGuard execution(executing);
        lua_State* L = luaL_newstate();

        if (L == nullptr)
        {
            error = "Lua could not start.";
            appendOutput("Error: " + error + "\n");
            return false;
        }

        deferredState = L;
        luaL_openlibs(L);

        // Tandem must stay open even when a script calls os.exit.
        lua_getglobal(L, "os");

        if (lua_istable(L, -1))
        {
            lua_pushcfunction(L, &Impl::luaOsExit);
            lua_setfield(L, -2, "exit");
        }

        lua_pop(L, 1);

        // Installed add-ons can require sibling Lua files next to the script.
        if (sourceFile != juce::File())
        {
            const auto scriptDir = sourceFile.getParentDirectory()
                                       .getFullPathName()
                                       .replaceCharacter('\\', '/');
            lua_getglobal(L, "package");
            lua_getfield(L, -1, "path");
            const char* currentPath = lua_tostring(L, -1);
            juce::String searchPath = scriptDir + "/?.lua;" + scriptDir + "/?/init.lua;";

            if (currentPath != nullptr)
                searchPath += currentPath;

            lua_pop(L, 2);
            lua_getglobal(L, "package");
            lua_pushstring(L, searchPath.toRawUTF8());
            lua_setfield(L, -2, "path");
            lua_pop(L, 1);
        }

        lua_pushlightuserdata(L, this);
        lua_pushcclosure(L, &Impl::luaPrint, 1);
        lua_setglobal(L, "print");

        lua_newtable(L);
        registerApi(L);
        lua_setglobal(L, "reaper");

        lua_pushcfunction(L, &Impl::luaTraceback);
        const int errorFunction = lua_gettop(L);

        juce::String chunkName = sourceFile != juce::File()
                                     ? "@" + sourceFile.getFullPathName()
                                     : (chunkLabel.isNotEmpty() ? "=" + chunkLabel : "=script");
        const char* bytes = code.toRawUTF8();
        const size_t byteCount = std::strlen(bytes);

        int status = luaL_loadbufferx(L, bytes, byteCount, chunkName.toRawUTF8(), "t");

        if (status != LUA_OK)
        {
            const char* message = lua_tostring(L, -1);
            error = juce::String::fromUTF8(message != nullptr ? message
                                                              : "The script could not be loaded.");
            appendOutput("Error: " + error + "\n");
            lua_close(L);
            deferredState = nullptr;
            deferredRefs.clear();
            return false;
        }

        status = lua_pcall(L, 0, 0, errorFunction);

        if (status != LUA_OK)
        {
            const char* message = lua_tostring(L, -1);
            error = juce::String::fromUTF8(message != nullptr ? message : "The script failed.");
            appendOutput("Error: " + error + "\n");
            lua_close(L);
            deferredState = nullptr;
            deferredRefs.clear();
            return false;
        }

        if (deferredRefs.empty())
        {
            lua_close(L);
            deferredState = nullptr;
        }

        return true;
    }

    bool runDeferred()
    {
        if (executing || deferredState == nullptr || deferredRefs.empty())
            return true;

        ExecutionGuard execution(executing);
        lua_State* L = deferredState;
        std::vector<int> refs;
        refs.swap(deferredRefs);
        lua_pushcfunction(L, &Impl::luaTraceback);
        const int errorFunction = lua_gettop(L);

        for (int ref : refs)
        {
            lua_rawgeti(L, LUA_REGISTRYINDEX, ref);
            const int status = lua_pcall(L, 0, 0, errorFunction);
            luaL_unref(L, LUA_REGISTRYINDEX, ref);

            if (status != LUA_OK)
            {
                const char* message = lua_tostring(L, -1);
                const juce::String text = juce::String::fromUTF8(
                    message != nullptr ? message : "The script failed.");
                lua_pop(L, 1);
                appendOutput("Error: " + text + "\n");
                lua_settop(L, 0);
                releaseDeferredState();
                return false;
            }
        }

        lua_settop(L, 0);

        if (deferredRefs.empty())
            releaseDeferredState();

        return true;
    }

    void registerFunction(lua_State* L, const char* name, lua_CFunction function)
    {
        lua_pushlightuserdata(L, this);
        lua_pushcclosure(L, function, 1);
        lua_setfield(L, -2, name);

        lua_pushlightuserdata(L, this);
        lua_pushcclosure(L, function, 1);
        const juce::String legacy = juce::String("RPR_") + name;
        lua_setglobal(L, legacy.toRawUTF8());
    }

    void registerApi(lua_State* L)
    {
        size_t count = 0;
        const auto* table = apiTable(count);

        for (size_t index = 0; index < count; ++index)
            registerFunction(L, table[index].name, table[index].function);
    }

    //==========================================================================
    // API functions

    static int apiShowConsoleMsg(lua_State* L);
    static int apiClearConsole(lua_State* L);
    static int apiAPIExists(lua_State* L);
    static int apiGetAppVersion(lua_State* L);
    static int apiGetOS(lua_State* L);
    static int apiGetResourcePath(lua_State* L);
    static int apiGetProjectName(lua_State* L);
    static int apiGetProjectPath(lua_State* L);
    static int apiGetProjectLength(lua_State* L);
    static int apiGetProjectTimeSignature(lua_State* L);
    static int apiGetProjectTimeSignature2(lua_State* L);
    static int apiSetCurrentBPM(lua_State* L);
    static int apiGetSetProjectInfo(lua_State* L);
    static int apiGetSetProjectInfo_String(lua_State* L);
    static int apiGetSetProjectNotes(lua_State* L);
    static int apiGetSet_LoopTimeRange(lua_State* L);
    static int apiGetSet_LoopTimeRange2(lua_State* L);
    static int apiMain_SaveProject(lua_State* L);
    static int apiMarkProjectDirty(lua_State* L);
    static int apiPreventUIRefresh(lua_State* L);
    static int apiUpdateArrange(lua_State* L);
    static int apiUpdateTimeline(lua_State* L);
    static int apiUndo_BeginBlock(lua_State* L);
    static int apiUndo_EndBlock(lua_State* L);
    static int apiUndo_OnStateChangeEx(lua_State* L);
    static int apiGetUserInputs(lua_State* L);
    static int apiGetPlayState(lua_State* L);
    static int apiGetPlayPosition(lua_State* L);
    static int apiGetPlayPosition2(lua_State* L);
    static int apiGetCursorPosition(lua_State* L);
    static int apiSetEditCurPos(lua_State* L);
    static int apiMoveEditCursor(lua_State* L);
    static int apiGoToMarker(lua_State* L);
    static int apiDefer(lua_State* L);
    static int apiCountSelectedMediaItems(lua_State* L);
    static int apiGetSelectedMediaItem(lua_State* L);
    static int apiSelectAllMediaItems(lua_State* L);
    static int apiSetMediaItemSelected(lua_State* L);
    static int apiIsMediaItemSelected(lua_State* L);
    static int apiCountMediaItems(lua_State* L);
    static int apiGetMediaItem(lua_State* L);
    static int apiCountSelectedTracks(lua_State* L);
    static int apiGetSelectedTrack(lua_State* L);
    static int apiSetTrackSelected(lua_State* L);
    static int apiSetOnlyTrackSelected(lua_State* L);
    static int apiIsTrackSelected(lua_State* L);
    static int apiOnPlayButton(lua_State* L);
    static int apiOnStopButton(lua_State* L);
    static int apiOnPauseButton(lua_State* L);
    static int apiMain_OnCommand(lua_State* L);
    static int apiTimeMap_QNToTime(lua_State* L);
    static int apiTimeMap_timeToQN(lua_State* L);
    static int apiTimeMap2_QNToTime(lua_State* L);
    static int apiTimeMap2_timeToQN(lua_State* L);
    static int apiTimeMap2_beatsToTime(lua_State* L);
    static int apiTimeMap2_timeToBeats(lua_State* L);
    static int apiCountProjectMarkers(lua_State* L);
    static int apiEnumProjectMarkers(lua_State* L);
    static int apiEnumProjectMarkers2(lua_State* L);
    static int apiEnumProjectMarkers3(lua_State* L);
    static int apiAddProjectMarker(lua_State* L);
    static int apiAddProjectMarker2(lua_State* L);
    static int apiSetProjectMarker(lua_State* L);
    static int apiSetProjectMarker2(lua_State* L);
    static int apiSetProjectMarker3(lua_State* L);
    static int apiDeleteProjectMarker(lua_State* L);
    static int apiDeleteProjectMarkerByIndex(lua_State* L);
    static int apiCountTracks(lua_State* L);
    static int apiGetTrack(lua_State* L);
    static int apiInsertTrackAtIndex(lua_State* L);
    static int apiDeleteTrack(lua_State* L);
    static int apiGetTrackName(lua_State* L);
    static int apiGetSetMediaTrackInfo_String(lua_State* L);
    static int apiGetMediaTrackInfo_Value(lua_State* L);
    static int apiSetMediaTrackInfo_Value(lua_State* L);
    static int apiCountTrackMediaItems(lua_State* L);
    static int apiGetTrackMediaItem(lua_State* L);
    static int apiAddMediaItemToTrack(lua_State* L);
    static int apiDeleteTrackMediaItem(lua_State* L);
    static int apiGetMediaItem_Track(lua_State* L);
    static int apiGetMediaItemInfo_Value(lua_State* L);
    static int apiSetMediaItemInfo_Value(lua_State* L);
    static int apiGetSetMediaItemInfo_String(lua_State* L);
    static int apiGetActiveTake(lua_State* L);
    static int apiGetTake(lua_State* L);
    static int apiGetMediaItemTake(lua_State* L);
    static int apiGetMediaItemNumTakes(lua_State* L);
    static int apiGetTakeName(lua_State* L);
    static int apiGetSetMediaItemTakeInfo_String(lua_State* L);
    static int apiGetMediaItemTakeInfo_Value(lua_State* L);
    static int apiSetMediaItemTakeInfo_Value(lua_State* L);
    static int apiTakeIsMIDI(lua_State* L);
    static int apiGetMediaItemTake_Source(lua_State* L);
    static int apiGetMediaSourceFileName(lua_State* L);
    static int apiGetMediaSourceLength(lua_State* L);
    static int apiGetMediaSourceNumChannels(lua_State* L);
    static int apiGetMediaSourceSampleRate(lua_State* L);
    static int apiMIDI_CountEvts(lua_State* L);
    static int apiMIDI_GetNote(lua_State* L);
    static int apiMIDI_SetNote(lua_State* L);
    static int apiMIDI_InsertNote(lua_State* L);
    static int apiMIDI_DeleteNote(lua_State* L);
    static int apiMIDI_Sort(lua_State* L);
    static int apiColorToNative(lua_State* L);
    static int apiColorFromNative(lua_State* L);
    static int apiGetExtState(lua_State* L);
    static int apiSetExtState(lua_State* L);
    static int apiDeleteExtState(lua_State* L);
    static int apiHasExtState(lua_State* L);
    static int apiGetProjExtState(lua_State* L);
    static int apiSetProjExtState(lua_State* L);
    static int apiEnumProjExtState(lua_State* L);

    static int loopTimeRangeImpl(Impl& engine, lua_State* L, int argOffset);
    static int enumMarkerImpl(lua_State* L, bool withColor, bool skipProjectArg);
    static int addMarkerImpl(lua_State* L, bool withColor);
    static int setMarkerImpl(lua_State* L, int indexArg, int regionArg, int posArg, int nameArg);

    static const ApiEntry* apiTable(size_t& count)
    {
        static const ApiEntry table[] = {
            { "ShowConsoleMsg", &Impl::apiShowConsoleMsg },
            { "ClearConsole", &Impl::apiClearConsole },
            { "APIExists", &Impl::apiAPIExists },
            { "GetAppVersion", &Impl::apiGetAppVersion },
            { "GetOS", &Impl::apiGetOS },
            { "GetResourcePath", &Impl::apiGetResourcePath },
            { "GetProjectName", &Impl::apiGetProjectName },
            { "GetProjectPath", &Impl::apiGetProjectPath },
            { "GetProjectLength", &Impl::apiGetProjectLength },
            { "GetProjectTimeSignature", &Impl::apiGetProjectTimeSignature },
            { "GetProjectTimeSignature2", &Impl::apiGetProjectTimeSignature2 },
            { "SetCurrentBPM", &Impl::apiSetCurrentBPM },
            { "GetSetProjectInfo", &Impl::apiGetSetProjectInfo },
            { "GetSetProjectInfo_String", &Impl::apiGetSetProjectInfo_String },
            { "GetSetProjectNotes", &Impl::apiGetSetProjectNotes },
            { "GetSet_LoopTimeRange", &Impl::apiGetSet_LoopTimeRange },
            { "GetSet_LoopTimeRange2", &Impl::apiGetSet_LoopTimeRange2 },
            { "Main_SaveProject", &Impl::apiMain_SaveProject },
            { "MarkProjectDirty", &Impl::apiMarkProjectDirty },
            { "PreventUIRefresh", &Impl::apiPreventUIRefresh },
            { "UpdateArrange", &Impl::apiUpdateArrange },
            { "UpdateTimeline", &Impl::apiUpdateTimeline },
            { "Undo_BeginBlock", &Impl::apiUndo_BeginBlock },
            { "Undo_EndBlock", &Impl::apiUndo_EndBlock },
            { "Undo_OnStateChangeEx", &Impl::apiUndo_OnStateChangeEx },
            { "GetUserInputs", &Impl::apiGetUserInputs },
            { "GetPlayState", &Impl::apiGetPlayState },
            { "GetPlayPosition", &Impl::apiGetPlayPosition },
            { "GetPlayPosition2", &Impl::apiGetPlayPosition2 },
            { "GetCursorPosition", &Impl::apiGetCursorPosition },
            { "SetEditCurPos", &Impl::apiSetEditCurPos },
            { "MoveEditCursor", &Impl::apiMoveEditCursor },
            { "GoToMarker", &Impl::apiGoToMarker },
            { "defer", &Impl::apiDefer },
            { "CountSelectedMediaItems", &Impl::apiCountSelectedMediaItems },
            { "GetSelectedMediaItem", &Impl::apiGetSelectedMediaItem },
            { "SelectAllMediaItems", &Impl::apiSelectAllMediaItems },
            { "SetMediaItemSelected", &Impl::apiSetMediaItemSelected },
            { "IsMediaItemSelected", &Impl::apiIsMediaItemSelected },
            { "CountMediaItems", &Impl::apiCountMediaItems },
            { "GetMediaItem", &Impl::apiGetMediaItem },
            { "CountSelectedTracks", &Impl::apiCountSelectedTracks },
            { "GetSelectedTrack", &Impl::apiGetSelectedTrack },
            { "SetTrackSelected", &Impl::apiSetTrackSelected },
            { "SetOnlyTrackSelected", &Impl::apiSetOnlyTrackSelected },
            { "IsTrackSelected", &Impl::apiIsTrackSelected },
            { "OnPlayButton", &Impl::apiOnPlayButton },
            { "OnStopButton", &Impl::apiOnStopButton },
            { "OnPauseButton", &Impl::apiOnPauseButton },
            { "Main_OnCommand", &Impl::apiMain_OnCommand },
            { "TimeMap_QNToTime", &Impl::apiTimeMap_QNToTime },
            { "TimeMap_timeToQN", &Impl::apiTimeMap_timeToQN },
            { "TimeMap2_QNToTime", &Impl::apiTimeMap2_QNToTime },
            { "TimeMap2_timeToQN", &Impl::apiTimeMap2_timeToQN },
            { "TimeMap2_beatsToTime", &Impl::apiTimeMap2_beatsToTime },
            { "TimeMap2_timeToBeats", &Impl::apiTimeMap2_timeToBeats },
            { "CountProjectMarkers", &Impl::apiCountProjectMarkers },
            { "EnumProjectMarkers", &Impl::apiEnumProjectMarkers },
            { "EnumProjectMarkers2", &Impl::apiEnumProjectMarkers2 },
            { "EnumProjectMarkers3", &Impl::apiEnumProjectMarkers3 },
            { "AddProjectMarker", &Impl::apiAddProjectMarker },
            { "AddProjectMarker2", &Impl::apiAddProjectMarker2 },
            { "SetProjectMarker", &Impl::apiSetProjectMarker },
            { "SetProjectMarker2", &Impl::apiSetProjectMarker2 },
            { "SetProjectMarker3", &Impl::apiSetProjectMarker3 },
            { "DeleteProjectMarker", &Impl::apiDeleteProjectMarker },
            { "DeleteProjectMarkerByIndex", &Impl::apiDeleteProjectMarkerByIndex },
            { "CountTracks", &Impl::apiCountTracks },
            { "GetTrack", &Impl::apiGetTrack },
            { "InsertTrackAtIndex", &Impl::apiInsertTrackAtIndex },
            { "DeleteTrack", &Impl::apiDeleteTrack },
            { "GetTrackName", &Impl::apiGetTrackName },
            { "GetSetMediaTrackInfo_String", &Impl::apiGetSetMediaTrackInfo_String },
            { "GetMediaTrackInfo_Value", &Impl::apiGetMediaTrackInfo_Value },
            { "SetMediaTrackInfo_Value", &Impl::apiSetMediaTrackInfo_Value },
            { "CountTrackMediaItems", &Impl::apiCountTrackMediaItems },
            { "GetTrackMediaItem", &Impl::apiGetTrackMediaItem },
            { "AddMediaItemToTrack", &Impl::apiAddMediaItemToTrack },
            { "DeleteTrackMediaItem", &Impl::apiDeleteTrackMediaItem },
            { "GetMediaItem_Track", &Impl::apiGetMediaItem_Track },
            { "GetMediaItemInfo_Value", &Impl::apiGetMediaItemInfo_Value },
            { "SetMediaItemInfo_Value", &Impl::apiSetMediaItemInfo_Value },
            { "GetSetMediaItemInfo_String", &Impl::apiGetSetMediaItemInfo_String },
            { "GetActiveTake", &Impl::apiGetActiveTake },
            { "GetTake", &Impl::apiGetTake },
            { "GetMediaItemTake", &Impl::apiGetMediaItemTake },
            { "GetMediaItemNumTakes", &Impl::apiGetMediaItemNumTakes },
            { "GetTakeName", &Impl::apiGetTakeName },
            { "GetSetMediaItemTakeInfo_String", &Impl::apiGetSetMediaItemTakeInfo_String },
            { "GetMediaItemTakeInfo_Value", &Impl::apiGetMediaItemTakeInfo_Value },
            { "SetMediaItemTakeInfo_Value", &Impl::apiSetMediaItemTakeInfo_Value },
            { "TakeIsMIDI", &Impl::apiTakeIsMIDI },
            { "GetMediaItemTake_Source", &Impl::apiGetMediaItemTake_Source },
            { "GetMediaSourceFileName", &Impl::apiGetMediaSourceFileName },
            { "GetMediaSourceLength", &Impl::apiGetMediaSourceLength },
            { "GetMediaSourceNumChannels", &Impl::apiGetMediaSourceNumChannels },
            { "GetMediaSourceSampleRate", &Impl::apiGetMediaSourceSampleRate },
            { "MIDI_CountEvts", &Impl::apiMIDI_CountEvts },
            { "MIDI_GetNote", &Impl::apiMIDI_GetNote },
            { "MIDI_SetNote", &Impl::apiMIDI_SetNote },
            { "MIDI_InsertNote", &Impl::apiMIDI_InsertNote },
            { "MIDI_DeleteNote", &Impl::apiMIDI_DeleteNote },
            { "MIDI_Sort", &Impl::apiMIDI_Sort },
            { "ColorToNative", &Impl::apiColorToNative },
            { "ColorFromNative", &Impl::apiColorFromNative },
            { "GetExtState", &Impl::apiGetExtState },
            { "SetExtState", &Impl::apiSetExtState },
            { "DeleteExtState", &Impl::apiDeleteExtState },
            { "HasExtState", &Impl::apiHasExtState },
            { "GetProjExtState", &Impl::apiGetProjExtState },
            { "SetProjExtState", &Impl::apiSetProjExtState },
            { "EnumProjExtState", &Impl::apiEnumProjExtState }
        };

        count = sizeof(table) / sizeof(table[0]);
        return table;
    }
};

//==============================================================================
// Console and app helpers

int ReaScriptEngine::Impl::apiShowConsoleMsg(lua_State* L)
{
    auto* engine = self(L);

    if (lua_gettop(L) < 1 || lua_isnil(L, 1))
        return 0;

    const auto message = string(L, 1);

    if (message.isEmpty())
        engine->console.clear();
    else
        engine->appendOutput(message);

    return 0;
}

int ReaScriptEngine::Impl::apiClearConsole(lua_State* L)
{
    self(L)->console.clear();
    return 0;
}

int ReaScriptEngine::Impl::apiAPIExists(lua_State* L)
{
    const auto name = string(L, 1);
    lua_getglobal(L, "reaper");
    lua_getfield(L, -1, name.toRawUTF8());
    const bool exists = !lua_isnil(L, -1);
    lua_pushboolean(L, exists ? 1 : 0);
    return 1;
}

int ReaScriptEngine::Impl::apiGetAppVersion(lua_State* L)
{
    lua_pushliteral(L, "0.1.0/Tandem");
    return 1;
}

int ReaScriptEngine::Impl::apiGetOS(lua_State* L)
{
#if JUCE_WINDOWS
    lua_pushliteral(L, "Win64");
#elif JUCE_MAC
    lua_pushliteral(L, "OSX64");
#else
    lua_pushliteral(L, "Linux");
#endif
    return 1;
}

int ReaScriptEngine::Impl::apiGetResourcePath(lua_State* L)
{
    auto* engine = self(L);
    lua_pushstring(L, engine->resourcePath.getFullPathName().toRawUTF8());
    return 1;
}

//==============================================================================
// Project and transport

int ReaScriptEngine::Impl::apiGetProjectName(lua_State* L)
{
    lua_pushstring(L, self(L)->project.name.toRawUTF8());
    return 1;
}

int ReaScriptEngine::Impl::apiGetProjectPath(lua_State* L)
{
    auto* engine = self(L);
    const auto path = engine->project.projectFile != juce::File()
                          ? engine->project.projectFile.getParentDirectory()
                          : engine->appRoot;
    lua_pushstring(L, path.getFullPathName().toRawUTF8());
    return 1;
}

int ReaScriptEngine::Impl::apiGetProjectLength(lua_State* L)
{
    auto* engine = self(L);
    lua_pushnumber(L, engine->secondsForBeats(engine->project.lengthBeats()));
    return 1;
}

int ReaScriptEngine::Impl::apiGetProjectTimeSignature(lua_State* L)
{
    auto* engine = self(L);
    lua_pushnumber(L, engine->bpm());
    lua_pushnumber(L, engine->beatsPerBar());
    return 2;
}

int ReaScriptEngine::Impl::apiGetProjectTimeSignature2(lua_State* L)
{
    return apiGetProjectTimeSignature(L);
}

int ReaScriptEngine::Impl::apiSetCurrentBPM(lua_State* L)
{
    auto* engine = self(L);
    const double value = juce::jlimit(20.0, 1000.0, num(L, 2, engine->bpm()));
    engine->project.bpm.store(value);
    engine->markModified();
    return 0;
}

int ReaScriptEngine::Impl::apiGetSetProjectInfo(lua_State* L)
{
    auto* engine = self(L);
    const auto description = string(L, 2);
    const bool isSet = flag(L, 4, false);

    if (description == "PROJECT_SRATE")
    {
        if (isSet)
            engine->projectSampleRate = juce::jlimit(8000.0, 192000.0, num(L, 3, 44100.0));

        lua_pushnumber(L, engine->projectSampleRate);
        return 1;
    }

    if (description == "PROJECT_CHANNELS")
    {
        lua_pushnumber(L, 2.0);
        return 1;
    }

    lua_pushnumber(L, 0.0);
    return 1;
}

int ReaScriptEngine::Impl::apiGetSetProjectInfo_String(lua_State* L)
{
    auto* engine = self(L);
    const auto description = string(L, 2);
    const bool isSet = flag(L, 4, false);

    if (description == "PROJECT_NAME")
    {
        lua_pushboolean(L, 1);
        lua_pushstring(L, engine->project.name.toRawUTF8());
        return 2;
    }

    if (description == "PROJECT_TITLE")
    {
        if (isSet)
        {
            const auto value = string(L, 3);

            if (value.isNotEmpty())
            {
                engine->project.name = value;
                engine->markModified();
            }
        }

        lua_pushboolean(L, 1);
        lua_pushstring(L, engine->project.name.toRawUTF8());
        return 2;
    }

    if (description == "PROJECT_NOTES")
    {
        if (isSet)
        {
            engine->project.metadata.notes = string(L, 3);
            engine->markModified();
        }

        lua_pushboolean(L, 1);
        lua_pushstring(L, engine->project.metadata.notes.toRawUTF8());
        return 2;
    }

    lua_pushboolean(L, 0);
    lua_pushliteral(L, "");
    return 2;
}

int ReaScriptEngine::Impl::apiGetSetProjectNotes(lua_State* L)
{
    auto* engine = self(L);
    const bool isSet = flag(L, 2, false);

    if (isSet)
    {
        engine->project.metadata.notes = string(L, 3);
        engine->markModified();
    }

    lua_pushstring(L, engine->project.metadata.notes.toRawUTF8());
    return 1;
}

int ReaScriptEngine::Impl::loopTimeRangeImpl(Impl& engine, lua_State* L, int argOffset)
{
    const bool isSet = flag(L, argOffset + 1, false);
    const bool isLoop = flag(L, argOffset + 2, true);
    auto& start = isLoop ? engine.project.loopStart : engine.project.timeSelStart;
    auto& end = isLoop ? engine.project.loopEnd : engine.project.timeSelEnd;

    if (isSet)
    {
        const double startSeconds = juce::jmax(0.0, num(L, argOffset + 3, 0.0));
        const double endSeconds = juce::jmax(startSeconds, num(L, argOffset + 4, startSeconds));
        start.store(engine.beatsForSeconds(startSeconds));
        end.store(engine.beatsForSeconds(endSeconds));
        engine.markModified();
    }

    lua_pushnumber(L, engine.secondsForBeats(start.load()));
    lua_pushnumber(L, engine.secondsForBeats(end.load()));
    return 2;
}

int ReaScriptEngine::Impl::apiGetSet_LoopTimeRange(lua_State* L)
{
    return loopTimeRangeImpl(*self(L), L, 0);
}

int ReaScriptEngine::Impl::apiGetSet_LoopTimeRange2(lua_State* L)
{
    return loopTimeRangeImpl(*self(L), L, 1);
}

int ReaScriptEngine::Impl::apiMain_SaveProject(lua_State* L)
{
    auto* engine = self(L);

    if (engine->project.projectFile == juce::File())
        return 0;

    juce::String error;

    if (!ProjectIO::save(engine->project, engine->project.projectFile, error))
        engine->appendOutput("Save failed: " + error + "\n");
    else if (engine->host.projectSaved)
        engine->host.projectSaved();

    return 0;
}

int ReaScriptEngine::Impl::apiMarkProjectDirty(lua_State* L)
{
    self(L)->markModified();
    return 0;
}

int ReaScriptEngine::Impl::apiPreventUIRefresh(lua_State*)
{
    return 0;
}

int ReaScriptEngine::Impl::apiUpdateArrange(lua_State*)
{
    return 0;
}

int ReaScriptEngine::Impl::apiUpdateTimeline(lua_State*)
{
    return 0;
}

int ReaScriptEngine::Impl::apiUndo_BeginBlock(lua_State*)
{
    return 0;
}

int ReaScriptEngine::Impl::apiUndo_EndBlock(lua_State*)
{
    return 0;
}

int ReaScriptEngine::Impl::apiUndo_OnStateChangeEx(lua_State* L)
{
    self(L)->markModified();
    return 0;
}

int ReaScriptEngine::Impl::apiGetUserInputs(lua_State* L)
{
    auto* engine = self(L);
    const auto title = string(L, 1);
    const int requested = integer(L, 2, 0);
    const auto captionsCsv = string(L, 3);
    const auto initialCsv = string(L, 4);

    if (requested <= 0)
    {
        lua_pushboolean(L, 0);
        lua_pushstring(L, initialCsv.toRawUTF8());
        return 2;
    }

    auto splitList = [](const juce::String& text, juce::juce_wchar separatorChar)
    {
        juce::StringArray tokens;

        if (text.isEmpty())
            return tokens;

        int start = 0;

        while (true)
        {
            const int next = text.indexOfChar(start, separatorChar);

            if (next < 0)
            {
                tokens.add(text.substring(start));
                break;
            }

            tokens.add(text.substring(start, next));
            start = next + 1;
        }

        return tokens;
    };

    const int inputCount = juce::jmin(16, requested);
    juce::String separator = ",";
    juce::StringArray captions;

    for (const auto& token : splitList(captionsCsv, ','))
    {
        if (token.startsWith("separator="))
        {
            const auto value = token.substring(10);

            if (value.isNotEmpty())
                separator = value.substring(0, 1);
        }
        else if (token.startsWith("extrawidth="))
        {
            // Accepted for compatibility; the host keeps its dialog width.
        }
        else if (captions.size() < inputCount)
        {
            captions.add(token);
        }
    }

    while (captions.size() < inputCount)
        captions.add("Value " + juce::String(captions.size() + 1));

    const auto separatorChar = static_cast<juce::juce_wchar>(separator[0]);
    const auto initialTokens = splitList(initialCsv, separatorChar);
    juce::StringArray initialValues;

    for (int index = 0; index < inputCount; ++index)
        initialValues.add(index < initialTokens.size() ? initialTokens[index] : juce::String());

    juce::StringArray values = initialValues;
    bool accepted = false;

    if (engine->host.getUserInputs)
        accepted = engine->host.getUserInputs(title, captions, initialValues, values);

    if (!accepted)
    {
        lua_pushboolean(L, 0);
        lua_pushstring(L, initialCsv.toRawUTF8());
        return 2;
    }

    juce::String joined;

    for (int index = 0; index < inputCount; ++index)
    {
        if (index > 0)
            joined += separator;

        joined += index < values.size() ? values[index] : initialValues[index];
    }

    lua_pushboolean(L, 1);
    lua_pushstring(L, joined.toRawUTF8());
    return 2;
}

int ReaScriptEngine::Impl::apiGetPlayState(lua_State* L)
{
    lua_pushinteger(L, self(L)->playState());
    return 1;
}

int ReaScriptEngine::Impl::apiGetPlayPosition(lua_State* L)
{
    lua_pushnumber(L, self(L)->playPositionSeconds());
    return 1;
}

int ReaScriptEngine::Impl::apiGetPlayPosition2(lua_State* L)
{
    return apiGetPlayPosition(L);
}

int ReaScriptEngine::Impl::apiGetCursorPosition(lua_State* L)
{
    return apiGetPlayPosition(L);
}

int ReaScriptEngine::Impl::apiSetEditCurPos(lua_State* L)
{
    self(L)->seekSeconds(num(L, 1, 0.0));
    return 0;
}

int ReaScriptEngine::Impl::apiMoveEditCursor(lua_State* L)
{
    auto* engine = self(L);
    const double delta = num(L, 1, 0.0);
    const bool adjustSelection = flag(L, 2, false);

    engine->seekSeconds(engine->playPositionSeconds() + delta);

    if (adjustSelection)
    {
        const double startBeats = engine->project.timeSelStart.load();
        const double endBeats = engine->project.timeSelEnd.load();

        if (endBeats > startBeats)
        {
            const double shift = engine->beatsForSeconds(delta);
            const double newStart = juce::jmax(0.0, startBeats + shift);
            const double newEnd = juce::jmax(newStart, endBeats + shift);
            engine->project.timeSelStart.store(newStart);
            engine->project.timeSelEnd.store(newEnd);
            engine->markModified();
        }
    }

    return 0;
}

int ReaScriptEngine::Impl::apiGoToMarker(lua_State* L)
{
    auto* engine = self(L);
    const int markerIndex = integer(L, 2, -1);
    const bool timelineOrder = flag(L, 3, false);
    double targetSeconds = -1.0;

    {
        const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
        engine->project.ensureMarkerIds();
        const auto& markers = engine->project.markers;
        const int markerCount = static_cast<int>(markers.size());

        if (timelineOrder)
        {
            if (markerIndex >= 1 && markerIndex <= markerCount)
                targetSeconds = engine->secondsForBeats(
                    markers[static_cast<size_t>(markerIndex - 1)].beat);
        }
        else
        {
            for (const auto& marker : markers)
                if (marker.id == markerIndex)
                {
                    targetSeconds = engine->secondsForBeats(marker.beat);
                    break;
                }
        }
    }

    if (targetSeconds >= 0.0)
        engine->seekSeconds(targetSeconds);

    return 0;
}

int ReaScriptEngine::Impl::apiDefer(lua_State* L)
{
    auto* engine = self(L);

    if (!lua_isfunction(L, 1))
        return luaL_error(L, "defer needs a function.");

    lua_pushvalue(L, 1);
    const int ref = luaL_ref(L, LUA_REGISTRYINDEX);

    if (engine->deferredState == nullptr)
        engine->deferredState = L;

    engine->deferredRefs.push_back(ref);
    return 0;
}

int ReaScriptEngine::Impl::apiCountSelectedMediaItems(lua_State* L)
{
    auto* engine = self(L);
    const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
    int count = 0;

    for (const auto& track : engine->project.tracks)
        for (const auto& clip : track->clips)
            if (clip.selected)
                ++count;

    lua_pushinteger(L, count);
    return 1;
}

int ReaScriptEngine::Impl::apiGetSelectedMediaItem(lua_State* L)
{
    auto* engine = self(L);
    const int selectedIndex = integer(L, 2, -1);

    if (selectedIndex < 0)
    {
        lua_pushnil(L);
        return 1;
    }

    const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
    int count = 0;

    for (int trackIndex = 0; trackIndex < static_cast<int>(engine->project.tracks.size());
         ++trackIndex)
    {
        const auto& track = *engine->project.tracks[static_cast<size_t>(trackIndex)];

        for (int clipIndex = 0; clipIndex < static_cast<int>(track.clips.size()); ++clipIndex)
        {
            if (!track.clips[static_cast<size_t>(clipIndex)].selected)
                continue;

            if (count == selectedIndex)
            {
                pushHandle(L, itemHandle(trackIndex, clipIndex));
                return 1;
            }

            ++count;
        }
    }

    lua_pushnil(L);
    return 1;
}

int ReaScriptEngine::Impl::apiSelectAllMediaItems(lua_State* L)
{
    auto* engine = self(L);
    const bool selected = flag(L, 2, false);
    bool changed = false;

    {
        const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);

        for (auto& track : engine->project.tracks)
            for (auto& clip : track->clips)
            {
                if (clip.selected != selected)
                {
                    clip.selected = selected;
                    changed = true;
                }
            }
    }

    if (changed)
        engine->markModified();

    return 0;
}

int ReaScriptEngine::Impl::apiSetMediaItemSelected(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex))
        return 0;

    const bool selected = flag(L, 2, false);

    if (clip->selected != selected)
    {
        clip->selected = selected;
        engine->markModified();
    }

    return 0;
}

int ReaScriptEngine::Impl::apiIsMediaItemSelected(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex))
    {
        lua_pushboolean(L, 0);
        return 1;
    }

    lua_pushboolean(L, clip->selected ? 1 : 0);
    return 1;
}

int ReaScriptEngine::Impl::apiCountMediaItems(lua_State* L)
{
    auto* engine = self(L);
    const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
    int count = 0;

    for (const auto& track : engine->project.tracks)
        count += static_cast<int>(track->clips.size());

    lua_pushinteger(L, count);
    return 1;
}

int ReaScriptEngine::Impl::apiGetMediaItem(lua_State* L)
{
    auto* engine = self(L);
    const int itemIndex = integer(L, 2, -1);

    if (itemIndex < 0)
    {
        lua_pushnil(L);
        return 1;
    }

    const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
    int count = 0;

    for (int trackIndex = 0; trackIndex < static_cast<int>(engine->project.tracks.size());
         ++trackIndex)
    {
        const auto& track = *engine->project.tracks[static_cast<size_t>(trackIndex)];

        for (int clipIndex = 0; clipIndex < static_cast<int>(track.clips.size()); ++clipIndex)
        {
            if (count == itemIndex)
            {
                pushHandle(L, itemHandle(trackIndex, clipIndex));
                return 1;
            }

            ++count;
        }
    }

    lua_pushnil(L);
    return 1;
}

int ReaScriptEngine::Impl::apiCountSelectedTracks(lua_State* L)
{
    auto* engine = self(L);
    const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
    int count = 0;

    for (const auto& track : engine->project.tracks)
        if (track->selected.load())
            ++count;

    lua_pushinteger(L, count);
    return 1;
}

int ReaScriptEngine::Impl::apiGetSelectedTrack(lua_State* L)
{
    auto* engine = self(L);
    const int selectedIndex = integer(L, 2, -1);

    if (selectedIndex < 0)
    {
        lua_pushnil(L);
        return 1;
    }

    const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
    int count = 0;

    for (int trackIndex = 0; trackIndex < static_cast<int>(engine->project.tracks.size());
         ++trackIndex)
    {
        if (!engine->project.tracks[static_cast<size_t>(trackIndex)]->selected.load())
            continue;

        if (count == selectedIndex)
        {
            pushHandle(L, trackHandle(trackIndex));
            return 1;
        }

        ++count;
    }

    lua_pushnil(L);
    return 1;
}

int ReaScriptEngine::Impl::apiSetTrackSelected(lua_State* L)
{
    auto* engine = self(L);
    Track* track = engine->trackFromArg(L, 1);

    if (track == nullptr)
        return 0;

    const bool selected = flag(L, 2, false);

    if (track->selected.load() != selected)
    {
        track->selected.store(selected);
        engine->markModified();
    }

    return 0;
}

int ReaScriptEngine::Impl::apiSetOnlyTrackSelected(lua_State* L)
{
    auto* engine = self(L);
    Track* selectedTrack = engine->trackFromArg(L, 1);

    if (selectedTrack == nullptr)
        return 0;

    {
        const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);

        for (auto& track : engine->project.tracks)
            track->selected.store(track.get() == selectedTrack);
    }

    engine->markModified();
    return 0;
}

int ReaScriptEngine::Impl::apiIsTrackSelected(lua_State* L)
{
    auto* engine = self(L);
    Track* track = engine->trackFromArg(L, 1);
    lua_pushboolean(L, track != nullptr && track->selected.load() ? 1 : 0);
    return 1;
}

int ReaScriptEngine::Impl::apiOnPlayButton(lua_State* L)
{
    self(L)->startPlayback();
    return 0;
}

int ReaScriptEngine::Impl::apiOnStopButton(lua_State* L)
{
    self(L)->stopPlayback();
    return 0;
}

int ReaScriptEngine::Impl::apiOnPauseButton(lua_State* L)
{
    self(L)->stopPlayback();
    return 0;
}

int ReaScriptEngine::Impl::apiMain_OnCommand(lua_State* L)
{
    auto* engine = self(L);
    const int command = integer(L, 1, 0);

    switch (command)
    {
        case 1007: engine->startPlayback(); break;
        case 40044: engine->togglePlayback(); break;
        case 1008:
        case 1016: engine->stopPlayback(); break;
        case 40042: engine->seekSeconds(0.0); break;
        default: break;
    }

    return 0;
}

//==============================================================================
// Time map (constant tempo)

int ReaScriptEngine::Impl::apiTimeMap_QNToTime(lua_State* L)
{
    lua_pushnumber(L, self(L)->secondsForBeats(num(L, 1, 0.0)));
    return 1;
}

int ReaScriptEngine::Impl::apiTimeMap_timeToQN(lua_State* L)
{
    lua_pushnumber(L, self(L)->beatsForSeconds(num(L, 1, 0.0)));
    return 1;
}

int ReaScriptEngine::Impl::apiTimeMap2_QNToTime(lua_State* L)
{
    lua_pushnumber(L, self(L)->secondsForBeats(num(L, 2, 0.0)));
    return 1;
}

int ReaScriptEngine::Impl::apiTimeMap2_timeToQN(lua_State* L)
{
    lua_pushnumber(L, self(L)->beatsForSeconds(num(L, 2, 0.0)));
    return 1;
}

int ReaScriptEngine::Impl::apiTimeMap2_beatsToTime(lua_State* L)
{
    auto* engine = self(L);
    double beats = num(L, 2, 0.0);
    const int measures = integer(L, 3, 0);

    if (measures > 0)
        beats += measures * engine->beatsPerBar();

    lua_pushnumber(L, engine->secondsForBeats(beats));
    return 1;
}

int ReaScriptEngine::Impl::apiTimeMap2_timeToBeats(lua_State* L)
{
    auto* engine = self(L);
    const double fullBeats = engine->beatsForSeconds(num(L, 2, 0.0));
    const double barLength = engine->beatsPerBar();
    const int measure = static_cast<int>(std::floor(fullBeats / barLength));
    const double beatsInMeasure = fullBeats - static_cast<double>(measure) * barLength;

    lua_pushnumber(L, beatsInMeasure);
    lua_pushinteger(L, measure);
    lua_pushinteger(L, static_cast<int>(barLength));
    lua_pushnumber(L, fullBeats);
    lua_pushinteger(L, 4);
    return 5;
}

//==============================================================================
// Markers

int ReaScriptEngine::Impl::apiCountProjectMarkers(lua_State* L)
{
    auto* engine = self(L);
    const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
    lua_pushinteger(L, 1);
    lua_pushinteger(L, static_cast<int>(engine->project.markers.size()));
    lua_pushinteger(L, 0);
    return 3;
}

int ReaScriptEngine::Impl::enumMarkerImpl(lua_State* L, bool withColor, bool skipProjectArg)
{
    auto* engine = self(L);
    // EnumProjectMarkers takes only an index; EnumProjectMarkers2/3 take
    // (project, index). Reading the wrong argument caused loops on marker 0.
    const int index = integer(L, skipProjectArg ? 2 : 1, -1);
    const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
    engine->project.ensureMarkerIds();
    const auto& markers = engine->project.markers;

    if (index < 0 || index >= static_cast<int>(markers.size()))
    {
        lua_pushinteger(L, 0);
        return 1;
    }

    const auto& marker = markers[static_cast<size_t>(index)];
    lua_pushinteger(L, 1);
    lua_pushboolean(L, 0);
    lua_pushnumber(L, engine->secondsForBeats(marker.beat));
    lua_pushnumber(L, 0.0);
    lua_pushstring(L, marker.name.toRawUTF8());
    lua_pushinteger(L, marker.id);

    if (withColor)
        lua_pushinteger(L, 0);

    return withColor ? 7 : 6;
}

int ReaScriptEngine::Impl::apiEnumProjectMarkers(lua_State* L)
{
    return enumMarkerImpl(L, false, false);
}

int ReaScriptEngine::Impl::apiEnumProjectMarkers2(lua_State* L)
{
    return enumMarkerImpl(L, false, true);
}

int ReaScriptEngine::Impl::apiEnumProjectMarkers3(lua_State* L)
{
    return enumMarkerImpl(L, true, true);
}

int ReaScriptEngine::Impl::addMarkerImpl(lua_State* L, bool withColor)
{
    auto* engine = self(L);

    if (flag(L, 2, false))
    {
        // Tandem has markers only, not regions.
        lua_pushinteger(L, -1);
        return 1;
    }

    const double seconds = juce::jmax(0.0, num(L, 3, 0.0));
    juce::String name = string(L, 5);

    if (name.isEmpty())
        name = "Marker";

    const double beat = engine->beatsForSeconds(seconds);
    int markerId = -1;

    {
        const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
        auto& markers = engine->project.markers;
        engine->project.ensureMarkerIds();
        markerId = engine->project.nextMarkerId();
        auto position = markers.begin();

        while (position != markers.end() && position->beat <= beat)
            ++position;

        markers.insert(position, Marker { name, beat, markerId });
    }

    (void) withColor;
    engine->markModified();
    lua_pushinteger(L, markerId);
    return 1;
}

int ReaScriptEngine::Impl::apiAddProjectMarker(lua_State* L)
{
    return addMarkerImpl(L, false);
}

int ReaScriptEngine::Impl::apiAddProjectMarker2(lua_State* L)
{
    return addMarkerImpl(L, true);
}

int ReaScriptEngine::Impl::setMarkerImpl(lua_State* L, int indexArg, int regionArg, int posArg,
                                         int nameArg)
{
    auto* engine = self(L);

    if (flag(L, regionArg, false))
    {
        lua_pushboolean(L, 0);
        return 1;
    }

    const int index = integer(L, indexArg, -1);
    const double beat = engine->beatsForSeconds(juce::jmax(0.0, num(L, posArg, 0.0)));
    const auto name = string(L, nameArg);
    bool changed = false;

    {
        const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
        auto& markers = engine->project.markers;
        engine->project.ensureMarkerIds();

        for (auto& marker : markers)
            if (marker.id == index)
            {
                marker.beat = beat;

                if (name.isNotEmpty())
                    marker.name = name;

                std::stable_sort(markers.begin(), markers.end(),
                                 [](const Marker& a, const Marker& b) { return a.beat < b.beat; });
                changed = true;
                break;
            }
    }

    if (changed)
        engine->markModified();

    lua_pushboolean(L, changed ? 1 : 0);
    return 1;
}

int ReaScriptEngine::Impl::apiSetProjectMarker(lua_State* L)
{
    return setMarkerImpl(L, 1, 2, 3, 5);
}

int ReaScriptEngine::Impl::apiSetProjectMarker2(lua_State* L)
{
    return setMarkerImpl(L, 2, 3, 4, 6);
}

int ReaScriptEngine::Impl::apiSetProjectMarker3(lua_State* L)
{
    return setMarkerImpl(L, 2, 3, 4, 6);
}

int ReaScriptEngine::Impl::apiDeleteProjectMarker(lua_State* L)
{
    auto* engine = self(L);

    if (flag(L, 3, false))
    {
        lua_pushboolean(L, 0);
        return 1;
    }

    const int index = integer(L, 2, -1);
    bool changed = false;

    {
        const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
        auto& markers = engine->project.markers;
        engine->project.ensureMarkerIds();

        for (auto position = markers.begin(); position != markers.end(); ++position)
            if (position->id == index)
            {
                markers.erase(position);
                changed = true;
                break;
            }
    }

    if (changed)
        engine->markModified();

    lua_pushboolean(L, changed ? 1 : 0);
    return 1;
}

int ReaScriptEngine::Impl::apiDeleteProjectMarkerByIndex(lua_State* L)
{
    auto* engine = self(L);
    const int index = integer(L, 2, -1) & 0x0fffffff;
    bool changed = false;

    {
        const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
        auto& markers = engine->project.markers;

        if (index >= 0 && index < static_cast<int>(markers.size()))
        {
            markers.erase(markers.begin() + index);
            changed = true;
        }
    }

    if (changed)
        engine->markModified();

    lua_pushboolean(L, changed ? 1 : 0);
    return 1;
}

//==============================================================================
// Tracks

int ReaScriptEngine::Impl::apiCountTracks(lua_State* L)
{
    auto* engine = self(L);
    const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
    lua_pushinteger(L, static_cast<int>(engine->project.tracks.size()));
    return 1;
}

int ReaScriptEngine::Impl::apiGetTrack(lua_State* L)
{
    auto* engine = self(L);
    const int index = integer(L, 2, -1);
    const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);

    if (index < 0 || index >= static_cast<int>(engine->project.tracks.size()))
    {
        lua_pushnil(L);
        return 1;
    }

    pushHandle(L, trackHandle(index));
    return 1;
}

int ReaScriptEngine::Impl::apiInsertTrackAtIndex(lua_State* L)
{
    auto* engine = self(L);
    int index = integer(L, 1, -1);
    bool limitReached = false;

    {
        const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
        const int count = static_cast<int>(engine->project.tracks.size());

        if (count >= maxTracks)
        {
            limitReached = true;
        }
        else
        {
            index = juce::jlimit(0, count, index);
            auto track = std::make_unique<Track>();
            track->name = "Track " + juce::String(count + 1);
            track->instrument = "Keys";
            track->colour = scriptTrackColours[static_cast<size_t>(count) % 7];
            track->gain.store(0.8f);
            track->lowpass.store(18000.0f);
            track->compressor.store(0.1f);
            engine->project.tracks.insert(engine->project.tracks.begin() + index,
                                          std::move(track));
        }
    }

    if (limitReached)
        engine->appendOutput("Tandem supports up to 16 tracks.\n");
    else
        engine->markModified();

    return 0;
}

int ReaScriptEngine::Impl::apiDeleteTrack(lua_State* L)
{
    auto* engine = self(L);
    int trackIndex = -1;
    Track* track = engine->trackFromArg(L, 1, &trackIndex);

    if (track == nullptr)
        return 0;

    if (engine->project.tracks.size() <= 1)
    {
        engine->appendOutput("Tandem keeps at least one track in the session.\n");
        return 0;
    }

    std::unique_ptr<Track> removed;
    {
        const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
        removed = std::move(engine->project.tracks[static_cast<size_t>(trackIndex)]);
        engine->project.tracks.erase(engine->project.tracks.begin() + trackIndex);
    }

    removed.reset();
    engine->markModified();
    return 0;
}

int ReaScriptEngine::Impl::apiGetTrackName(lua_State* L)
{
    auto* engine = self(L);
    Track* track = engine->trackFromArg(L, 1);

    if (track == nullptr)
    {
        lua_pushboolean(L, 0);
        lua_pushliteral(L, "");
        return 2;
    }

    lua_pushboolean(L, 1);
    lua_pushstring(L, track->name.toRawUTF8());
    return 2;
}

int ReaScriptEngine::Impl::apiGetSetMediaTrackInfo_String(lua_State* L)
{
    auto* engine = self(L);
    Track* track = engine->trackFromArg(L, 1);

    if (track == nullptr)
    {
        lua_pushboolean(L, 0);
        lua_pushliteral(L, "");
        return 2;
    }

    const auto parameter = string(L, 2);
    const bool isSet = flag(L, 4, false);

    if (parameter == "P_NAME")
    {
        const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
        const auto previous = track->name;

        if (isSet)
        {
            track->name = string(L, 3);
            engine->markModified();
        }

        lua_pushboolean(L, 1);
        lua_pushstring(L, previous.toRawUTF8());
        return 2;
    }

    if (parameter.startsWith("P_EXT:"))
    {
        const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
        juce::String previous;
        const auto found = track->extState.find(parameter);

        if (found != track->extState.end())
            previous = found->second;

        if (isSet)
        {
            track->extState[parameter] = string(L, 3);
            engine->markModified();
        }

        lua_pushboolean(L, 1);
        lua_pushstring(L, previous.toRawUTF8());
        return 2;
    }

    lua_pushboolean(L, 0);
    lua_pushliteral(L, "");
    return 2;
}

int ReaScriptEngine::Impl::apiGetMediaTrackInfo_Value(lua_State* L)
{
    auto* engine = self(L);
    Track* track = engine->trackFromArg(L, 1);

    if (track == nullptr)
    {
        lua_pushnumber(L, 0.0);
        return 1;
    }

    const auto parameter = string(L, 2);
    double value = 0.0;

    if (parameter == "D_VOL")
        value = static_cast<double>(track->gain.load());
    else if (parameter == "D_PAN")
        value = static_cast<double>(track->pan.load());
    else if (parameter == "B_MUTE")
        value = track->mute.load() ? 1.0 : 0.0;
    else if (parameter == "I_SOLO")
        value = track->solo.load() ? 1.0 : 0.0;
    else if (parameter == "I_NCHAN")
        value = 2.0;
    else if (parameter == "B_MAINSEND")
        value = 1.0;
    else if (parameter == "I_CUSTOMCOLOR")
        value = static_cast<double>(nativeColour(track->colour));
    else if (parameter == "D_PEAK")
        value = static_cast<double>(track->peak.load());
    else if (parameter == "D_PANLAW")
        value = 1.0;
    else if (parameter == "I_SELECTED")
        value = track->selected.load() ? 1.0 : 0.0;

    lua_pushnumber(L, value);
    return 1;
}

int ReaScriptEngine::Impl::apiSetMediaTrackInfo_Value(lua_State* L)
{
    auto* engine = self(L);
    Track* track = engine->trackFromArg(L, 1);

    if (track == nullptr)
    {
        lua_pushboolean(L, 0);
        return 1;
    }

    const auto parameter = string(L, 2);
    const double value = num(L, 3, 0.0);
    bool changed = false;

    if (parameter == "D_VOL")
    {
        track->gain.store(static_cast<float>(juce::jlimit(0.0, 8.0, value)));
        changed = true;
    }
    else if (parameter == "D_PAN")
    {
        track->pan.store(static_cast<float>(juce::jlimit(-1.0, 1.0, value)));
        changed = true;
    }
    else if (parameter == "B_MUTE")
    {
        track->mute.store(value != 0.0);
        changed = true;
    }
    else if (parameter == "I_SOLO")
    {
        track->solo.store(value > 0.0);
        changed = true;
    }
    else if (parameter == "I_SELECTED")
    {
        const bool selected = value != 0.0;

        if (track->selected.load() != selected)
        {
            track->selected.store(selected);
            changed = true;
        }
    }
    else if (parameter == "I_CUSTOMCOLOR")
    {
        const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
        track->colour = colourFromNative(value);
        changed = true;
    }

    if (changed)
        engine->markModified();

    lua_pushboolean(L, changed ? 1 : 0);
    return 1;
}

//==============================================================================
// Media items and takes

int ReaScriptEngine::Impl::apiCountTrackMediaItems(lua_State* L)
{
    auto* engine = self(L);
    Track* track = engine->trackFromArg(L, 1);

    if (track == nullptr)
    {
        lua_pushinteger(L, 0);
        return 1;
    }

    const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
    lua_pushinteger(L, static_cast<int>(track->clips.size()));
    return 1;
}

int ReaScriptEngine::Impl::apiGetTrackMediaItem(lua_State* L)
{
    auto* engine = self(L);
    int trackIndex = -1;
    Track* track = engine->trackFromArg(L, 1, &trackIndex);
    const int itemIndex = integer(L, 2, -1);

    if (track == nullptr || itemIndex < 0
        || itemIndex >= static_cast<int>(track->clips.size()))
    {
        lua_pushnil(L);
        return 1;
    }

    pushHandle(L, itemHandle(trackIndex, itemIndex));
    return 1;
}

int ReaScriptEngine::Impl::apiAddMediaItemToTrack(lua_State* L)
{
    auto* engine = self(L);
    int trackIndex = -1;
    Track* track = engine->trackFromArg(L, 1, &trackIndex);

    if (track == nullptr)
    {
        lua_pushnil(L);
        return 1;
    }

    Clip clip;
    clip.id = juce::Uuid().toString();
    clip.name = "New item";
    clip.start = 0.0;
    clip.length = 4.0;
    clip.colour = track->colour;
    clip.gain = 1.0f;
    int clipIndex = 0;

    {
        const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
        track->clips.push_back(clip);
        clipIndex = static_cast<int>(track->clips.size()) - 1;
        engine->extendBarsFor(track->clips.back());
    }

    engine->markModified();
    pushHandle(L, itemHandle(trackIndex, clipIndex));
    return 1;
}

int ReaScriptEngine::Impl::apiDeleteTrackMediaItem(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;

    if (!engine->itemFromArg(L, 2, track, clip, trackIndex, clipIndex)
        || engine->trackFromArg(L, 1) != track)
    {
        lua_pushboolean(L, 0);
        return 1;
    }

    {
        const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
        track->clips.erase(track->clips.begin() + clipIndex);
    }

    engine->markModified();
    lua_pushboolean(L, 1);
    return 1;
}

int ReaScriptEngine::Impl::apiGetMediaItem_Track(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex))
    {
        lua_pushnil(L);
        return 1;
    }

    pushHandle(L, trackHandle(trackIndex));
    return 1;
}

int ReaScriptEngine::Impl::apiGetMediaItemInfo_Value(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex))
    {
        lua_pushnumber(L, 0.0);
        return 1;
    }

    const auto parameter = string(L, 2);
    double value = 0.0;

    if (parameter == "D_POSITION")
        value = engine->secondsForBeats(clip->start);
    else if (parameter == "D_LENGTH")
        value = engine->secondsForBeats(clip->length);
    else if (parameter == "D_VOL")
        value = static_cast<double>(clip->gain);
    else if (parameter == "D_FADEINLEN")
        value = engine->secondsForBeats(clip->fadeIn);
    else if (parameter == "D_FADEOUTLEN")
        value = engine->secondsForBeats(clip->fadeOut);
    else if (parameter == "D_SNAPOFFSET")
        value = engine->secondsForBeats(clip->snapOffset);
    else if (parameter == "B_UISEL")
        value = clip->selected ? 1.0 : 0.0;
    else if (parameter == "I_CUSTOMCOLOR")
        value = static_cast<double>(nativeColour(clip->colour));

    lua_pushnumber(L, value);
    return 1;
}

int ReaScriptEngine::Impl::apiSetMediaItemInfo_Value(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex))
    {
        lua_pushboolean(L, 0);
        return 1;
    }

    const auto parameter = string(L, 2);
    const double value = num(L, 3, 0.0);
    bool changed = false;
    const double maxBeats = static_cast<double>(maxScriptBars) * engine->beatsPerBar();

    {
        const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);

        if (parameter == "D_POSITION")
        {
            clip->start = juce::jlimit(0.0, maxBeats, engine->beatsForSeconds(value));
            engine->extendBarsFor(*clip);
            changed = true;
        }
        else if (parameter == "D_LENGTH")
        {
            clip->length = juce::jlimit(0.01, maxBeats, engine->beatsForSeconds(value));
            engine->extendBarsFor(*clip);
            changed = true;
        }
        else if (parameter == "D_VOL")
        {
            clip->gain = static_cast<float>(juce::jlimit(0.0, 8.0, value));
            changed = true;
        }
        else if (parameter == "D_FADEINLEN")
        {
            clip->fadeIn = juce::jlimit(0.0, clip->length, engine->beatsForSeconds(value));
            changed = true;
        }
        else if (parameter == "D_FADEOUTLEN")
        {
            clip->fadeOut = juce::jlimit(0.0, clip->length, engine->beatsForSeconds(value));
            changed = true;
        }
        else if (parameter == "D_SNAPOFFSET")
        {
            clip->snapOffset = juce::jlimit(0.0, clip->length,
                                            engine->beatsForSeconds(juce::jmax(0.0, value)));
            changed = true;
        }
        else if (parameter == "B_UISEL")
        {
            const bool selected = value != 0.0;

            if (clip->selected != selected)
            {
                clip->selected = selected;
                changed = true;
            }
        }
        else if (parameter == "I_CUSTOMCOLOR")
        {
            clip->colour = colourFromNative(value);
            changed = true;
        }
    }

    if (changed)
        engine->markModified();

    lua_pushboolean(L, changed ? 1 : 0);
    return 1;
}

int ReaScriptEngine::Impl::apiGetSetMediaItemInfo_String(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex))
    {
        lua_pushboolean(L, 0);
        lua_pushliteral(L, "");
        return 2;
    }

    const auto parameter = string(L, 2);

    if (parameter == "GUID")
    {
        lua_pushboolean(L, 1);
        lua_pushstring(L, clip->id.toRawUTF8());
        return 2;
    }

    lua_pushboolean(L, 0);
    lua_pushliteral(L, "");
    return 2;
}

int ReaScriptEngine::Impl::apiGetActiveTake(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex))
    {
        lua_pushnil(L);
        return 1;
    }

    pushHandle(L, itemHandle(trackIndex, clipIndex));
    return 1;
}

int ReaScriptEngine::Impl::apiGetTake(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex)
        || integer(L, 2, -1) != 0)
    {
        lua_pushnil(L);
        return 1;
    }

    pushHandle(L, itemHandle(trackIndex, clipIndex));
    return 1;
}

int ReaScriptEngine::Impl::apiGetMediaItemTake(lua_State* L)
{
    return apiGetTake(L);
}

int ReaScriptEngine::Impl::apiGetMediaItemNumTakes(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;

    lua_pushinteger(L, engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex) ? 1 : 0);
    return 1;
}

int ReaScriptEngine::Impl::apiGetTakeName(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex))
    {
        lua_pushliteral(L, "");
        return 1;
    }

    lua_pushstring(L, clip->name.toRawUTF8());
    return 1;
}

int ReaScriptEngine::Impl::apiGetSetMediaItemTakeInfo_String(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex))
    {
        lua_pushboolean(L, 0);
        lua_pushliteral(L, "");
        return 2;
    }

    const auto parameter = string(L, 2);
    const bool isSet = flag(L, 4, false);

    if (parameter == "P_NAME")
    {
        const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
        const auto previous = clip->name;

        if (isSet)
        {
            clip->name = string(L, 3);
            engine->markModified();
        }

        lua_pushboolean(L, 1);
        lua_pushstring(L, previous.toRawUTF8());
        return 2;
    }

    if (parameter == "GUID")
    {
        lua_pushboolean(L, 1);
        lua_pushstring(L, clip->id.toRawUTF8());
        return 2;
    }

    lua_pushboolean(L, 0);
    lua_pushliteral(L, "");
    return 2;
}

int ReaScriptEngine::Impl::apiGetMediaItemTakeInfo_Value(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex))
    {
        lua_pushnumber(L, 0.0);
        return 1;
    }

    const auto parameter = string(L, 2);
    double value = 0.0;

    if (parameter == "D_VOL")
        value = static_cast<double>(clip->gain);
    else if (parameter == "D_PLAYRATE" || parameter == "D_PANLAW")
        value = 1.0;

    lua_pushnumber(L, value);
    return 1;
}

int ReaScriptEngine::Impl::apiSetMediaItemTakeInfo_Value(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex))
    {
        lua_pushboolean(L, 0);
        return 1;
    }

    const auto parameter = string(L, 2);
    bool changed = false;

    if (parameter == "D_VOL")
    {
        const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
        clip->gain = static_cast<float>(juce::jlimit(0.0, 8.0, num(L, 3, 1.0)));
        changed = true;
    }

    if (changed)
        engine->markModified();

    lua_pushboolean(L, changed ? 1 : 0);
    return 1;
}

int ReaScriptEngine::Impl::apiTakeIsMIDI(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex))
    {
        lua_pushboolean(L, 0);
        return 1;
    }

    lua_pushboolean(L, clip->audioFile == juce::File() ? 1 : 0);
    return 1;
}

int ReaScriptEngine::Impl::apiGetMediaItemTake_Source(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex))
    {
        lua_pushnil(L);
        return 1;
    }

    pushHandle(L, itemHandle(trackIndex, clipIndex));
    return 1;
}

int ReaScriptEngine::Impl::apiGetMediaSourceFileName(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex)
        || clip->audioFile == juce::File())
    {
        lua_pushliteral(L, "");
        return 1;
    }

    lua_pushstring(L, clip->audioFile.getFullPathName().toRawUTF8());
    return 1;
}

int ReaScriptEngine::Impl::apiGetMediaSourceLength(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex))
    {
        lua_pushnumber(L, 0.0);
        lua_pushboolean(L, 0);
        return 2;
    }

    if (clip->audioFile != juce::File())
    {
        const double seconds = clip->audioBuffer != nullptr && clip->audioSampleRate > 0.0
                                   ? static_cast<double>(clip->audioBuffer->getNumSamples())
                                         / clip->audioSampleRate
                                   : 0.0;
        lua_pushnumber(L, seconds);
        lua_pushboolean(L, 0);
        return 2;
    }

    lua_pushnumber(L, clip->length);
    lua_pushboolean(L, 1);
    return 2;
}

int ReaScriptEngine::Impl::apiGetMediaSourceNumChannels(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex))
    {
        lua_pushinteger(L, 0);
        return 1;
    }

    lua_pushinteger(L, clip->audioBuffer != nullptr
                           ? juce::jmin(2, clip->audioBuffer->getNumChannels())
                           : 1);
    return 1;
}

int ReaScriptEngine::Impl::apiGetMediaSourceSampleRate(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex))
    {
        lua_pushinteger(L, 0);
        return 1;
    }

    lua_pushinteger(L, static_cast<int>(std::round(clip->audioFile != juce::File()
                                                       ? clip->audioSampleRate
                                                       : 44100.0)));
    return 1;
}

//==============================================================================
// MIDI notes

int ReaScriptEngine::Impl::apiMIDI_CountEvts(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex))
    {
        lua_pushinteger(L, 0);
        lua_pushinteger(L, 0);
        lua_pushinteger(L, 0);
        lua_pushinteger(L, 0);
        return 4;
    }

    const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
    lua_pushinteger(L, 1);
    lua_pushinteger(L, static_cast<int>(clip->notes.size()));
    lua_pushinteger(L, 0);
    lua_pushinteger(L, 0);
    return 4;
}

int ReaScriptEngine::Impl::apiMIDI_GetNote(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;
    const int noteIndex = integer(L, 2, -1);

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex)
        || noteIndex < 0 || noteIndex >= static_cast<int>(clip->notes.size()))
    {
        lua_pushboolean(L, 0);
        return 1;
    }

    const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
    const auto& note = clip->notes[static_cast<size_t>(noteIndex)];
    lua_pushboolean(L, 1);
    lua_pushboolean(L, 0);
    lua_pushboolean(L, 0);
    lua_pushnumber(L, note.start * ppqPerBeat);
    lua_pushnumber(L, (note.start + note.length) * ppqPerBeat);
    lua_pushinteger(L, 0);
    lua_pushinteger(L, juce::jlimit(0, 127, note.pitch));
    lua_pushinteger(L, juce::jlimit(0, 127, static_cast<int>(std::round(note.velocity * 127.0f))));
    return 8;
}

int ReaScriptEngine::Impl::apiMIDI_SetNote(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;
    const int noteIndex = integer(L, 2, -1);

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex))
    {
        lua_pushboolean(L, 0);
        return 1;
    }

    {
        const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);

        if (noteIndex < 0 || noteIndex >= static_cast<int>(clip->notes.size()))
        {
            lua_pushboolean(L, 0);
            return 1;
        }

        auto& note = clip->notes[static_cast<size_t>(noteIndex)];
        const double oldEnd = note.start + note.length;

        if (!lua_isnoneornil(L, 5))
            note.start = juce::jmax(0.0, num(L, 5, 0.0) / ppqPerBeat);

        if (!lua_isnoneornil(L, 6))
        {
            const double end = num(L, 6, 0.0) / ppqPerBeat;
            note.length = juce::jmax(1.0 / ppqPerBeat, end - note.start);
        }
        else
        {
            note.length = juce::jmax(1.0 / ppqPerBeat, oldEnd - note.start);
        }

        if (!lua_isnoneornil(L, 8))
            note.pitch = juce::jlimit(0, 127, integer(L, 8, note.pitch));

        if (!lua_isnoneornil(L, 9))
            note.velocity = static_cast<float>(juce::jlimit(0, 127, integer(L, 9, 0))
                                               / 127.0);

        note.length = juce::jmax(1.0 / ppqPerBeat, note.length);

        if (!flag(L, 10, false))
            std::stable_sort(clip->notes.begin(), clip->notes.end(),
                             [](const Note& a, const Note& b) { return a.start < b.start; });
    }

    engine->markModified();
    lua_pushboolean(L, 1);
    return 1;
}

int ReaScriptEngine::Impl::apiMIDI_InsertNote(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex))
    {
        lua_pushboolean(L, 0);
        return 1;
    }

    Note note;
    note.start = juce::jmax(0.0, num(L, 4, 0.0) / ppqPerBeat);
    note.length = juce::jmax(1.0 / ppqPerBeat, num(L, 5, 0.0) / ppqPerBeat - note.start);
    note.pitch = juce::jlimit(0, 127, integer(L, 7, 60));
    note.velocity = static_cast<float>(juce::jlimit(0, 127, integer(L, 8, 100)) / 127.0);
    const bool noSort = flag(L, 9, false);

    {
        const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
        clip->notes.push_back(note);

        if (!noSort)
            std::stable_sort(clip->notes.begin(), clip->notes.end(),
                             [](const Note& a, const Note& b) { return a.start < b.start; });
    }

    engine->markModified();
    lua_pushboolean(L, 1);
    return 1;
}

int ReaScriptEngine::Impl::apiMIDI_DeleteNote(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;
    const int noteIndex = integer(L, 2, -1);

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex)
        || noteIndex < 0 || noteIndex >= static_cast<int>(clip->notes.size()))
    {
        lua_pushboolean(L, 0);
        return 1;
    }

    {
        const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
        clip->notes.erase(clip->notes.begin() + noteIndex);
    }

    engine->markModified();
    lua_pushboolean(L, 1);
    return 1;
}

int ReaScriptEngine::Impl::apiMIDI_Sort(lua_State* L)
{
    auto* engine = self(L);
    Track* track = nullptr;
    Clip* clip = nullptr;
    int trackIndex = -1;
    int clipIndex = -1;

    if (!engine->itemFromArg(L, 1, track, clip, trackIndex, clipIndex))
        return 0;

    {
        const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
        std::stable_sort(clip->notes.begin(), clip->notes.end(),
                         [](const Note& a, const Note& b) { return a.start < b.start; });
    }

    engine->markModified();
    return 0;
}

//==============================================================================
// Colours and ext state

int ReaScriptEngine::Impl::apiColorToNative(lua_State* L)
{
    const int r = juce::jlimit(0, 255, integer(L, 1, 0));
    const int g = juce::jlimit(0, 255, integer(L, 2, 0));
    const int b = juce::jlimit(0, 255, integer(L, 3, 0));
    lua_pushinteger(L, r | (g << 8) | (b << 16) | 0x1000000);
    return 1;
}

int ReaScriptEngine::Impl::apiColorFromNative(lua_State* L)
{
    const int colour = static_cast<int>(static_cast<int64_t>(num(L, 1, 0.0)));
    lua_pushinteger(L, colour & 0xff);
    lua_pushinteger(L, (colour >> 8) & 0xff);
    lua_pushinteger(L, (colour >> 16) & 0xff);
    return 3;
}

int ReaScriptEngine::Impl::apiGetExtState(lua_State* L)
{
    auto* engine = self(L);
    engine->loadExtState();
    const auto section = string(L, 1);
    const auto key = string(L, 2);
    juce::String value;

    if (const auto foundSection = engine->extState.find(section);
        foundSection != engine->extState.end())
        if (const auto foundKey = foundSection->second.find(key);
            foundKey != foundSection->second.end())
            value = foundKey->second;

    lua_pushstring(L, value.toRawUTF8());
    return 1;
}

int ReaScriptEngine::Impl::apiSetExtState(lua_State* L)
{
    auto* engine = self(L);
    engine->loadExtState();
    const auto section = string(L, 1);
    const auto key = string(L, 2);
    const auto value = string(L, 3);
    const bool persist = flag(L, 4, false);

    if (section.isNotEmpty() && key.isNotEmpty())
    {
        engine->extState[section][key] = value;

        if (persist)
            engine->saveExtState();
    }

    return 0;
}

int ReaScriptEngine::Impl::apiDeleteExtState(lua_State* L)
{
    auto* engine = self(L);
    engine->loadExtState();
    const auto section = string(L, 1);
    const auto key = string(L, 2);

    if (const auto foundSection = engine->extState.find(section);
        foundSection != engine->extState.end())
    {
        foundSection->second.erase(key);

        if (foundSection->second.empty())
            engine->extState.erase(foundSection);
    }

    if (flag(L, 3, false))
        engine->saveExtState();

    return 0;
}

int ReaScriptEngine::Impl::apiHasExtState(lua_State* L)
{
    auto* engine = self(L);
    engine->loadExtState();
    const auto section = string(L, 1);
    const auto key = string(L, 2);
    bool found = false;

    if (const auto foundSection = engine->extState.find(section);
        foundSection != engine->extState.end())
        found = foundSection->second.find(key) != foundSection->second.end();

    lua_pushboolean(L, found ? 1 : 0);
    return 1;
}

int ReaScriptEngine::Impl::apiGetProjExtState(lua_State* L)
{
    auto* engine = self(L);
    const auto section = string(L, 2);
    const auto key = string(L, 3);
    juce::String value;
    bool found = false;

    {
        const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);

        if (const auto foundSection = engine->project.extState.find(section);
            foundSection != engine->project.extState.end())
        {
            if (const auto foundKey = foundSection->second.find(key);
                foundKey != foundSection->second.end())
            {
                value = foundKey->second;
                found = true;
            }
        }
    }

    lua_pushinteger(L, found ? 1 : 0);
    lua_pushstring(L, value.toRawUTF8());
    return 2;
}

int ReaScriptEngine::Impl::apiSetProjExtState(lua_State* L)
{
    auto* engine = self(L);
    const auto section = string(L, 2);
    const auto key = string(L, 3);
    const auto value = string(L, 4);

    if (section.isNotEmpty())
    {
        const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);

        if (key.isEmpty() && value.isEmpty())
        {
            engine->project.extState.erase(section);
        }
        else if (key.isNotEmpty())
        {
            if (value.isEmpty())
            {
                if (const auto foundSection = engine->project.extState.find(section);
                    foundSection != engine->project.extState.end())
                {
                    foundSection->second.erase(key);

                    if (foundSection->second.empty())
                        engine->project.extState.erase(foundSection);
                }
            }
            else
            {
                engine->project.extState[section][key] = value;
            }
        }
    }

    engine->markModified();
    lua_pushinteger(L, 0);
    return 1;
}

int ReaScriptEngine::Impl::apiEnumProjExtState(lua_State* L)
{
    auto* engine = self(L);
    const auto section = string(L, 2);
    const int index = integer(L, 3, 0);
    const juce::SpinLock::ScopedLockType lock(engine->project.structureLock);
    const auto foundSection = engine->project.extState.find(section);

    if (foundSection == engine->project.extState.end() || index < 0
        || index >= static_cast<int>(foundSection->second.size()))
    {
        lua_pushboolean(L, 0);
        lua_pushliteral(L, "");
        lua_pushliteral(L, "");
        return 3;
    }

    auto entry = foundSection->second.begin();
    std::advance(entry, index);
    lua_pushboolean(L, 1);
    lua_pushstring(L, entry->first.toRawUTF8());
    lua_pushstring(L, entry->second.toRawUTF8());
    return 3;
}

//==============================================================================
// Public engine wrapper

ReaScriptEngine::ReaScriptEngine(Project& projectToUse)
    : impl(std::make_unique<Impl>(projectToUse))
{
}

ReaScriptEngine::~ReaScriptEngine() = default;

void ReaScriptEngine::setHost(Host hostToUse)
{
    impl->host = std::move(hostToUse);
}

void ReaScriptEngine::setAppRoot(const juce::File& root)
{
    impl->appRoot = root.getFullPathName().isNotEmpty() ? root : defaultAppRoot();

    if (!impl->resourcePathSet)
        impl->resourcePath = impl->appRoot;

    impl->extStateLoaded = false;
    impl->extState.clear();
}

juce::File ReaScriptEngine::getAppRoot() const
{
    return impl->appRoot;
}

void ReaScriptEngine::setResourcePath(const juce::File& path)
{
    impl->resourcePath = path.getFullPathName().isNotEmpty() ? path : impl->appRoot;
    impl->resourcePathSet = true;
}

juce::File ReaScriptEngine::getResourcePath() const
{
    return impl->resourcePath;
}

bool ReaScriptEngine::runFile(const juce::File& file, juce::String& error)
{
    if (!file.existsAsFile())
    {
        error = "Script file not found: " + file.getFullPathName();
        impl->appendOutput("Error: " + error + "\n");
        return false;
    }

    return impl->run(file.loadFileAsString(), file, file.getFileName(), error);
}

bool ReaScriptEngine::runText(const juce::String& code, const juce::String& chunkName,
                              juce::String& error)
{
    return impl->run(code, juce::File(), chunkName, error);
}

const juce::String& ReaScriptEngine::getOutput() const
{
    return impl->console;
}

void ReaScriptEngine::clearOutput()
{
    impl->console.clear();
}

bool ReaScriptEngine::wasProjectModified() const
{
    return impl->modified;
}

void ReaScriptEngine::resetModified()
{
    impl->modified = false;
}

bool ReaScriptEngine::hasDeferredCallbacks() const
{
    return impl->deferredState != nullptr && !impl->deferredRefs.empty();
}

bool ReaScriptEngine::runDeferredCallbacks()
{
    return impl->runDeferred();
}

bool ReaScriptEngine::isExecutingScript() const
{
    return impl->executing;
}

juce::StringArray ReaScriptEngine::supportedApiNames()
{
    size_t count = 0;
    const auto* table = Impl::apiTable(count);
    juce::StringArray names;

    for (size_t index = 0; index < count; ++index)
        names.add(table[index].name);

    return names;
}
} // namespace tandem
