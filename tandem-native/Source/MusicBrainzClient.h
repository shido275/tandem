#pragma once

#include <JuceHeader.h>
#include <atomic>
#include "Model.h"

namespace tandem
{
struct MusicBrainzResult
{
    juce::String entity; // "recording" (song) or "release" (album)
    juce::String id;
    juce::String title;
    juce::String artist;
    juce::String artistId;
    juce::String album;
    juce::String releaseId;
    juce::String releaseType;
    juce::String date;
    juce::String year;
    juce::String genre;
    juce::String country;
    juce::String label;
    juce::String catalogNumber;
    juce::String disambiguation;
    juce::String url;
    int score = 0;
    int durationMs = 0;

    bool isValid() const { return id.isNotEmpty() && title.isNotEmpty(); }
    juce::String subtitle() const;
};

// Applies a MusicBrainz match to project metadata. A release match sets the album and
// keeps the project title. Empty result fields keep the current project values.
void applyMusicBrainzResult(Project& project, const MusicBrainzResult& result);

// Searches MusicBrainz for recording (song) or release (album) metadata.
// A custom fetcher can be supplied for tests and offline use.
class MusicBrainzClient
{
public:
    using Fetcher = std::function<bool(const juce::String& url,
                                       juce::String& response,
                                       juce::String& error)>;

    explicit MusicBrainzClient(Fetcher customFetcher = {});

    static juce::String buildSearchUrl(const juce::String& query,
                                       const juce::String& entity = "recording",
                                       int limit = 8);

    static juce::Array<MusicBrainzResult> parseSearchResponse(const juce::String& json,
                                                              const juce::String& entity,
                                                              juce::String& error);

    static bool fetchWithCurl(const juce::String& url, juce::String& response,
                              juce::String& error,
                              const std::atomic<bool>* cancel = nullptr);

    juce::Array<MusicBrainzResult> search(const juce::String& query,
                                          const juce::String& entity,
                                          juce::String& error,
                                          const std::atomic<bool>* cancel = nullptr) const;

private:
    Fetcher fetcher;
};
} // namespace tandem
