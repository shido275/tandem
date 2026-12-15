#include "MusicBrainzClient.h"

#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

namespace tandem
{
namespace
{
juce::String normalizedEntity(const juce::String& entity)
{
    return entity.equalsIgnoreCase("release") ? "release" : "recording";
}

juce::String stringProperty(const juce::DynamicObject& object, const char* key)
{
    const auto value = object.getProperty(key);
    return value.isVoid() ? juce::String() : value.toString();
}

int intProperty(const juce::DynamicObject& object, const char* key)
{
    const auto value = object.getProperty(key);
    return value.isVoid() ? 0 : static_cast<int>(value);
}

juce::String firstArtistCredit(const juce::DynamicObject& object)
{
    if (auto* credits = object.getProperty("artist-credit").getArray())
    {
        juce::String text;

        for (const auto& item : *credits)
        {
            if (auto* credit = item.getDynamicObject())
            {
                auto name = stringProperty(*credit, "name");

                if (name.isEmpty())
                    if (auto* artist = credit->getProperty("artist").getDynamicObject())
                        name = stringProperty(*artist, "name");

                text += name;
                text += stringProperty(*credit, "joinphrase");
            }
            else if (item.isString())
            {
                text += item.toString();
            }
        }

        return text.trim();
    }

    return {};
}

juce::String firstArtistId(const juce::DynamicObject& object)
{
    if (auto* credits = object.getProperty("artist-credit").getArray())
        for (const auto& item : *credits)
            if (auto* credit = item.getDynamicObject())
                if (auto* artist = credit->getProperty("artist").getDynamicObject())
                {
                    const auto id = stringProperty(*artist, "id");

                    if (id.isNotEmpty())
                        return id;
                }

    return {};
}

juce::String yearFromDate(const juce::String& date)
{
    const auto trimmed = date.trim();

    if (trimmed.length() >= 4)
        return trimmed.substring(0, 4);

    return trimmed;
}

juce::String genreFromObject(const juce::DynamicObject& object)
{
    for (const char* key : { "genres", "tags" })
    {
        if (auto* list = object.getProperty(key).getArray())
            for (const auto& item : *list)
                if (auto* tag = item.getDynamicObject())
                {
                    const auto name = stringProperty(*tag, "name");

                    if (name.isNotEmpty())
                        return name;
                }
    }

    return {};
}

juce::String releaseTypeFromObject(const juce::DynamicObject& release)
{
    if (auto* group = release.getProperty("release-group").getDynamicObject())
    {
        juce::String type = stringProperty(*group, "primary-type");

        if (auto* secondary = group->getProperty("secondary-types").getArray())
            for (const auto& item : *secondary)
                if (item.toString().isNotEmpty())
                    type += (type.isEmpty() ? "" : " / ") + item.toString();

        if (type.isNotEmpty())
            return type;
    }

    return stringProperty(release, "type");
}

MusicBrainzResult parseRecording(const juce::DynamicObject& object)
{
    MusicBrainzResult result;
    result.entity = "recording";
    result.id = stringProperty(object, "id");
    result.title = stringProperty(object, "title");
    result.artist = firstArtistCredit(object);
    result.artistId = firstArtistId(object);
    result.date = stringProperty(object, "first-release-date");
    result.year = yearFromDate(result.date);
    result.disambiguation = stringProperty(object, "disambiguation");
    result.genre = genreFromObject(object);
    result.score = intProperty(object, "score");
    result.durationMs = intProperty(object, "length");

    if (auto* releases = object.getProperty("releases").getArray())
        for (const auto& item : *releases)
        {
            auto* release = item.getDynamicObject();

            if (release == nullptr)
                continue;

            result.album = stringProperty(*release, "title");
            result.releaseId = stringProperty(*release, "id");
            result.releaseType = releaseTypeFromObject(*release);
            result.country = stringProperty(*release, "country");

            if (result.year.isEmpty())
                result.year = yearFromDate(stringProperty(*release, "date"));

            break;
        }

    if (result.id.isNotEmpty())
        result.url = "https://musicbrainz.org/recording/" + result.id;

    return result;
}

MusicBrainzResult parseRelease(const juce::DynamicObject& object)
{
    MusicBrainzResult result;
    result.entity = "release";
    result.id = stringProperty(object, "id");
    result.releaseId = result.id;
    result.title = stringProperty(object, "title");
    result.album = result.title;
    result.artist = firstArtistCredit(object);
    result.artistId = firstArtistId(object);
    result.date = stringProperty(object, "date");
    result.year = yearFromDate(result.date);
    result.releaseType = releaseTypeFromObject(object);
    result.country = stringProperty(object, "country");
    result.disambiguation = stringProperty(object, "disambiguation");
    result.genre = genreFromObject(object);
    result.score = intProperty(object, "score");

    if (auto* labelInfo = object.getProperty("label-info").getArray())
        for (const auto& item : *labelInfo)
            if (auto* info = item.getDynamicObject())
            {
                result.catalogNumber = stringProperty(*info, "catalog-number");

                if (auto* label = info->getProperty("label").getDynamicObject())
                    result.label = stringProperty(*label, "name");

                break;
            }

    if (result.id.isNotEmpty())
        result.url = "https://musicbrainz.org/release/" + result.id;

    return result;
}

juce::String curlExecutable()
{
#if JUCE_WINDOWS
    return "curl";
#else
    return juce::File("/usr/bin/curl").exists() ? juce::String("/usr/bin/curl")
                                                : juce::String("curl");
#endif
}

juce::String apiErrorFromBody(const juce::String& body)
{
    const auto parsed = juce::JSON::parse(body);

    if (auto* object = parsed.getDynamicObject())
        return stringProperty(*object, "error").trim();

    return {};
}

bool isCancelled(const std::atomic<bool>* cancel)
{
    return cancel != nullptr && cancel->load();
}
} // namespace

juce::String MusicBrainzResult::subtitle() const
{
    juce::StringArray parts;

    if (artist.isNotEmpty())
        parts.add(artist);

    if (entity == "recording" && album.isNotEmpty())
        parts.add(album);
    else if (entity == "release" && releaseType.isNotEmpty())
        parts.add(releaseType);

    if (year.isNotEmpty())
        parts.add(year);

    if (entity == "recording" && releaseType.isNotEmpty())
        parts.add(releaseType);

    if (disambiguation.isNotEmpty())
        parts.add(disambiguation);

    return parts.joinIntoString(juce::String::fromUTF8(" \xc2\xb7 "));
}

void applyMusicBrainzResult(Project& project, const MusicBrainzResult& result)
{
    if (!result.isValid())
        return;

    if (result.entity == "release")
    {
        if (result.title.isNotEmpty())
            project.metadata.album = result.title;
    }
    else
    {
        if (result.title.isNotEmpty())
            project.name = result.title;

        if (result.album.isNotEmpty())
            project.metadata.album = result.album;
    }

    if (result.artist.isNotEmpty())
        project.metadata.artist = result.artist;

    if (result.year.isNotEmpty())
        project.metadata.year = result.year;

    if (result.genre.isNotEmpty())
        project.metadata.genre = result.genre;

    project.metadata.musicBrainzId = result.id;
    project.metadata.musicBrainzType = result.entity;
    project.metadata.musicBrainzUrl = result.url;
}

MusicBrainzClient::MusicBrainzClient(Fetcher customFetcher)
    : fetcher(std::move(customFetcher))
{
}

juce::String MusicBrainzClient::buildSearchUrl(const juce::String& query,
                                               const juce::String& entity,
                                               int limit)
{
    const auto type = normalizedEntity(entity);
    return juce::URL("https://musicbrainz.org/ws/2/" + type)
        .withParameter("query", query.trim())
        .withParameter("fmt", "json")
        .withParameter("limit", juce::String(juce::jlimit(1, 20, limit)))
        .toString(true);
}

juce::Array<MusicBrainzResult> MusicBrainzClient::parseSearchResponse(
    const juce::String& json, const juce::String& entity, juce::String& error)
{
    error.clear();
    juce::Array<MusicBrainzResult> results;
    const auto parsed = juce::JSON::parse(json);
    auto* root = parsed.getDynamicObject();

    if (root == nullptr)
    {
        error = "MusicBrainz returned an unreadable response.";
        return results;
    }

    const auto apiError = stringProperty(*root, "error");

    if (apiError.isNotEmpty())
    {
        error = apiError;
        return results;
    }

    const auto type = normalizedEntity(entity);
    const bool isRelease = type == "release";
    auto* list = root->getProperty(isRelease ? "releases" : "recordings").getArray();

    if (list == nullptr)
    {
        error = "MusicBrainz returned no " + juce::String(isRelease ? "albums" : "songs") + ".";
        return results;
    }

    for (const auto& item : *list)
        if (auto* object = item.getDynamicObject())
        {
            auto result = isRelease ? parseRelease(*object) : parseRecording(*object);

            if (result.isValid())
                results.add(std::move(result));
        }

    return results;
}

bool MusicBrainzClient::fetchWithCurl(const juce::String& url, juce::String& response,
                                      juce::String& error, const std::atomic<bool>* cancel)
{
    error.clear();
    response.clear();

    // Serialize requests so Tandem never sends more than one MusicBrainz request per second.
    static std::mutex requestMutex;
    static juce::int64 lastRequestMs = 0;
    const std::lock_guard<std::mutex> lock(requestMutex);

    if (isCancelled(cancel))
    {
        error = "Search cancelled.";
        return false;
    }

    const auto temp = juce::File::getSpecialLocation(juce::File::tempDirectory)
                          .getChildFile("tandem-musicbrainz-" + juce::Uuid().toString()
                                        + ".json");

    for (int attempt = 0; attempt < 3; ++attempt)
    {
        if (isCancelled(cancel))
        {
            error = "Search cancelled.";
            return false;
        }

        auto wait = lastRequestMs + 1100 - juce::Time::currentTimeMillis();

        while (lastRequestMs > 0 && wait > 0)
        {
            if (isCancelled(cancel))
            {
                error = "Search cancelled.";
                return false;
            }

            const auto slice = wait < 100 ? wait : static_cast<juce::int64>(100);
            std::this_thread::sleep_for(std::chrono::milliseconds(slice));
            wait -= slice;
        }

        if (isCancelled(cancel))
        {
            error = "Search cancelled.";
            return false;
        }

        lastRequestMs = juce::Time::currentTimeMillis();
        temp.deleteFile();

        juce::StringArray arguments;
        arguments.add(curlExecutable());
        arguments.add("-sL");
        arguments.add("--max-time");
        arguments.add("12");
        arguments.add("-A");
        arguments.add("Tandem/0.1.0 ( https://tandem.audio )");
        arguments.add("-o");
        arguments.add(temp.getFullPathName());
        arguments.add("-w");
        arguments.add("%{http_code}");
        arguments.add(url);

        juce::ChildProcess process;

        if (!process.start(arguments, juce::ChildProcess::wantStdOut))
        {
            error = "Could not start curl for the MusicBrainz request.";
            return false;
        }

        bool finished = false;

        for (int slice = 0; slice < 150; ++slice)
        {
            if (process.waitForProcessToFinish(100))
            {
                finished = true;
                break;
            }

            if (isCancelled(cancel))
            {
                process.kill();
                temp.deleteFile();
                error = "Search cancelled.";
                return false;
            }
        }

        if (!finished)
        {
            process.kill();
            temp.deleteFile();
            error = "The MusicBrainz request timed out.";
            return false;
        }

        const int exitCode = static_cast<int>(process.getExitCode());
        const auto statusOutput = process.readAllProcessOutput().trim();

        if (exitCode != 0)
        {
            temp.deleteFile();
            error = exitCode == 28 ? "The MusicBrainz request timed out."
                                   : "MusicBrainz request failed. Check your network connection.";
            return false;
        }

        const int httpCode = statusOutput.retainCharacters("0123456789")
                                 .getLastCharacters(3)
                                 .getIntValue();

        if (httpCode >= 200 && httpCode < 300)
        {
            response = temp.existsAsFile() ? temp.loadFileAsString() : juce::String();
            temp.deleteFile();

            if (isCancelled(cancel))
            {
                response.clear();
                error = "Search cancelled.";
                return false;
            }

            if (response.isEmpty())
            {
                error = "MusicBrainz returned an empty response.";
                return false;
            }

            return true;
        }

        const auto body = temp.existsAsFile() ? temp.loadFileAsString() : juce::String();
        temp.deleteFile();
        const auto apiError = apiErrorFromBody(body);
        const bool busy = httpCode == 503 || httpCode == 429;

        if (busy && attempt < 2)
            continue;

        if (busy)
            error = apiError.isNotEmpty() ? apiError
                                          : "MusicBrainz is busy. Try again in a moment.";
        else
            error = "MusicBrainz returned HTTP " + juce::String(httpCode)
                    + (apiError.isNotEmpty() ? ": " + apiError : ".");
        return false;
    }

    temp.deleteFile();
    error = "MusicBrainz is busy. Try again in a moment.";
    return false;
}

juce::Array<MusicBrainzResult> MusicBrainzClient::search(const juce::String& query,
                                                         const juce::String& entity,
                                                         juce::String& error,
                                                         const std::atomic<bool>* cancel) const
{
    error.clear();

    if (isCancelled(cancel))
    {
        error = "Search cancelled.";
        return {};
    }

    const auto trimmed = query.trim();

    if (trimmed.isEmpty())
    {
        error = "Enter a song, artist, or album to search.";
        return {};
    }

    const auto url = buildSearchUrl(trimmed, entity);
    juce::String response;
    const bool fetched = fetcher ? fetcher(url, response, error)
                                 : fetchWithCurl(url, response, error, cancel);

    if (!fetched)
        return {};

    if (isCancelled(cancel))
    {
        error = "Search cancelled.";
        return {};
    }

    return parseSearchResponse(response, entity, error);
}
} // namespace tandem
