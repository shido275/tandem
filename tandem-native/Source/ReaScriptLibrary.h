#pragma once

#include <JuceHeader.h>
#include <vector>

namespace tandem
{
struct ReaScriptHeader
{
    juce::String description;
    juce::String author;
    juce::String version;
    juce::String about;
};

struct ReaScriptEntry
{
    juce::String displayName;
    juce::String fileName;
    juce::String author;
    juce::String version;
    juce::String about;
    juce::File file;
    juce::File resourceRoot;
    juce::String origin; // TANDEM, REAPER or ADD-ON
};

struct ReaPackSource
{
    juce::String file;
    juce::String mainLabel;
    juce::String platform;
    juce::String type;
    juce::String url;
};

struct ReaPackPackage
{
    juce::String repository;
    juce::String repositoryLocation;
    juce::String category;
    juce::String name;
    juce::String type;
    juce::String description;
    juce::String version;
    juce::String author;
    juce::String time;
    juce::String changelog;
    std::vector<ReaPackSource> sources;
    juce::File installedFile;
    bool installed = false;

    bool isScript() const { return type.equalsIgnoreCase("script"); }
    bool isLuaScript() const;
    bool isSupported() const { return isLuaScript(); }
};

struct ReaPackRepository
{
    juce::String name;
    juce::String source;
    juce::File file;
    int packageCount = 0;
};

// Finds ReaScripts on disk and reads ReaPack repositories. Only Lua ReaScript
// packages run in Tandem; JSFX effects, themes and compiled REAPER extensions
// are listed but cannot be installed or executed.
class ReaScriptLibrary
{
public:
    explicit ReaScriptLibrary(juce::File appRootFolder = {});

    juce::File getAppRoot() const { return appRoot; }
    juce::File scriptsFolder() const;
    juce::File addonsFolder() const;
    juce::File repositoryFolder() const;

    static juce::File findReaperResourceFolder();
    static ReaScriptHeader parseHeader(const juce::String& text);
    static bool resolveLocation(const juce::String& reference, const juce::String& base,
                                juce::String& resolved);

    std::vector<ReaScriptEntry> scanScripts() const;
    bool installScriptFile(const juce::File& source, juce::String& error,
                           juce::File* installed = nullptr) const;

    bool importRepository(const juce::String& location, juce::String& error);
    void scanRepositories();
    const std::vector<ReaPackPackage>& getPackages() const { return packages; }
    const std::vector<ReaPackRepository>& getRepositories() const { return repositories; }
    const juce::String& getRepositoryError() const { return repositoryError; }
    bool installPackage(const ReaPackPackage& package, juce::String& error) const;
    juce::File installedFileFor(const ReaPackPackage& package) const;

private:
    juce::File packageFolderFor(const ReaPackPackage& package) const;
    bool fetchText(const juce::String& location, juce::String& text, juce::String& error) const;
    bool fetchFile(const juce::String& location, const juce::File& target,
                   juce::String& error) const;

    juce::File appRoot;
    std::vector<ReaPackRepository> repositories;
    std::vector<ReaPackPackage> packages;
    juce::String repositoryError;
};
} // namespace tandem
