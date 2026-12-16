#pragma once

#include <JuceHeader.h>
#include "Model.h"

namespace tandem
{
// Runs Lua ReaScripts against a Tandem project. The script API mirrors a
// useful subset of REAPER's ReaScript API as reaper.* and legacy RPR_* global
// functions. Functions that Tandem does not implement are absent, so scripts
// can check reaper.APIExists or fail with a clear Lua error.
class ReaScriptEngine
{
public:
    struct Host
    {
        std::function<double()> getPlayPositionSeconds;
        std::function<void(double)> setEditCursorSeconds;
        std::function<int()> getPlayState;
        std::function<void()> play;
        std::function<void()> togglePlay;
        std::function<void()> stop;
        std::function<void()> projectSaved;

        // Shows a user input dialog. Captions can start with '*' for password
        // fields. Returns false on cancel. If unset, GetUserInputs cancels.
        std::function<bool(const juce::String& title,
                           const juce::StringArray& captions,
                           const juce::StringArray& initialValues,
                           juce::StringArray& values)>
            getUserInputs;
    };

    explicit ReaScriptEngine(Project& projectToUse);
    ~ReaScriptEngine();

    ReaScriptEngine(const ReaScriptEngine&) = delete;
    ReaScriptEngine& operator=(const ReaScriptEngine&) = delete;

    void setHost(Host hostToUse);
    void setAppRoot(const juce::File& root);
    juce::File getAppRoot() const;
    void setResourcePath(const juce::File& path);
    juce::File getResourcePath() const;

    bool runFile(const juce::File& file, juce::String& error);
    bool runText(const juce::String& code, const juce::String& chunkName, juce::String& error);

    const juce::String& getOutput() const;
    void clearOutput();
    bool wasProjectModified() const;
    void resetModified();

    // Persistent scripts schedule callbacks with reaper.defer. The host pumps
    // them from its timer. Returns false if a callback raises an error.
    bool hasDeferredCallbacks() const;
    bool runDeferredCallbacks();
    bool isExecutingScript() const;

    static juce::StringArray supportedApiNames();

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
} // namespace tandem
