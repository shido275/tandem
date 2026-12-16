#include "ReaScriptLibrary.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace tandem
{
namespace
{
juce::String safeSegment(const juce::String& input)
{
    const auto trimmed = input.trim();

    if (trimmed.isEmpty())
        return "Unnamed";

    juce::String result;

    for (auto character : trimmed)
    {
        if (character == '/' || character == '\\' || character == ':' || character == '*'
            || character == '?' || character == '"' || character == '<' || character == '>'
            || character == '|' || character < 32)
            result += '_';
        else
            result += character;
    }

    result = result.trim();

    if (result.isEmpty() || result == "." || result == "..")
        return "Unnamed";

    return result;
}

bool safeRelativePath(const juce::String& input, juce::String& result)
{
    if (input.isEmpty())
        return false;

    const auto normalised = input.replaceCharacter('\\', '/');
    juce::StringArray parts;
    parts.addTokens(normalised, "/", "");
    juce::StringArray clean;

    for (const auto& part : parts)
    {
        if (part.isEmpty() || part == ".")
            continue;

        if (part == "..")
            return false;

        clean.add(safeSegment(part));
    }

    if (clean.isEmpty())
        return false;

    result = clean.joinIntoString("/");
    return true;
}

bool isRemote(const juce::String& location)
{
    return location.startsWithIgnoreCase("http://") || location.startsWithIgnoreCase("https://");
}

juce::File localFileFor(const juce::String& location)
{
    if (location.startsWithIgnoreCase("file://"))
        return juce::URL(location).getLocalFile();

    return juce::File(location);
}

bool platformMatches(const juce::String& platform)
{
    if (platform.isEmpty())
        return true;

    const auto value = platform.toLowerCase();

    if (value == "any" || value == "all" || value == "*")
        return true;

#if JUCE_WINDOWS
    return value.startsWith("win");
#elif JUCE_MAC
    return value.startsWith("darwin") || value.startsWith("mac") || value.startsWith("osx");
#else
    return value.startsWith("linux");
#endif
}

bool copyInto(const juce::File& source, const juce::File& target, juce::String& error)
{
    const auto parent = target.getParentDirectory();
    const auto created = parent.createDirectory();

    if (created.failed())
    {
        error = "Could not create folder: " + parent.getFullPathName();
        return false;
    }

    if (target.existsAsFile() && !target.deleteFile())
    {
        error = "Could not replace " + target.getFullPathName();
        return false;
    }

    if (!source.copyFileTo(target))
    {
        error = "Could not write " + target.getFullPathName();
        return false;
    }

    return true;
}

bool downloadToTemp(const juce::String& url, const juce::File& temp, juce::String& error)
{
#if JUCE_WINDOWS
    const juce::String curlPath = "curl";
#else
    const juce::String curlPath = juce::File("/usr/bin/curl").exists() ? "/usr/bin/curl" : "curl";
#endif

    juce::StringArray arguments;
    arguments.add(curlPath);
    arguments.add("-fsSL");
    arguments.add("--max-time");
    arguments.add("45");
    arguments.add("-o");
    arguments.add(temp.getFullPathName());
    arguments.add(url);

    juce::ChildProcess process;

    if (!process.start(arguments))
    {
        error = "Could not start curl to download " + url;
        return false;
    }

    if (!process.waitForProcessToFinish(60000))
    {
        process.kill();
        error = "Download timed out: " + url;
        return false;
    }

    if (process.getExitCode() != 0)
    {
        error = "Download failed: " + url;
        return false;
    }

    if (!temp.existsAsFile())
    {
        error = "Download produced no file: " + url;
        return false;
    }

    return true;
}
juce::String luaMainFileName(const juce::String& packageName)
{
    auto name = juce::File(packageName).getFileName();

    if (!name.endsWithIgnoreCase(".lua"))
        name += ".lua";

    return name;
}
} // namespace

bool ReaPackPackage::isLuaScript() const
{
    if (!isScript())
        return false;

    const ReaPackSource* mainSource = nullptr;

    for (const auto& source : sources)
    {
        if (!platformMatches(source.platform))
            continue;

        if (!source.type.isEmpty() && !source.type.equalsIgnoreCase("script"))
            continue;

        if (source.file.isEmpty())
        {
            mainSource = &source;
            break;
        }

        if (mainSource == nullptr)
            mainSource = &source;
    }

    if (mainSource == nullptr)
        return false;

    if (mainSource->file.isNotEmpty())
        return mainSource->file.endsWithIgnoreCase(".lua");

    return !name.endsWithIgnoreCase(".eel") && !name.endsWithIgnoreCase(".py");
}

ReaScriptLibrary::ReaScriptLibrary(juce::File appRootFolder)
    : appRoot(appRootFolder.getFullPathName().isNotEmpty()
                  ? appRootFolder
                  : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                        .getChildFile("Tandem"))
{
}

juce::File ReaScriptLibrary::scriptsFolder() const
{
    return appRoot.getChildFile("Scripts");
}

juce::File ReaScriptLibrary::addonsFolder() const
{
    return scriptsFolder().getChildFile("Add-ons");
}

juce::File ReaScriptLibrary::repositoryFolder() const
{
    return appRoot.getChildFile("ReaPack").getChildFile("Repositories");
}

juce::File ReaScriptLibrary::findReaperResourceFolder()
{
    for (const char* variable : { "TANDEM_REAPER_PATH", "REAPER_RESOURCE_PATH" })
    {
        if (const char* value = std::getenv(variable); value != nullptr && *value != 0)
        {
            const auto folder = juce::File(juce::String::fromUTF8(value));

            if (folder.isDirectory())
                return folder;
        }
    }

#if JUCE_WINDOWS
    const auto candidate = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                               .getChildFile("REAPER");
#elif JUCE_MAC
    const auto candidate = juce::File::getSpecialLocation(juce::File::userHomeDirectory)
                               .getChildFile("Library/Application Support/REAPER");
#else
    const auto candidate = juce::File::getSpecialLocation(juce::File::userHomeDirectory)
                               .getChildFile(".config/REAPER");
#endif

    return candidate.isDirectory() ? candidate : juce::File();
}

ReaScriptHeader ReaScriptLibrary::parseHeader(const juce::String& text)
{
    ReaScriptHeader header;
    juce::String currentTag;
    int scanned = 0;

    for (const auto& rawLine : juce::StringArray::fromLines(text))
    {
        if (++scanned > 300)
            break;

        const auto line = rawLine.trim();

        if (line.isEmpty())
        {
            currentTag.clear();
            continue;
        }

        if (line.startsWith("#!"))
            continue;

        if (!line.startsWith("--"))
            break;

        const auto body = line.substring(2).trim();

        if (!body.startsWith("@"))
        {
            if (currentTag == "about" && !body.isEmpty())
            {
                if (header.about.isNotEmpty())
                    header.about += "\n";

                header.about += body;
            }

            continue;
        }

        const auto tagText = body.substring(1);
        const int separator = tagText.indexOfAnyOf(" \t");
        const auto tag = (separator >= 0 ? tagText.substring(0, separator) : tagText).toLowerCase();
        const auto value = separator >= 0 ? tagText.substring(separator + 1).trim() : juce::String();
        currentTag.clear();

        if (tag == "description")
            header.description = value;
        else if (tag == "author")
            header.author = value;
        else if (tag == "version")
            header.version = value;
        else if (tag == "about")
        {
            header.about = value;
            currentTag = "about";
        }
        else
        {
            currentTag = tag;
        }
    }

    if (header.about.length() > 1200)
        header.about = header.about.substring(0, 1200).trim() + "...";

    return header;
}

std::vector<ReaScriptEntry> ReaScriptLibrary::scanScripts() const
{
    std::vector<ReaScriptEntry> entries;
    juce::StringArray seenPaths;

    const auto addFolder = [&](const juce::File& folder, const juce::File& resourceRoot,
                               const juce::String& fixedOrigin)
    {
        if (!folder.isDirectory())
            return;

        juce::Array<juce::File> files;
        folder.findChildFiles(files, juce::File::findFiles, true, "*.lua");
        files.sort();

        for (const auto& file : files)
        {
            const auto path = file.getFullPathName();

            if (seenPaths.contains(path))
                continue;

            seenPaths.add(path);
            const auto header = parseHeader(file.loadFileAsString());

            ReaScriptEntry entry;
            entry.file = file;
            entry.fileName = file.getFileName();
            entry.displayName = header.description.isNotEmpty()
                                    ? header.description
                                    : file.getFileNameWithoutExtension();
            entry.author = header.author;
            entry.version = header.version;
            entry.about = header.about;
            entry.resourceRoot = resourceRoot;
            entry.origin = fixedOrigin.isNotEmpty()
                               ? fixedOrigin
                               : (file.isAChildOf(addonsFolder()) ? "ADD-ON" : "TANDEM");
            entries.push_back(std::move(entry));
        }
    };

    scriptsFolder().createDirectory();
    addFolder(scriptsFolder(), appRoot, {});

    if (const auto reaperRoot = findReaperResourceFolder(); reaperRoot.isDirectory())
    {
        const auto reaperScripts = reaperRoot.getChildFile("Scripts");

        if (reaperScripts != scriptsFolder())
            addFolder(reaperScripts, reaperRoot, "REAPER");
    }

    auto rank = [](const juce::String& origin)
    {
        if (origin == "TANDEM")
            return 0;
        if (origin == "ADD-ON")
            return 1;
        return 2;
    };

    std::stable_sort(entries.begin(), entries.end(),
                     [&rank](const ReaScriptEntry& a, const ReaScriptEntry& b)
                     {
                         const int rankA = rank(a.origin);
                         const int rankB = rank(b.origin);

                         if (rankA != rankB)
                             return rankA < rankB;

                         return a.displayName.compareIgnoreCase(b.displayName) < 0;
                     });

    return entries;
}

bool ReaScriptLibrary::installScriptFile(const juce::File& source, juce::String& error,
                                         juce::File* installed) const
{
    error.clear();

    if (!source.existsAsFile())
    {
        error = "The script file does not exist.";
        return false;
    }

    if (!source.hasFileExtension("lua"))
    {
        error = "Only Lua ReaScripts (.lua) can be installed.";
        return false;
    }

    const auto created = scriptsFolder().createDirectory();

    if (created.failed())
    {
        error = "Could not create the Scripts folder.";
        return false;
    }

    const auto target = scriptsFolder().getChildFile(source.getFileName());

    if (source != target && !copyInto(source, target, error))
        return false;

    if (installed != nullptr)
        *installed = target;

    return true;
}

bool ReaScriptLibrary::resolveLocation(const juce::String& referenceIn,
                                       const juce::String& baseIn,
                                       juce::String& resolved)
{
    const auto reference = referenceIn.trim();
    const auto base = baseIn.trim();

    if (reference.isEmpty())
        return false;

    if (isRemote(reference) || reference.startsWithIgnoreCase("file://")
        || juce::File::isAbsolutePath(reference))
    {
        resolved = reference;
        return true;
    }

    if (isRemote(base))
    {
        const auto directory = base.upToLastOccurrenceOf("/", true, false);
        resolved = directory + reference;
        return true;
    }

    const auto baseFile = localFileFor(base);
    resolved = baseFile.getParentDirectory().getChildFile(reference).getFullPathName();
    return true;
}

bool ReaScriptLibrary::fetchText(const juce::String& location, juce::String& text,
                                 juce::String& error) const
{
    error.clear();

    if (isRemote(location))
    {
        const auto temp = juce::File::getSpecialLocation(juce::File::tempDirectory)
                              .getChildFile("tandem-repo-" + juce::Uuid().toString() + ".tmp");

        if (!downloadToTemp(location, temp, error))
            return false;

        text = temp.loadFileAsString();
        temp.deleteFile();
        return true;
    }

    const auto file = localFileFor(location);

    if (!file.existsAsFile())
    {
        error = "Repository index not found: " + file.getFullPathName();
        return false;
    }

    text = file.loadFileAsString();
    return true;
}

bool ReaScriptLibrary::fetchFile(const juce::String& location, const juce::File& target,
                                 juce::String& error) const
{
    error.clear();

    if (isRemote(location))
    {
        const auto temp = juce::File::getSpecialLocation(juce::File::tempDirectory)
                              .getChildFile("tandem-download-" + juce::Uuid().toString() + ".tmp");

        if (!downloadToTemp(location, temp, error))
            return false;

        const bool copied = copyInto(temp, target, error);
        temp.deleteFile();
        return copied;
    }

    const auto source = localFileFor(location);

    if (!source.existsAsFile())
    {
        error = "File not found: " + source.getFullPathName();
        return false;
    }

    return copyInto(source, target, error);
}

bool ReaScriptLibrary::importRepository(const juce::String& locationIn, juce::String& error)
{
    error.clear();
    const auto location = locationIn.trim().unquoted();

    if (location.isEmpty())
    {
        error = "Enter a repository index URL or local index.xml path.";
        return false;
    }

    juce::String xml;

    if (!fetchText(location, xml, error))
        return false;

    const auto root = juce::XmlDocument::parse(xml);

    if (root == nullptr || !root->hasTagName("index"))
    {
        error = "This is not a valid ReaPack repository index (index.xml).";
        return false;
    }

    auto name = root->getStringAttribute("name");

    if (name.isEmpty())
        name = "ReaPack repository";

    juce::String base = location;

    if (!isRemote(location))
        base = localFileFor(location).getFullPathName();

    const auto created = repositoryFolder().createDirectory();

    if (created.failed())
    {
        error = "Could not create the ReaPack folder.";
        return false;
    }

    scanRepositories();
    juce::File target;

    for (const auto& repository : repositories)
        if (repository.name == name)
        {
            target = repository.file;
            break;
        }

    if (target == juce::File())
    {
        const auto key = name + "|" + location;
        target = repositoryFolder().getChildFile(
            "repo-" + juce::String::toHexString(static_cast<juce::int64>(key.hashCode64()))
                         .toLowerCase()
                + ".xml");
    }

    if (!target.replaceWithText(xml))
    {
        error = "The repository index could not be saved.";
        return false;
    }

    target.withFileExtension("source").replaceWithText(base);
    scanRepositories();
    return true;
}

void ReaScriptLibrary::scanRepositories()
{
    repositories.clear();
    packages.clear();
    repositoryError.clear();

    const auto folder = repositoryFolder();

    if (!folder.isDirectory())
        return;

    auto files = folder.findChildFiles(juce::File::findFiles, false, "repo-*.xml");
    files.sort();

    for (const auto& file : files)
    {
        const auto root = juce::XmlDocument::parse(file.loadFileAsString());

        if (root == nullptr || !root->hasTagName("index"))
            continue;

        ReaPackRepository repository;
        repository.file = file;
        repository.name = root->getStringAttribute("name");

        if (repository.name.isEmpty())
            repository.name = file.getFileNameWithoutExtension();

        repository.source = file.withFileExtension("source").loadFileAsString().trim();

        if (repository.source.isEmpty())
            repository.source = file.getFullPathName();

        int packageCount = 0;

        for (auto* categoryElement : root->getChildIterator())
        {
            if (!categoryElement->hasTagName("category"))
                continue;

            const auto category = categoryElement->getStringAttribute("name");

            for (auto* packageElement : categoryElement->getChildIterator())
            {
                if (!packageElement->hasTagName("reapack"))
                    continue;

                ReaPackPackage package;
                package.repository = repository.name;
                package.repositoryLocation = repository.source;
                package.category = category;
                package.name = packageElement->getStringAttribute("name");
                package.type = packageElement->getStringAttribute("type");
                package.description = packageElement->getStringAttribute("desc");

                if (package.name.isEmpty())
                    continue;

                juce::XmlElement* latestVersion = nullptr;
                juce::Time latestTime;

                for (auto* version : packageElement->getChildIterator())
                {
                    if (!version->hasTagName("version"))
                        continue;

                    const auto time = juce::Time::fromISO8601(version->getStringAttribute("time"));

                    if (latestVersion == nullptr || time >= latestTime)
                    {
                        latestVersion = version;
                        latestTime = time;
                    }
                }

                if (latestVersion == nullptr)
                    continue;

                package.version = latestVersion->getStringAttribute("name");
                package.author = latestVersion->getStringAttribute("author");
                package.time = latestVersion->getStringAttribute("time");

                if (auto* changelog = latestVersion->getChildByName("changelog"))
                    package.changelog = changelog->getAllSubText().trim();

                for (auto* sourceElement : latestVersion->getChildIterator())
                {
                    if (!sourceElement->hasTagName("source"))
                        continue;

                    ReaPackSource source;
                    source.url = sourceElement->getAllSubText().trim();
                    source.file = sourceElement->getStringAttribute("file");
                    source.mainLabel = sourceElement->getStringAttribute("main");
                    source.platform = sourceElement->getStringAttribute("platform");
                    source.type = sourceElement->getStringAttribute("type");

                    if (source.url.isNotEmpty())
                        package.sources.push_back(std::move(source));
                }

                package.installedFile = installedFileFor(package);
                package.installed = package.installedFile.existsAsFile();
                packages.push_back(std::move(package));
                ++packageCount;
            }
        }

        repository.packageCount = packageCount;
        repositories.push_back(std::move(repository));
    }
}

juce::File ReaScriptLibrary::packageFolderFor(const ReaPackPackage& package) const
{
    auto stem = package.name;

    if (stem.endsWithIgnoreCase(".lua"))
        stem = stem.dropLastCharacters(4);

    const auto category = package.category.isEmpty() ? juce::String("Uncategorised")
                                                     : package.category;
    return addonsFolder()
        .getChildFile(safeSegment(package.repository))
        .getChildFile(safeSegment(category))
        .getChildFile(safeSegment(stem));
}

juce::File ReaScriptLibrary::installedFileFor(const ReaPackPackage& package) const
{
    const auto folder = packageFolderFor(package);

    for (const auto& source : package.sources)
    {
        if (!platformMatches(source.platform))
            continue;

        if (!source.type.isEmpty() && !source.type.equalsIgnoreCase("script"))
            continue;

        if (source.file.isEmpty())
            return folder.getChildFile(safeSegment(luaMainFileName(package.name)));
    }

    for (const auto& source : package.sources)
    {
        if (!platformMatches(source.platform))
            continue;

        if (!source.type.isEmpty() && !source.type.equalsIgnoreCase("script"))
            continue;

        if (source.file.isNotEmpty() && !source.file.endsWithIgnoreCase(".lua"))
            continue;

        juce::String relative;

        if (safeRelativePath(source.file, relative))
            return folder.getChildFile(relative);
    }

    return folder.getChildFile(safeSegment(luaMainFileName(package.name)));
}

bool ReaScriptLibrary::installPackage(const ReaPackPackage& package, juce::String& error) const
{
    error.clear();

    if (!package.isLuaScript())
    {
        error = "Only Lua ReaScript packages can run in Tandem. JSFX effects, themes, "
                "EEL2/Python scripts and compiled REAPER extensions are not supported.";
        return false;
    }

    std::vector<const ReaPackSource*> eligible;

    for (const auto& source : package.sources)
        if (platformMatches(source.platform)
            && (source.type.isEmpty() || source.type.equalsIgnoreCase("script"))
            && (source.file.isEmpty() || source.file.endsWithIgnoreCase(".lua")))
            eligible.push_back(&source);

    if (eligible.empty())
    {
        error = "This package has no Lua script file for this computer.";
        return false;
    }

    const ReaPackSource* mainSource = nullptr;

    for (auto* source : eligible)
        if (source->file.isEmpty())
        {
            mainSource = source;
            break;
        }

    if (mainSource == nullptr)
        mainSource = eligible.front();

    const auto folder = packageFolderFor(package);
    juce::String mainRelative;

    if (mainSource->file.isEmpty())
        mainRelative = safeSegment(luaMainFileName(package.name));
    else if (!safeRelativePath(mainSource->file, mainRelative))
        mainRelative = safeSegment(luaMainFileName(package.name));

    juce::Array<juce::File> written;
    auto fail = [&](const juce::String& message)
    {
        for (const auto& file : written)
            file.deleteFile();

        error = message;
        return false;
    };

    const auto mainTarget = folder.getChildFile(mainRelative);
    juce::String resolved;

    if (!resolveLocation(mainSource->url, package.repositoryLocation, resolved))
        return fail("Invalid source URL for " + package.name + ".");

    if (!fetchFile(resolved, mainTarget, error))
        return fail(error);

    written.add(mainTarget);

    for (auto* source : eligible)
    {
        if (source == mainSource)
            continue;

        juce::String relative;

        if (!safeRelativePath(source->file, relative))
            continue;

        const auto target = folder.getChildFile(relative);

        if (target == mainTarget)
            continue;

        if (!resolveLocation(source->url, package.repositoryLocation, resolved))
            return fail("Invalid source URL for " + package.name + ".");

        if (!fetchFile(resolved, target, error))
            return fail(error);

        written.add(target);
    }

    return true;
}
} // namespace tandem
