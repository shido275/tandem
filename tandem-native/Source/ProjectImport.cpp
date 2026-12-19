#include "ProjectImport.h"
#include "ProjectIO.h"
#include "Theme.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <set>
#include <vector>

namespace tandem
{
namespace ProjectImport
{
namespace
{
//==============================================================================
// Shared helpers
//==============================================================================

constexpr double kEpsilon = 1.0e-9;
constexpr size_t kMaxImportBytes = 512u * 1024u * 1024u;

bool inRange(size_t size, size_t offset, size_t count)
{
    return offset <= size && count <= size - offset;
}

uint16_t le16(const uint8_t* p)
{
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

uint32_t le24(const uint8_t* p)
{
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8)
           | (static_cast<uint32_t>(p[2]) << 16);
}

uint32_t le32(const uint8_t* p)
{
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8)
           | (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

uint16_t be16(const uint8_t* p)
{
    return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

uint32_t be32(const uint8_t* p)
{
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16)
           | (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

uint64_t be64(const uint8_t* p)
{
    return (static_cast<uint64_t>(be32(p)) << 32) | static_cast<uint64_t>(be32(p + 4));
}

double beFloat(const uint8_t* p)
{
    const uint32_t bits = be32(p);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return static_cast<double>(value);
}

double beDouble(const uint8_t* p)
{
    const uint64_t bits = be64(p);
    double value = 0.0;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

double leFloat(const uint8_t* p)
{
    const uint32_t bits = le32(p);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return static_cast<double>(value);
}

juce::String utf8(const uint8_t* data, size_t length)
{
    return juce::String::fromUTF8(reinterpret_cast<const char*>(data), static_cast<int>(length));
}

juce::String utf8(const std::vector<uint8_t>& data)
{
    return utf8(data.data(), data.size());
}

juce::String utf16le(const uint8_t* data, size_t length)
{
    juce::String result;

    for (size_t i = 0; i + 1 < length; i += 2)
    {
        const auto code = le16(data + i);

        if (code == 0)
            continue;

        if (code >= 0xd800 && code <= 0xdbff && i + 3 < length)
        {
            const auto low = le16(data + i + 2);

            if (low >= 0xdc00 && low <= 0xdfff)
            {
                const uint32_t combined =
                    0x10000u + ((static_cast<uint32_t>(code) - 0xd800u) << 10)
                    + (static_cast<uint32_t>(low) - 0xdc00u);
                result += juce::String::charToString(static_cast<juce::juce_wchar>(combined));
                i += 2;
                continue;
            }
        }

        result += juce::String::charToString(static_cast<juce::juce_wchar>(code));
    }

    return result;
}

juce::String cString(const uint8_t* data, size_t length)
{
    size_t end = 0;

    while (end < length && data[end] != 0)
        ++end;

    return utf8(data, end);
}

int normalizeBeatsPerBar(int numerator, int denominator)
{
    if (numerator <= 0 || denominator <= 0)
        return 4;

    const double quarterBeats =
        denominator == 4 ? static_cast<double>(numerator)
                         : static_cast<double>(numerator) * 4.0 / static_cast<double>(denominator);
    return juce::jlimit(1, 32, static_cast<int>(std::lround(quarterBeats)));
}

double clampBpm(double bpm)
{
    if (!std::isfinite(bpm) || bpm <= 0.0)
        return 120.0;

    return juce::jlimit(10.0, 999.0, bpm);
}

float clampUnit(double value, float fallback = 0.8f)
{
    if (!std::isfinite(value))
        return fallback;

    return static_cast<float>(juce::jlimit(0.0, 1.0, value));
}

double secondsToBeats(double seconds, double bpm)
{
    return seconds * bpm / 60.0;
}

juce::Colour parseColour(const juce::String& text, juce::Colour fallback)
{
    auto hex = text.trim().retainCharacters("0123456789abcdefABCDEF");

    if (hex.length() == 6)
        hex = "ff" + hex;

    if (hex.length() == 8)
    {
        const auto value = hex.getHexValue32();
        const auto colour = juce::Colour::fromRGBA(static_cast<uint8>((value >> 16) & 0xff),
                                                   static_cast<uint8>((value >> 8) & 0xff),
                                                   static_cast<uint8>(value & 0xff),
                                                   static_cast<uint8>((value >> 24) & 0xff));
        if (colour.getAlpha() == 0)
            return fallback.withAlpha(static_cast<juce::uint8>(0xff));
        return colour;
    }

    return fallback;
}

juce::Colour paletteColour(int index)
{
    return Colour::trackPalette[static_cast<size_t>(index) % Colour::trackPaletteSize];
}

void resetProjectForImport(Project& project, const juce::File& file, const juce::String& fallbackName)
{
    project.name = file.getFileNameWithoutExtension().isNotEmpty() ? file.getFileNameWithoutExtension()
                                                                   : fallbackName;
    project.metadata = {};
    project.bpm.store(120.0);
    project.beatsPerBar.store(4);
    project.bars.store(8);
    project.metronome.store(false);
    project.loopEnabled.store(false);
    project.loopStart.store(0.0);
    project.loopEnd.store(32.0);
    project.timeSelStart.store(0.0);
    project.timeSelEnd.store(0.0);
    project.snap.store(0.25);
    project.metronomeLevel.store(0.7f);
    project.clickSound.store(0);
    project.masterGain.store(0.82f);
    project.masterPeak.store(0.0f);
    project.markers.clear();
    project.tracks.clear();
    project.extState.clear();
    project.projectFile = file;
}

void commitImportedProject(Project& target, Project& imported, const juce::File& saveTarget)
{
    target.name = imported.name;
    target.metadata = imported.metadata;
    target.bpm.store(imported.bpm.load());
    target.beatsPerBar.store(imported.beatsPerBar.load());
    target.bars.store(imported.bars.load());
    target.metronome.store(imported.metronome.load());
    target.loopEnabled.store(imported.loopEnabled.load());
    target.loopStart.store(imported.loopStart.load());
    target.loopEnd.store(imported.loopEnd.load());
    target.timeSelStart.store(imported.timeSelStart.load());
    target.timeSelEnd.store(imported.timeSelEnd.load());
    target.snap.store(imported.snap.load());
    target.metronomeLevel.store(imported.metronomeLevel.load());
    target.clickSound.store(imported.clickSound.load());
    target.masterGain.store(imported.masterGain.load());
    target.masterPeak.store(imported.masterPeak.load());
    target.tracks = std::move(imported.tracks);
    target.markers = std::move(imported.markers);
    target.extState = std::move(imported.extState);
    target.projectFile = saveTarget;
}

Track* addImportedTrack(Project& project, const juce::String& name, const juce::String& instrument,
                        juce::Colour colour)
{
    if (static_cast<int>(project.tracks.size()) >= maxTracks)
        return nullptr;

    auto track = std::make_unique<Track>();
    track->name = name.isNotEmpty() ? name : ("Track " + juce::String(project.tracks.size() + 1));
    track->instrument = instrument;
    track->colour = colour;
    project.tracks.push_back(std::move(track));
    return project.tracks.back().get();
}

void appendNote(Project& project, const juce::String& line)
{
    if (project.metadata.notes.isNotEmpty())
        project.metadata.notes << "\n";

    project.metadata.notes << line;
}

juce::String safeStem(const juce::String& text)
{
    juce::String result;

    for (auto c : text)
    {
        const auto ch = static_cast<juce::juce_wchar>(c);
        if (juce::CharacterFunctions::isLetterOrDigit(ch) || ch == '-' || ch == '_' || ch == ' ')
            result << juce::String::charToString(ch);
        else
            result << "_";
    }

    return result.trim().isNotEmpty() ? result.trim() : "Imported";
}

juce::File decodeFileUrl(const juce::String& rawUrl)
{
    auto text = rawUrl.trim();

    if (text.startsWithIgnoreCase("file:"))
    {
        text = text.fromFirstOccurrenceOf("file:", false, false);
        while (text.startsWith("//"))
            text = text.substring(1);

        if (text.startsWithIgnoreCase("localhost/"))
            text = text.substring(9);

        text = juce::URL::removeEscapeChars(text);

        if (text.length() > 2 && text[0] == '/' && text[2] == ':')
            text = text.substring(1);

        return juce::File(text);
    }

    return juce::File(juce::URL::removeEscapeChars(text));
}

juce::File resolveProjectPath(const juce::File& projectFile, const juce::String& rawPath)
{
    auto text = rawPath.trim().unquoted();
    text = text.replaceCharacter('\\', '/');

    if (text.isEmpty())
        return {};

    if (text.startsWithIgnoreCase("file:"))
    {
        auto file = decodeFileUrl(text);
        if (file.existsAsFile())
            return file;
    }

    const auto projectDir = projectFile.getParentDirectory();
    juce::File direct(text);

    if (juce::File::isAbsolutePath(text) && direct.existsAsFile())
        return direct;

    const auto fileName = direct.getFileName();
    const auto withoutDrive =
        (text.length() > 1 && text[1] == ':') ? text.substring(2).trimCharactersAtStart("/")
                                               : text;
    const juce::File candidates[] = {
        projectDir.getChildFile(withoutDrive),
        projectDir.getChildFile(withoutDrive).getChildFile(fileName),
        projectDir.getChildFile("Audio").getChildFile(fileName),
        projectDir.getChildFile("audio").getChildFile(fileName),
        projectDir.getChildFile(fileName)
    };

    for (const auto& candidate : candidates)
        if (candidate.existsAsFile())
            return candidate;

    if (juce::File::isAbsolutePath(text))
        return direct;

    return projectDir.getChildFile(withoutDrive.isNotEmpty() ? withoutDrive : fileName);
}

void attachAudio(Clip& clip, const juce::File& file)
{
    clip.audioFile = file;

    if (file.existsAsFile())
    {
        double sampleRate = 0.0;
        clip.audioBuffer = ProjectIO::decodeAudioFile(file, &sampleRate);
        clip.audioSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    }
}

void ensureClipLength(Clip& clip)
{
    double end = 0.0;

    for (const auto& note : clip.notes)
        end = juce::jmax(end, note.start + note.length);

    if (clip.notes.empty())
        return;

    clip.length = juce::jmax(clip.length, end);
}

void finalizeProject(Project& project, double extraEndBeat = 0.0)
{
    project.bpm.store(clampBpm(project.bpm.load()));
    project.beatsPerBar.store(juce::jlimit(1, 32, project.beatsPerBar.load()));

    double maxEnd = extraEndBeat;

    for (auto& track : project.tracks)
    {
        for (auto& clip : track->clips)
        {
            ensureClipLength(clip);
            maxEnd = juce::jmax(maxEnd, clip.start + clip.length);
        }
    }

    for (const auto& marker : project.markers)
        maxEnd = juce::jmax(maxEnd, marker.beat);

    const double beatsPerBar = static_cast<double>(project.beatsPerBar.load());
    const int bars = juce::jlimit(1, 100000,
                                  juce::jmax(8, static_cast<int>(std::ceil(maxEnd / beatsPerBar - 1.0e-6))));
    project.bars.store(bars);
    project.loopEnd.store(static_cast<double>(bars) * beatsPerBar);
    project.loopStart.store(0.0);

    std::sort(project.markers.begin(), project.markers.end(),
              [](const Marker& a, const Marker& b) { return a.beat < b.beat; });
    project.ensureMarkerIds();

    if (project.name.trim().isEmpty())
        project.name = project.projectFile.getFileNameWithoutExtension().isNotEmpty()
                           ? project.projectFile.getFileNameWithoutExtension()
                           : "Imported project";
}

//==============================================================================
// XML and ZIP helpers
//==============================================================================

juce::String xmlAttr(const juce::XmlElement& element, const juce::String& name)
{
    for (int i = 0; i < element.getNumAttributes(); ++i)
    {
        const auto attrName = element.getAttributeName(i);

        if (attrName == name || attrName.endsWith(":" + name))
            return element.getAttributeValue(i);
    }

    return {};
}

juce::String xmlXid(const juce::XmlElement& element)
{
    for (int i = 0; i < element.getNumAttributes(); ++i)
    {
        const auto attrName = element.getAttributeName(i);

        if (attrName == "x:id" || attrName.endsWith(":id"))
            return element.getAttributeValue(i);
    }

    return {};
}

double xmlDouble(const juce::XmlElement& element, const juce::String& name, double fallback)
{
    const auto text = xmlAttr(element, name).trim();
    return text.isEmpty() ? fallback : text.getDoubleValue();
}

int xmlInt(const juce::XmlElement& element, const juce::String& name, int fallback)
{
    const auto text = xmlAttr(element, name).trim();
    return text.isEmpty() ? fallback : static_cast<int>(text.getDoubleValue());
}

bool xmlBool(const juce::XmlElement& element, const juce::String& name, bool fallback = false)
{
    const auto text = xmlAttr(element, name).trim().toLowerCase();
    if (text.isEmpty())
        return fallback;

    return text == "1" || text == "true" || text == "yes";
}

juce::XmlElement* xmlChild(const juce::XmlElement& element, const juce::String& tag)
{
    for (auto* child = element.getFirstChildElement(); child != nullptr;
         child = child->getNextElement())
        if (child->getTagName().equalsIgnoreCase(tag))
            return child;

    return nullptr;
}

juce::XmlElement* xmlByXid(const juce::XmlElement& element, const juce::String& xid)
{
    for (auto* child = element.getFirstChildElement(); child != nullptr;
         child = child->getNextElement())
        if (xmlXid(*child) == xid)
            return child;

    return nullptr;
}

void xmlCollectDescendants(const juce::XmlElement& element, const juce::String& tag,
                           std::vector<juce::XmlElement*>& out)
{
    for (auto* child = element.getFirstChildElement(); child != nullptr;
         child = child->getNextElement())
    {
        if (tag.isEmpty() || child->getTagName().equalsIgnoreCase(tag))
            out.push_back(child);

        xmlCollectDescendants(*child, tag, out);
    }
}

juce::XmlElement* xmlFirstDescendant(const juce::XmlElement& element, const juce::String& tag)
{
    for (auto* child = element.getFirstChildElement(); child != nullptr;
         child = child->getNextElement())
    {
        if (child->getTagName().equalsIgnoreCase(tag))
            return child;

        if (auto* found = xmlFirstDescendant(*child, tag))
            return found;
    }

    return nullptr;
}

juce::XmlElement* xmlFirstXid(const juce::XmlElement& element, const juce::String& xid)
{
    for (auto* child = element.getFirstChildElement(); child != nullptr;
         child = child->getNextElement())
    {
        if (xmlXid(*child) == xid)
            return child;

        if (auto* found = xmlFirstXid(*child, xid))
            return found;
    }

    return nullptr;
}

bool zipEntryData(juce::ZipFile& zip, const juce::String& entryName, std::vector<uint8_t>& out)
{
    const juce::ZipFile::ZipEntry* entry = zip.getEntry(entryName, true);

    if (entry == nullptr)
    {
        const auto wanted = entryName.replaceCharacter('\\', '/');

        for (int i = 0; i < zip.getNumEntries(); ++i)
        {
            const auto* candidate = zip.getEntry(i);

            if (candidate != nullptr
                && candidate->filename.replaceCharacter('\\', '/').equalsIgnoreCase(wanted))
            {
                entry = candidate;
                break;
            }
        }
    }

    if (entry == nullptr)
        return false;

    std::unique_ptr<juce::InputStream> stream(zip.createStreamForEntry(*entry));

    if (stream == nullptr)
        return false;

    out.clear();
    uint8_t buffer[16384];

    for (;;)
    {
        const int read = stream->read(buffer, static_cast<int>(sizeof(buffer)));

        if (read <= 0)
            break;

        if (out.size() + static_cast<size_t>(read) > kMaxImportBytes)
            return false;

        out.insert(out.end(), buffer, buffer + read);
    }

    return !out.empty();
}

juce::String zipEntryText(juce::ZipFile& zip, const juce::String& entryName)
{
    std::vector<uint8_t> bytes;

    if (!zipEntryData(zip, entryName, bytes))
        return {};

    auto text = utf8(bytes);

    if (text.startsWithChar(static_cast<juce::juce_wchar>(0xfeff)))
        text = text.substring(1);

    return text;
}

juce::File extractZipEntry(juce::ZipFile& zip, const juce::String& entryName,
                           const juce::File& projectFile)
{
    std::vector<uint8_t> bytes;

    if (!zipEntryData(zip, entryName, bytes))
        return {};

    auto relative = entryName;
    relative = relative.replaceCharacter('\\', '/');
    const auto parts = juce::StringArray::fromTokens(relative, "/", "");
    auto folder = ProjectIO::recordingsFolder()
                      .getChildFile("Imported")
                      .getChildFile(safeStem(projectFile.getFileNameWithoutExtension()));

    for (const auto& part : parts)
    {
        if (part.isEmpty() || part == "." || part == "..")
            continue;

        folder = folder.getChildFile(part);
    }

    if (folder.getParentDirectory().createDirectory().failed())
        return {};

    if (!folder.replaceWithData(bytes.data(), bytes.size()))
        return {};

    return folder;
}

//==============================================================================
// Minimal UBJSON reader for Studio One performance files
//==============================================================================

struct UbValue
{
    enum class Type { nullValue, boolean, integer, number, string, array, object };

    Type type = Type::nullValue;
    bool boolValue = false;
    int64_t intValue = 0;
    double numberValue = 0.0;
    juce::String stringValue;
    std::vector<UbValue> arrayValue;
    std::map<juce::String, UbValue> objectValue;

    const UbValue* find(const juce::String& key) const
    {
        if (type != Type::object)
            return nullptr;

        const auto it = objectValue.find(key);
        return it == objectValue.end() ? nullptr : &it->second;
    }

    double asDouble(double fallback = 0.0) const
    {
        if (type == Type::number)
            return numberValue;

        if (type == Type::integer)
            return static_cast<double>(intValue);

        if (type == Type::boolean)
            return boolValue ? 1.0 : 0.0;

        return fallback;
    }
};

class UbjsonReader
{
public:
    UbjsonReader(const uint8_t* data, size_t size) : bytes(data), length(size) {}

    bool parse(UbValue& result)
    {
        return parseValue(result, 0) && !failed && position <= length;
    }

private:
    const uint8_t* bytes;
    size_t length;
    size_t position = 0;
    bool failed = false;

    bool readByte(uint8_t& value)
    {
        if (position >= length)
        {
            failed = true;
            return false;
        }

        value = bytes[position++];
        return true;
    }

    bool readBytes(uint8_t* dest, size_t count)
    {
        if (!inRange(length, position, count))
        {
            failed = true;
            return false;
        }

        std::memcpy(dest, bytes + position, count);
        position += count;
        return true;
    }

    bool readLength(int64_t& value)
    {
        uint8_t marker = 0;

        if (!readByte(marker))
            return false;

        switch (marker)
        {
            case 'i':
                return readSigned(1, value);
            case 'U':
                return readUnsigned(1, value);
            case 'I':
                return readSigned(2, value);
            case 'l':
                return readSigned(4, value);
            case 'L':
                return readSigned(8, value);
            default:
                failed = true;
                return false;
        }
    }

    bool readSigned(int count, int64_t& value)
    {
        uint8_t buffer[8] = {};

        if (!readBytes(buffer, static_cast<size_t>(count)))
            return false;

        if (count == 1)
            value = static_cast<int8_t>(buffer[0]);
        else if (count == 2)
            value = static_cast<int16_t>(be16(buffer));
        else if (count == 4)
            value = static_cast<int32_t>(be32(buffer));
        else
            value = static_cast<int64_t>(be64(buffer));

        return true;
    }

    bool readUnsigned(int count, int64_t& value)
    {
        uint8_t buffer[8] = {};

        if (!readBytes(buffer, static_cast<size_t>(count)))
            return false;

        if (count == 1)
            value = buffer[0];
        else if (count == 2)
            value = be16(buffer);
        else if (count == 4)
            value = be32(buffer);
        else
            value = static_cast<int64_t>(be64(buffer));

        return true;
    }

    bool readStringRaw(juce::String& text)
    {
        int64_t count = 0;

        if (!readLength(count) || count < 0 || count > static_cast<int64_t>(kMaxImportBytes))
        {
            failed = true;
            return false;
        }

        if (!inRange(length, position, static_cast<size_t>(count)))
        {
            failed = true;
            return false;
        }

        text = utf8(bytes + position, static_cast<size_t>(count));
        position += static_cast<size_t>(count);
        return true;
    }

    bool parseValue(UbValue& out, int depth)
    {
        if (depth > 64)
        {
            failed = true;
            return false;
        }

        uint8_t marker = 0;

        if (!readByte(marker))
            return false;

        switch (marker)
        {
            case 'Z':
                out.type = UbValue::Type::nullValue;
                return true;
            case 'T':
            case 'F':
                out.type = UbValue::Type::boolean;
                out.boolValue = marker == 'T';
                return true;
            case 'i':
            case 'U':
            case 'I':
            case 'l':
            case 'L':
            {
                out.type = UbValue::Type::integer;
                uint8_t buffer[8] = {};
                int count = marker == 'i' || marker == 'U' ? 1
                            : marker == 'I'                ? 2
                            : marker == 'l'                ? 4
                                                           : 8;
                if (!readBytes(buffer, static_cast<size_t>(count)))
                    return false;
                if (marker == 'i')
                    out.intValue = static_cast<int8_t>(buffer[0]);
                else if (marker == 'U')
                    out.intValue = buffer[0];
                else if (marker == 'I')
                    out.intValue = static_cast<int16_t>(be16(buffer));
                else if (marker == 'l')
                    out.intValue = static_cast<int32_t>(be32(buffer));
                else
                    out.intValue = static_cast<int64_t>(be64(buffer));
                return true;
            }
            case 'd':
            case 'D':
            {
                uint8_t buffer[8] = {};
                const int count = marker == 'd' ? 4 : 8;
                if (!readBytes(buffer, static_cast<size_t>(count)))
                    return false;
                out.type = UbValue::Type::number;
                out.numberValue = marker == 'd' ? beFloat(buffer) : beDouble(buffer);
                return true;
            }
            case 'C':
            {
                uint8_t c = 0;
                if (!readByte(c))
                    return false;
                out.type = UbValue::Type::string;
                out.stringValue = juce::String::charToString(static_cast<juce::juce_wchar>(c));
                return true;
            }
            case 'S':
            case 'H':
                out.type = UbValue::Type::string;
                return readStringRaw(out.stringValue);
            case '[':
            {
                out.type = UbValue::Type::array;
                out.arrayValue.clear();

                while (position < length && bytes[position] != ']')
                {
                    if (bytes[position] == 'N')
                    {
                        ++position;
                        continue;
                    }

                    UbValue item;

                    if (!parseValue(item, depth + 1))
                        return false;

                    out.arrayValue.push_back(std::move(item));
                }

                uint8_t close = 0;
                return readByte(close) && close == ']';
            }
            case '{':
            {
                out.type = UbValue::Type::object;
                out.objectValue.clear();

                while (position < length && bytes[position] != '}')
                {
                    if (bytes[position] == 'N')
                    {
                        ++position;
                        continue;
                    }

                    juce::String key;

                    if (!readStringRaw(key))
                        return false;

                    UbValue value;

                    if (!parseValue(value, depth + 1))
                        return false;

                    out.objectValue[key] = std::move(value);
                }

                uint8_t close = 0;
                return readByte(close) && close == '}';
            }
            case 'N':
                return parseValue(out, depth + 1);
            default:
                failed = true;
                return false;
        }
    }
};

//==============================================================================
// REAPER .rpp
//==============================================================================

struct RppNode
{
    juce::StringArray tokens;
    std::vector<std::unique_ptr<RppNode>> children;
    juce::String text;
};

juce::StringArray tokenizeRpp(const juce::String& line)
{
    juce::StringArray tokens;
    juce::String current;
    bool hasToken = false;
    juce::juce_wchar quote = 0;

    for (int i = 0; i < line.length(); ++i)
    {
        const auto c = line[i];

        if (quote != 0)
        {
            if (c == '\\' && i + 1 < line.length())
            {
                current << line[++i];
                hasToken = true;
            }
            else if (c == quote)
            {
                quote = 0;
            }
            else
            {
                current << c;
                hasToken = true;
            }
        }
        else if (c == '"' || c == '\'')
        {
            quote = c;
            hasToken = true;
        }
        else if (juce::CharacterFunctions::isWhitespace(c))
        {
            if (hasToken)
            {
                tokens.add(current);
                current.clear();
                hasToken = false;
            }
        }
        else
        {
            current << c;
            hasToken = true;
        }
    }

    if (hasToken)
        tokens.add(current);

    return tokens;
}

RppNode* rppChild(RppNode* node, const char* tag)
{
    if (node == nullptr)
        return nullptr;

    for (auto& child : node->children)
        if (!child->tokens.isEmpty() && child->tokens[0].equalsIgnoreCase(tag))
            return child.get();

    return nullptr;
}

RppNode* rppDescendant(RppNode* node, const char* tag, const char* second = nullptr)
{
    if (node == nullptr)
        return nullptr;

    for (auto& child : node->children)
    {
        if (!child->tokens.isEmpty() && child->tokens[0].equalsIgnoreCase(tag)
            && (second == nullptr
                || (child->tokens.size() > 1 && child->tokens[1].equalsIgnoreCase(second))))
            return child.get();

        if (auto* found = rppDescendant(child.get(), tag, second))
            return found;
    }

    return nullptr;
}

bool parseRppTree(const juce::String& text, std::unique_ptr<RppNode>& root)
{
    root = std::make_unique<RppNode>();
    std::vector<RppNode*> stack { root.get() };
    const auto lines = juce::StringArray::fromLines(text);

    for (auto rawLine : lines)
    {
        auto line = rawLine.trim();

        if (line.isEmpty())
            continue;

        if (line == ">")
        {
            if (stack.size() > 1)
                stack.pop_back();
            continue;
        }

        if (line.startsWithChar('|'))
        {
            auto* current = stack.back();
            if (current->text.isNotEmpty())
                current->text << "\n";
            current->text << line.substring(1);
            continue;
        }

        auto node = std::make_unique<RppNode>();

        if (line.startsWithChar('<'))
            node->tokens = tokenizeRpp(line.substring(1).trim());
        else
            node->tokens = tokenizeRpp(line);

        if (node->tokens.isEmpty())
            continue;

        auto* parent = stack.back();
        auto* raw = node.get();
        parent->children.push_back(std::move(node));

        if (line.startsWithChar('<'))
            stack.push_back(raw);
    }

    if (root->children.empty() || root->children[0]->tokens.isEmpty()
        || !root->children[0]->tokens[0].equalsIgnoreCase("REAPER_PROJECT"))
        return false;

    root = std::move(root->children[0]);
    return true;
}

int parseHexByte(const juce::String& token)
{
    return static_cast<int>(token.getHexValue32());
}

double rppNumber(RppNode* node, int index, double fallback)
{
    if (node == nullptr || node->tokens.size() <= index)
        return fallback;

    return node->tokens[index].getDoubleValue();
}

bool importReaper(Project& project, const juce::File& file, const juce::MemoryBlock& data,
                  juce::String& error)
{
    const auto text = utf8(static_cast<const uint8_t*>(data.getData()), data.getSize());
    std::unique_ptr<RppNode> root;

    if (!parseRppTree(text, root))
    {
        error = "This is not a valid REAPER project file.";
        return false;
    }

    resetProjectForImport(project, file, "REAPER project");
    const auto tempoNode = rppChild(root.get(), "TEMPO");
    double bpm = 120.0;

    if (tempoNode != nullptr && tempoNode->tokens.size() > 1)
    {
        bpm = tempoNode->tokens[1].getDoubleValue();
        if (tempoNode->tokens.size() > 3)
            project.beatsPerBar.store(normalizeBeatsPerBar(tempoNode->tokens[2].getIntValue(),
                                                           tempoNode->tokens[3].getIntValue()));
    }

    bpm = clampBpm(bpm);
    project.bpm.store(bpm);

    if (auto* notesNode = rppChild(root.get(), "NOTES"))
        project.metadata.notes = notesNode->text.trim();

    for (auto& child : root->children)
    {
        if (child->tokens.isEmpty() || !child->tokens[0].equalsIgnoreCase("MARKER"))
            continue;

        if (child->tokens.size() > 3 && child->tokens[3].isNotEmpty())
        {
            const auto posSeconds = child->tokens[2].getDoubleValue();
            project.markers.push_back({ child->tokens[3], secondsToBeats(posSeconds, bpm) });
        }
    }

    for (auto& child : root->children)
    {
        if (child->tokens.isEmpty() || !child->tokens[0].equalsIgnoreCase("TRACK"))
            continue;

        if (static_cast<int>(project.tracks.size()) >= maxTracks)
            break;

        auto* trackNode = child.get();
        const int trackIndex = static_cast<int>(project.tracks.size());
        auto* nameNode = rppChild(trackNode, "NAME");
        const auto colourNode = rppChild(trackNode, "PEAKCOL");
        auto trackColour = paletteColour(trackIndex);

        if (colourNode != nullptr && colourNode->tokens.size() > 1)
        {
            const auto value = static_cast<uint32_t>(colourNode->tokens[1].getIntValue());
            trackColour = juce::Colour::fromRGB(static_cast<uint8>(value & 0xff),
                                                static_cast<uint8>((value >> 8) & 0xff),
                                                static_cast<uint8>((value >> 16) & 0xff));
        }

        auto* newTrack = addImportedTrack(
            project,
            nameNode != nullptr && nameNode->tokens.size() > 1 ? nameNode->tokens[1] : juce::String(),
            "Audio", trackColour);

        if (newTrack == nullptr)
            break;

        if (auto* volPan = rppChild(trackNode, "VOLPAN"); volPan != nullptr && volPan->tokens.size() > 2)
        {
            newTrack->gain.store(static_cast<float>(juce::jlimit(0.0, 2.0, volPan->tokens[1].getDoubleValue())));
            newTrack->pan.store(
                static_cast<float>(juce::jlimit(-1.0, 1.0, volPan->tokens[2].getDoubleValue())));
        }

        if (auto* muteSolo = rppChild(trackNode, "MUTESOLO");
            muteSolo != nullptr && muteSolo->tokens.size() > 1)
        {
            const int flags = muteSolo->tokens[1].getIntValue();
            newTrack->mute.store((flags & 1) != 0);
            newTrack->solo.store((flags & 2) != 0);
        }

        for (auto& itemPtr : trackNode->children)
        {
            auto* item = itemPtr.get();

            if (item->tokens.isEmpty() || !item->tokens[0].equalsIgnoreCase("ITEM"))
                continue;

            const double positionSeconds = rppNumber(rppChild(item, "POSITION"), 1, 0.0);
            const double lengthSeconds = rppNumber(rppChild(item, "LENGTH"), 1, 0.0);
            const double clipStartBeats = secondsToBeats(positionSeconds, bpm);
            const double clipLengthBeats = juce::jmax(0.01, secondsToBeats(lengthSeconds, bpm));
            auto* itemNameNode = rppChild(item, "NAME");
            const auto itemName = itemNameNode != nullptr && itemNameNode->tokens.size() > 1
                                      ? itemNameNode->tokens[1]
                                      : juce::String();

            if (auto* midiSource = rppDescendant(item, "SOURCE", "MIDI"))
            {
                int ppq = 960;
                double currentTick = 0.0;
                const double itemEndTick = juce::jmax(1.0, clipLengthBeats * ppq);
                struct PendingNote
                {
                    double startTick = 0.0;
                    double velocity = 0.8;
                };
                std::map<int, std::vector<PendingNote>> pending;
                Clip clip;
                clip.name = itemName.isNotEmpty() ? itemName : "MIDI item";
                clip.start = clipStartBeats;
                clip.length = clipLengthBeats;
                clip.colour = trackColour;

                for (auto& lineNode : midiSource->children)
                {
                    if (lineNode->tokens.isEmpty())
                        continue;

                    const auto tag = lineNode->tokens[0];

                    if (tag.equalsIgnoreCase("HASDATA") && lineNode->tokens.size() > 2)
                    {
                        ppq = juce::jlimit(24, 9600, lineNode->tokens[2].getIntValue());
                        continue;
                    }

                    if (!tag.equalsIgnoreCase("E") && !tag.equalsIgnoreCase("e"))
                        continue;

                    if (lineNode->tokens.size() < 4)
                        continue;

                    currentTick += lineNode->tokens[1].getDoubleValue();
                    const int status = parseHexByte(lineNode->tokens[2]);
                    const int type = status & 0xf0;
                    const int data1 = parseHexByte(lineNode->tokens[3]);
                    const int data2 = lineNode->tokens.size() > 4 ? parseHexByte(lineNode->tokens[4]) : 0;
                    const int key = (status & 0x0f) * 128 + data1;

                    if (type == 0x90 && data2 > 0)
                    {
                        pending[key].push_back({ currentTick, juce::jlimit(0, 127, data2) / 127.0 });
                    }
                    else if (type == 0x80 || (type == 0x90 && data2 == 0))
                    {
                        auto& queue = pending[key];
                        if (!queue.empty())
                        {
                            const auto started = queue.front();
                            queue.erase(queue.begin());
                            const double startBeats = started.startTick / ppq;
                            const double duration = juce::jmax(0.01, (currentTick - started.startTick) / ppq);
                            clip.notes.push_back({ data1, startBeats, duration,
                                                   static_cast<float>(started.velocity) });
                        }
                    }
                }

                for (auto& entry : pending)
                {
                    for (const auto& note : entry.second)
                    {
                        const double startBeats = note.startTick / ppq;
                        const double duration =
                            juce::jmax(0.01, (juce::jmax(itemEndTick, note.startTick + ppq * 0.25)
                                              - note.startTick)
                                                 / ppq);
                        clip.notes.push_back({ entry.first % 128, startBeats, duration,
                                               static_cast<float>(note.velocity) });
                    }
                }

                if (!clip.notes.empty())
                {
                    ensureClipLength(clip);
                    newTrack->clips.push_back(std::move(clip));
                }

                continue;
            }

            RppNode* fileNode = rppDescendant(item, "FILE");

            if (fileNode != nullptr && fileNode->tokens.size() > 1)
            {
                const auto audioPath = resolveProjectPath(file, fileNode->tokens[1]);
                Clip clip;
                clip.name = itemName.isNotEmpty() ? itemName : audioPath.getFileName();
                clip.start = clipStartBeats;
                clip.length = clipLengthBeats;
                clip.colour = trackColour;
                attachAudio(clip, audioPath);
                newTrack->clips.push_back(std::move(clip));
            }
        }
    }

    finalizeProject(project);
    return true;
}

//==============================================================================
// FL Studio .flp
//==============================================================================

struct FlChannel
{
    juce::String name;
    juce::String samplePath;
    int type = 0;
    float gain = 0.8f;
    float pan = 0.0f;
};

struct FlNote
{
    uint32_t position = 0;
    uint16_t channel = 0;
    uint32_t length = 0;
    uint16_t key = 60;
    uint8_t velocity = 100;
};

struct FlPattern
{
    juce::String name;
    juce::Colour colour;
    std::vector<FlNote> notes;
};

struct FlMarker
{
    int type = 0;
    uint32_t tick = 0;
    juce::String name;
    int numerator = 0;
    int denominator = 0;
};

bool readFlpVarInt(const uint8_t* bytes, size_t size, size_t& position, uint32_t& value)
{
    value = 0;
    int shift = 0;

    for (int i = 0; i < 5; ++i)
    {
        if (position >= size)
            return false;

        const uint8_t byte = bytes[position++];
        value |= static_cast<uint32_t>(byte & 0x7f) << shift;

        if ((byte & 0x80) == 0)
            return true;

        shift += 7;
    }

    return false;
}

juce::String decodeFlText(const uint8_t* bytes, size_t size)
{
    if (size == 0)
        return {};

    // FL Studio text events are UTF-16LE; the version event is ASCII and is
    // decoded separately.
    if (size >= 2 && (size % 2) == 0)
    {
        auto text = utf16le(bytes, size).trimEnd();
        if (text.isNotEmpty() || size <= 2)
            return text;
    }

    return cString(bytes, size);
}

bool importFlStudio(Project& project, const juce::File& file, const juce::MemoryBlock& data,
                    juce::String& error)
{
    const auto* bytes = static_cast<const uint8_t*>(data.getData());
    const size_t size = data.getSize();

    if (size < 22 || std::memcmp(bytes, "FLhd", 4) != 0)
    {
        error = "This is not a valid FL Studio project file.";
        return false;
    }

    const uint32_t headerLength = le32(bytes + 4);
    const size_t chunkOffset = 8 + static_cast<size_t>(headerLength);

    if (!inRange(size, chunkOffset, 8) || std::memcmp(bytes + chunkOffset, "FLdt", 4) != 0)
    {
        error = "This FL Studio project file is damaged or incomplete.";
        return false;
    }

    const int format = static_cast<int16_t>(le16(bytes + 8));
    const int ppq = juce::jlimit(1, 9600, static_cast<int>(le16(bytes + 12)));

    if (format != 0)
    {
        error = "This FL Studio file is a preset or state file, not a project.";
        return false;
    }

    const uint32_t dataLength = le32(bytes + chunkOffset + 4);
    const size_t eventsStart = chunkOffset + 8;
    const size_t eventsEnd = eventsStart + juce::jmin(static_cast<size_t>(dataLength), size - eventsStart);

    resetProjectForImport(project, file, "FL Studio project");

    std::map<int, FlChannel> channels;
    std::map<int, FlPattern> patterns;
    std::map<int, std::vector<uint8_t>> arrangementItems;
    int currentChannel = -1;
    int currentPattern = -1;
    int currentArrangement = 0;
    int firstArrangement = -1;
    int selectedArrangement = -1;
    uint32_t recordFlags = 0;
    bool hasRecordFlags = false;
    juce::String versionText;
    juce::String title;
    juce::String comments;
    juce::String genre;
    juce::String artists;
    double tempo = 0.0;
    double oldTempoWhole = 0.0;
    double oldTempoFine = 0.0;
    bool hasTempo = false;
    bool hasOldTempoWhole = false;
    bool hasOldTempoFine = false;
    int timeSigNumerator = 4;
    int timeSigDenominator = 4;
    bool hasTimeSig = false;
    int pendingNumerator = 0;
    int pendingDenominator = 0;
    FlMarker pendingMarker;
    bool hasPendingMarker = false;
    juce::String pendingMarkerName;
    std::vector<FlNote> pendingNotes;

    auto flushMarker = [&]()
    {
        if (!hasPendingMarker)
            return;

        if (pendingMarker.numerator > 0 && pendingMarker.denominator > 0)
        {
            if (pendingMarker.type == 8 && pendingMarker.tick == 0)
                project.beatsPerBar.store(
                    normalizeBeatsPerBar(pendingMarker.numerator, pendingMarker.denominator));
        }

        if (pendingMarker.type != 8)
        {
            if (pendingMarker.name.isEmpty() && pendingMarker.tick == 0)
            {
                // Do not create an unnamed start marker.
            }
            else
            {
                project.markers.push_back(
                    { pendingMarker.name.isNotEmpty() ? pendingMarker.name
                                                      : ("Marker " + juce::String(project.markers.size() + 1)),
                      static_cast<double>(pendingMarker.tick) / static_cast<double>(ppq) });
            }
        }

        pendingMarker = {};
        hasPendingMarker = false;
        pendingMarkerName.clear();
    };

    size_t position = eventsStart;

    while (position < eventsEnd)
    {
        const uint8_t id = bytes[position++];

        if (id == 0xAC)
        {
            if (!inRange(eventsEnd, position, 4))
                break;

            const uint32_t extendedId = le32(bytes + position);
            position += 4;
            const int sizeClass = static_cast<int>((extendedId >> 28) & 0xf);
            size_t skip = 0;

            if (sizeClass == 0)
                skip = 1;
            else if (sizeClass == 4)
                skip = 2;
            else if (sizeClass == 8)
                skip = 4;
            else
            {
                uint32_t length = 0;

                if (!readFlpVarInt(bytes, eventsEnd, position, length))
                    break;

                skip = length;
            }

            if (!inRange(eventsEnd, position, skip))
                break;

            position += skip;
            continue;
        }

        if (id < 0xC0)
        {
            size_t width = id < 0x40 ? 1 : (id < 0x80 ? 2 : 4);

            if (!inRange(eventsEnd, position, width))
                break;

            uint32_t value = width == 1   ? bytes[position]
                             : width == 2 ? le16(bytes + position)
                                          : le32(bytes + position);
            position += width;

            switch (id)
            {
                case 0x40:
                    currentChannel = static_cast<int>(value);
                    channels[currentChannel];
                    break;
                case 0x41:
                {
                    currentPattern = static_cast<int>(value);
                    auto& pattern = patterns[currentPattern];

                    if (!pendingNotes.empty())
                    {
                        pattern.notes = std::move(pendingNotes);
                        pendingNotes.clear();
                    }
                    break;
                }
                case 0x63:
                    currentArrangement = static_cast<int>(value);
                    if (firstArrangement < 0)
                        firstArrangement = currentArrangement;
                    break;
                case 0x64:
                    selectedArrangement = static_cast<int>(value);
                    break;
                case 0x15:
                    if (currentChannel >= 0)
                        channels[currentChannel].type = static_cast<int>(value);
                    break;
                case 0x11:
                    timeSigNumerator = static_cast<int>(value);
                    hasTimeSig = true;
                    break;
                case 0x12:
                    timeSigDenominator = static_cast<int>(value);
                    hasTimeSig = true;
                    break;
                case 0x21:
                    pendingNumerator = static_cast<int>(value);
                    if (hasPendingMarker)
                        pendingMarker.numerator = pendingNumerator;
                    break;
                case 0x22:
                    pendingDenominator = static_cast<int>(value);
                    if (hasPendingMarker)
                        pendingMarker.denominator = pendingDenominator;
                    break;
                case 0x94:
                {
                    flushMarker();
                    pendingMarker = {};
                    pendingMarker.type = static_cast<int>((value >> 24) & 0xff);
                    pendingMarker.tick = value & 0xffffffu;
                    pendingMarker.name = pendingMarkerName;
                    pendingMarker.numerator = pendingNumerator;
                    pendingMarker.denominator = pendingDenominator;
                    pendingMarkerName.clear();
                    hasPendingMarker = true;
                    break;
                }
                case 0x42:
                    oldTempoWhole = static_cast<double>(value);
                    hasOldTempoWhole = true;
                    break;
                case 0x5D:
                    oldTempoFine = static_cast<double>(value);
                    hasOldTempoFine = true;
                    break;
                case 0x9C:
                    tempo = static_cast<double>(value) / 1000.0;
                    hasTempo = true;
                    break;
                case 0x96:
                    if (currentPattern >= 0)
                        patterns[currentPattern].colour =
                            parseColour(juce::String::toHexString(static_cast<int>(value)), juce::Colour());
                    break;
                case 0xA9:
                    recordFlags = value;
                    hasRecordFlags = true;
                    break;
                default:
                    break;
            }

            continue;
        }

        uint32_t length = 0;

        if (!readFlpVarInt(bytes, eventsEnd, position, length))
            break;

        if (!inRange(eventsEnd, position, length))
            break;

        const uint8_t* payload = bytes + position;
        const size_t payloadSize = length;
        position += length;
        const bool isText = (id >= 0xC0 && id <= 0xCF) || id == 231 || id == 239 || id == 241
                            || id == 199;

        if (isText)
        {
            const auto text = (id == 199) ? cString(payload, payloadSize).trim()
                                          : decodeFlText(payload, payloadSize).trim();

            switch (id)
            {
                case 0xC0:
                    if (currentChannel >= 0)
                        channels[currentChannel].name = text;
                    break;
                case 0xC4:
                    if (currentChannel >= 0)
                        channels[currentChannel].samplePath = text;
                    break;
                case 0xC1:
                    if (currentPattern >= 0)
                        patterns[currentPattern].name = text;
                    break;
                case 0xC2:
                    title = text;
                    break;
                case 0xC3:
                    comments = text;
                    break;
                case 0xCE:
                    genre = text;
                    break;
                case 0xCF:
                    artists = text;
                    break;
                case 0xCD:
                    if (hasPendingMarker)
                    {
                        pendingMarker.name = text;
                    }
                    else
                    {
                        pendingMarkerName = text;
                    }
                    if (hasPendingMarker)
                        pendingMarker.name = text;
                    break;
                case 0xC7:
                    versionText = text;
                    break;
                default:
                    break;
            }
        }
        else
        {
            switch (id)
            {
                case 0xDB:
                    if (currentChannel >= 0 && payloadSize >= 24)
                    {
                        const int32_t pan = static_cast<int32_t>(le32(payload));
                        const uint32_t volume = le32(payload + 4);
                        channels[currentChannel].pan =
                            static_cast<float>(juce::jlimit(-1.0, 1.0, pan / 6400.0));
                        channels[currentChannel].gain = static_cast<float>(
                            juce::jlimit(0.0, 1.5, (volume / 10000.0) * 0.8));
                    }
                    break;
                case 0xE0:
                {
                    auto& destination = currentPattern >= 0 ? patterns[currentPattern].notes : pendingNotes;

                    for (size_t i = 0; i + 24 <= payloadSize; i += 24)
                    {
                        FlNote note;
                        note.position = le32(payload + i);
                        note.channel = le16(payload + i + 6);
                        note.length = le32(payload + i + 8);
                        note.key = le16(payload + i + 12);
                        note.velocity = payload[i + 21];
                        destination.push_back(note);
                    }
                    break;
                }
                case 0xE9:
                    arrangementItems[currentArrangement].assign(payload, payload + payloadSize);
                    if (firstArrangement < 0)
                        firstArrangement = currentArrangement;
                    break;
                default:
                    break;
            }
        }
    }

    flushMarker();

    if (hasTempo)
        project.bpm.store(clampBpm(tempo));
    else if (hasOldTempoWhole)
        project.bpm.store(clampBpm(oldTempoWhole + (hasOldTempoFine ? oldTempoFine / 1000.0 : 0.0)));

    if (hasTimeSig && project.beatsPerBar.load() == 4)
        project.beatsPerBar.store(normalizeBeatsPerBar(timeSigNumerator, timeSigDenominator));

    project.name = title.isNotEmpty() ? title : file.getFileNameWithoutExtension();
    project.metadata.genre = genre;
    project.metadata.artist = artists;
    project.metadata.notes = comments;

    std::map<int, Track*> channelTracks;
    std::set<int> usedTrackIndexes;
    const auto addChannelTrack = [&](int channelIndex)
    {
        if (usedTrackIndexes.count(channelIndex) != 0
            || static_cast<int>(project.tracks.size()) >= maxTracks)
            return static_cast<Track*>(nullptr);

        const auto it = channels.find(channelIndex);
        const auto name = it != channels.end() && it->second.name.isNotEmpty()
                              ? it->second.name
                              : ("Channel " + juce::String(channelIndex + 1));
        auto* track = addImportedTrack(project, name,
                                       it != channels.end() && it->second.type == 4 ? "Audio" : "Synth",
                                       paletteColour(static_cast<int>(project.tracks.size())));
        if (track != nullptr)
        {
            if (it != channels.end())
            {
                track->gain.store(it->second.gain);
                track->pan.store(it->second.pan);
            }
            channelTracks[channelIndex] = track;
            usedTrackIndexes.insert(channelIndex);
        }
        return track;
    };

    for (const auto& entry : channels)
    {
        if (static_cast<int>(project.tracks.size()) >= maxTracks)
            break;
        addChannelTrack(entry.first);
    }

    const int chosenArrangement =
        selectedArrangement >= 0 && arrangementItems.count(selectedArrangement) != 0
            ? selectedArrangement
            : (arrangementItems.count(firstArrangement) != 0 ? firstArrangement
                                                             : (arrangementItems.empty()
                                                                    ? -1
                                                                    : arrangementItems.begin()->first));
    const auto itemsIt = chosenArrangement >= 0 ? arrangementItems.find(chosenArrangement)
                                                : arrangementItems.end();
    const size_t itemRecordSize =
        hasRecordFlags ? ((recordFlags & 0x2u) == 0 ? 60u : ((recordFlags & 0x8u) == 0 ? 80u : 88u))
                       : 0u;

    auto detectItemRecordSize = [&](size_t rawSize) -> size_t
    {
        if (itemRecordSize != 0 && rawSize % itemRecordSize == 0)
            return itemRecordSize;

        const int major = versionText.upToFirstOccurrenceOf(".", false, false).getIntValue();
        const auto minorText = versionText.fromFirstOccurrenceOf(".", false, false);
        const int minor = minorText.upToFirstOccurrenceOf(".", false, false).getIntValue();
        size_t guessed = 32;

        if (major >= 26)
            guessed = 88;
        else if (major >= 25 || (major == 24 && minor >= 2))
            guessed = 80;
        else if (major >= 21)
            guessed = 60;
        else if (major >= 9)
            guessed = 32;
        else if (major >= 3)
            guessed = 28;
        else if (major > 0)
            guessed = 20;

        if (rawSize % guessed == 0)
            return guessed;

        for (const size_t candidate : { 88u, 80u, 60u, 32u, 28u, 20u })
            if (rawSize % candidate == 0)
                return candidate;

        return 0;
    };

    bool createdPlaylistClip = false;

    if (itemsIt != arrangementItems.end() && !itemsIt->second.empty())
    {
        const auto& raw = itemsIt->second;
        const size_t recordSize = detectItemRecordSize(raw.size());
        const auto& p = raw;

        if (recordSize >= 32)
        {
            for (size_t offset = 0; offset + recordSize <= raw.size(); offset += recordSize)
            {
                const uint32_t itemPosition = le32(p.data() + offset);
                const uint16_t patternBase = le16(p.data() + offset + 4);
                const uint16_t itemIndex = le16(p.data() + offset + 6);
                const uint32_t itemLength = le32(p.data() + offset + 8);
                const uint16_t itemFlags = recordSize >= 20 ? le16(p.data() + offset + 18) : 0;
                const uint32_t startOffsetRaw =
                    recordSize >= 28 ? le32(p.data() + offset + 24) : 0u;

                if (itemLength == 0)
                    continue;

                const double clipStartBeats =
                    static_cast<double>(itemPosition) / static_cast<double>(ppq);
                const double clipLengthBeats =
                    static_cast<double>(itemLength) / static_cast<double>(ppq);

                const bool isPatternItem =
                    itemIndex >= 20480u
                    || (patternBase >= 20480u && itemIndex >= patternBase);

                if (isPatternItem)
                {
                    const uint16_t base = patternBase >= 20480u ? patternBase : 20480u;
                    const int patternIndex = static_cast<int>(itemIndex - base);
                    const auto patternIt = patterns.find(patternIndex);

                    if (patternIt == patterns.end())
                        continue;

                    const auto& pattern = patternIt->second;
                    uint32_t startOffset = startOffsetRaw;

                    if (startOffset == 0xffffffffu || startOffset > itemLength)
                        startOffset = 0;

                    for (const auto& channelEntry : channelTracks)
                    {
                        const int channelIndex = channelEntry.first;
                        auto* track = channelEntry.second;
                        Clip clip;
                        clip.name = pattern.name.isNotEmpty() ? pattern.name
                                                              : ("Pattern " + juce::String(patternIndex + 1));
                        clip.start = clipStartBeats;
                        clip.length = clipLengthBeats;
                        clip.colour = pattern.colour.getAlpha() > 0 ? pattern.colour : track->colour;

                        for (const auto& note : pattern.notes)
                        {
                            if (static_cast<int>(note.channel) != channelIndex)
                                continue;

                            if (note.position < startOffset
                                || note.position >= startOffset + itemLength)
                                continue;

                            const double relativeStart =
                                static_cast<double>(note.position - startOffset)
                                / static_cast<double>(ppq);
                            const double length =
                                juce::jmax(0.01, static_cast<double>(note.length)
                                                    / static_cast<double>(ppq));
                            clip.notes.push_back({ juce::jlimit(0, 127, static_cast<int>(note.key)),
                                                   relativeStart, length,
                                                   clampUnit(note.velocity / 127.0) });
                        }

                        if (!clip.notes.empty())
                        {
                            ensureClipLength(clip);
                            track->clips.push_back(std::move(clip));
                            createdPlaylistClip = true;
                        }
                    }
                }
                else if (itemIndex <= patternBase)
                {
                    const int channelIndex = static_cast<int>(itemIndex);
                    const auto channelIt = channels.find(channelIndex);

                    if (channelIt == channels.end())
                        continue;

                    const auto& channel = channelIt->second;
                    auto* track = channelTracks.count(channelIndex) != 0
                                      ? channelTracks[channelIndex]
                                      : addChannelTrack(channelIndex);

                    if (track == nullptr)
                        continue;

                    if (channel.type == 4 || channel.samplePath.isNotEmpty())
                    {
                        Clip clip;
                        clip.name = channel.name.isNotEmpty()
                                        ? channel.name
                                        : juce::File(channel.samplePath).getFileName();
                        clip.start = clipStartBeats;
                        clip.length = clipLengthBeats;
                        clip.colour = track->colour;

                        if (recordSize >= 56)
                        {
                            const double gain = leFloat(p.data() + offset + 52);
                            if (std::isfinite(gain) && gain > 0.001 && gain < 8.0)
                                clip.gain = static_cast<float>(gain);
                        }

                        if ((itemFlags & 0x2000u) != 0)
                            clip.name << " (muted)";

                        attachAudio(clip, resolveProjectPath(file, channel.samplePath));
                        track->clips.push_back(std::move(clip));
                        createdPlaylistClip = true;
                    }
                }
            }
        }
    }

    if (!createdPlaylistClip)
    {
        double runningBeats = 0.0;

        for (const auto& entry : patterns)
        {
            const auto& pattern = entry.second;

            if (pattern.notes.empty())
                continue;

            uint32_t maxEnd = 0;

            for (const auto& note : pattern.notes)
                maxEnd = juce::jmax(maxEnd, note.position + note.length);

            const double patternLength =
                juce::jmax(4.0, std::ceil(static_cast<double>(maxEnd) / ppq));

            for (const auto& channelEntry : channelTracks)
            {
                auto* track = channelEntry.second;
                Clip clip;
                clip.name = pattern.name.isNotEmpty() ? pattern.name
                                                      : ("Pattern " + juce::String(entry.first + 1));
                clip.start = runningBeats;
                clip.length = patternLength;
                clip.colour = pattern.colour.getAlpha() > 0 ? pattern.colour : track->colour;

                for (const auto& note : pattern.notes)
                {
                    if (static_cast<int>(note.channel) != channelEntry.first)
                        continue;

                    clip.notes.push_back({ juce::jlimit(0, 127, static_cast<int>(note.key)),
                                           static_cast<double>(note.position) / ppq,
                                           juce::jmax(0.01, static_cast<double>(note.length) / ppq),
                                           clampUnit(note.velocity / 127.0) });
                }

                if (!clip.notes.empty())
                {
                    ensureClipLength(clip);
                    track->clips.push_back(std::move(clip));
                }
            }

            runningBeats += patternLength;
        }
    }

    finalizeProject(project);
    return true;
}

//==============================================================================
// Cubase .cpr (Cubase 12+ documented subset)
//==============================================================================

bool findBytes(const std::vector<uint8_t>& data, const uint8_t* pattern, size_t patternLength,
               size_t start, size_t& found)
{
    if (patternLength == 0 || data.size() < patternLength || start > data.size() - patternLength)
        return false;

    for (size_t i = start; i + patternLength <= data.size(); ++i)
    {
        if (std::memcmp(data.data() + i, pattern, patternLength) == 0)
        {
            found = i;
            return true;
        }
    }

    return false;
}

bool cprBomStringBefore(const uint8_t* data, size_t size, size_t end, juce::String& text,
                        size_t maxLength = 100)
{
    (void) size;

    for (size_t length = 1; length < maxLength && end >= length + 4; ++length)
    {
        const size_t start = end - length;

        if (static_cast<size_t>(be32(data + start - 4)) != length + 4)
            continue;

        bool printable = true;

        for (size_t i = start; i < end; ++i)
        {
            if (data[i] < 0x20 || data[i] == 0x7f)
            {
                printable = false;
                break;
            }
        }

        if (!printable)
            continue;

        text = utf8(data + start, length);
        return true;
    }

    return false;
}

double detectCprBpm(const std::vector<uint8_t>& data)
{
    const char* markers[] = { "MTempoTrackEvent", "MTempoEvent", "MTempoTrack" };
    double firstPlausible = 0.0;

    for (const char* marker : markers)
    {
        const size_t markerLength = std::strlen(marker);
        size_t searchFrom = 0;
        size_t position = 0;

        while (findBytes(data, reinterpret_cast<const uint8_t*>(marker), markerLength, searchFrom,
                         position))
        {
            const size_t windowStart = position + markerLength;
            const size_t windowEnd = juce::jmin(data.size(), windowStart + 256);

            for (size_t offset = windowStart; offset + 4 <= windowEnd; ++offset)
            {
                const double secondsPerBeat = beFloat(data.data() + offset);

                if (secondsPerBeat <= 0.2 || secondsPerBeat >= 1.5)
                    continue;

                const double bpm = 60.0 / secondsPerBeat;

                if (bpm < 20.0 || bpm > 300.0)
                    continue;

                if (std::abs(bpm - std::round(bpm)) < 1.0e-3)
                    return std::round(bpm);

                if (firstPlausible <= 0.0)
                    firstPlausible = bpm;
            }

            searchFrom = position + markerLength;
        }
    }

    return firstPlausible > 0.0 ? firstPlausible : 120.0;
}

bool importCubase(Project& project, const juce::File& file, const juce::MemoryBlock& data,
                  juce::String& error)
{
    const auto* bytes = static_cast<const uint8_t*>(data.getData());
    const size_t size = data.getSize();

    if (size < 16 || std::memcmp(bytes, "RIFF", 4) != 0 || std::memcmp(bytes + 8, "NUND", 4) != 0)
    {
        error = "This is not a valid Cubase project file.";
        return false;
    }

    const std::vector<uint8_t> raw(bytes, bytes + size);
    resetProjectForImport(project, file, "Cubase project");
    const double bpm = clampBpm(detectCprBpm(raw));
    project.bpm.store(bpm);

    struct CprClip
    {
        uint32_t id = 0;
        juce::String name;
        juce::String file;
        size_t offset = 0;
    };

    auto findAudioPathIn = [&](size_t begin, size_t limit) -> juce::String
    {
        for (size_t i = begin; i + 4 <= limit; ++i)
        {
            if (bytes[i] != 0x00 || bytes[i + 1] != 0xef || bytes[i + 2] != 0xbb
                || bytes[i + 3] != 0xbf)
                continue;

            juce::String candidate;

            if (!cprBomStringBefore(bytes, size, i, candidate, 100))
                continue;

            const auto lower = candidate.toLowerCase();
            if (lower.endsWith(".wav") || lower.endsWith(".aif") || lower.endsWith(".aiff")
                || lower.endsWith(".flac") || lower.endsWith(".mp3") || lower.endsWith(".ogg"))
                return candidate;
        }

        return {};
    };

    std::vector<CprClip> poolClips;
    const uint8_t clipMagic[] = { 0x80, 0x00, 0x06, 0x36 };
    size_t clipPos = 0;

    while (findBytes(raw, clipMagic, sizeof(clipMagic), clipPos, clipPos))
    {
        const size_t c = clipPos;

        if (!inRange(size, c + 12, 0))
            break;

        const uint32_t clipId = be32(bytes + c + 4);
        const uint32_t nameLength = be32(bytes + c + 8);

        if (nameLength < 5 || nameLength > 80 || !inRange(size, c + 12, nameLength))
        {
            clipPos = c + 4;
            continue;
        }

        const uint8_t* rawName = bytes + c + 12;
        if (rawName[nameLength - 4] != 0xef || rawName[nameLength - 3] != 0xbb
            || rawName[nameLength - 2] != 0xbf)
        {
            clipPos = c + 4;
            continue;
        }

        CprClip clip;
        clip.id = clipId;
        clip.name = utf8(rawName, nameLength - 4);
        clip.offset = c;

        const size_t segmentEnd = juce::jmin(size, c + 12 + nameLength + 60000);
        clip.file = findAudioPathIn(c + 12 + nameLength, segmentEnd);
        poolClips.push_back(std::move(clip));
        clipPos = c + 12 + nameLength;
    }

    // The first pool clip can be serialized inline as PAudioClip.
    {
        const uint8_t inlineClipMagic[] = { 'P', 'A', 'u', 'd', 'i', 'o', 'C', 'l', 'i',
                                            'p', 0,   0,   4 };
        size_t inlinePos = 0;

        if (findBytes(raw, inlineClipMagic, sizeof(inlineClipMagic), 0, inlinePos))
        {
            const size_t p = inlinePos + sizeof(inlineClipMagic) + 4;

            if (inRange(size, p, 4))
            {
                const uint32_t nameLength = be32(bytes + p);

                if (nameLength >= 5 && nameLength <= 80 && inRange(size, p + 4, nameLength))
                {
                    const uint8_t* rawName = bytes + p + 4;

                    if (rawName[nameLength - 4] == 0xef && rawName[nameLength - 3] == 0xbb
                        && rawName[nameLength - 2] == 0xbf)
                    {
                        CprClip clip;
                        clip.offset = inlinePos;
                        clip.name = utf8(rawName, nameLength - 4);
                        clip.file = findAudioPathIn(p, juce::jmin(size, p + 60000));
                        poolClips.push_back(std::move(clip));
                    }
                }
            }
        }
    }

    struct CprTrack
    {
        size_t offset = 0;
        juce::String name;
    };

    std::vector<CprTrack> trackNodes;
    const uint8_t trackMagic[] = { 0x00, 0x00, 0x02, 0x0b, 0x00, 0x00, 0x02, 0xf0 };
    size_t trackSearch = 0;
    size_t trackPosition = 0;

    while (findBytes(raw, trackMagic, sizeof(trackMagic), trackSearch, trackPosition))
    {
        trackSearch = trackPosition + 1;

        if (trackPosition < 11)
            continue;

        const size_t zerosStart = trackPosition - 4;

        if (bytes[zerosStart] != 0 || bytes[zerosStart + 1] != 0 || bytes[zerosStart + 2] != 0
            || bytes[zerosStart + 3] != 0)
            continue;

        if (bytes[zerosStart - 3] != 0xef || bytes[zerosStart - 2] != 0xbb
            || bytes[zerosStart - 1] != 0xbf)
            continue;

        juce::String name;
        cprBomStringBefore(bytes, size, zerosStart - 4, name, 100);
        trackNodes.push_back({ trackPosition, name.trim() });
    }

    if (trackNodes.empty())
    {
        error = "No readable tracks were found in this Cubase project.";
        return false;
    }

    uint8_t classRef[4] = { 0x80, 0x00, 0x00, 0x00 };
    bool hasClassRef = false;
    std::map<uint32_t, int> refCounts;

    for (size_t i = 0; i + 34 <= size; ++i)
    {
        if (bytes[i] != 0x80 || bytes[i + 1] > 0x0f || bytes[i + 8] != 0 || bytes[i + 9] != 0)
            continue;

        const double pos = beDouble(bytes + i + 10);
        const double len = beDouble(bytes + i + 18);
        const double src = beDouble(bytes + i + 26);

        if (pos >= 0.0 && pos < 1.0e8 && std::fabs(pos - std::round(pos)) < 1.0e-9
            && len >= 0.0 && len < 5.0e8 && src >= 0.0 && src < 5.0e8)
        {
            const uint32_t ref = be32(bytes + i);
            ++refCounts[ref];
        }
    }

    int bestCount = 0;

    for (const auto& entry : refCounts)
    {
        if (entry.second > bestCount)
        {
            bestCount = entry.second;
            const uint32_t ref = entry.first;
            classRef[0] = static_cast<uint8_t>((ref >> 24) & 0xff);
            classRef[1] = static_cast<uint8_t>((ref >> 16) & 0xff);
            classRef[2] = static_cast<uint8_t>((ref >> 8) & 0xff);
            classRef[3] = static_cast<uint8_t>(ref & 0xff);
            hasClassRef = true;
        }
    }

    for (size_t trackIndex = 0; trackIndex < trackNodes.size(); ++trackIndex)
    {
        if (static_cast<int>(project.tracks.size()) >= maxTracks)
            break;

        const size_t start = trackNodes[trackIndex].offset;
        const size_t end = trackIndex + 1 < trackNodes.size() ? trackNodes[trackIndex + 1].offset
                                                               : size;
        auto* track = addImportedTrack(project,
                                       trackNodes[trackIndex].name.isNotEmpty()
                                           ? trackNodes[trackIndex].name
                                           : ("Track " + juce::String(trackIndex + 1)),
                                       "Cubase",
                                       paletteColour(static_cast<int>(project.tracks.size())));

        if (track == nullptr)
            break;

        std::vector<size_t> eventPositions;

        if (hasClassRef)
        {
            size_t eventSearch = start;

            while (eventSearch + 34 <= end
                   && findBytes(raw, classRef, 4, eventSearch, eventSearch))
            {
                if (eventSearch + 34 > end || eventSearch >= end)
                    break;

                if (bytes[eventSearch + 8] == 0 && bytes[eventSearch + 9] == 0)
                {
                    const double pos = beDouble(bytes + eventSearch + 10);
                    const double len = beDouble(bytes + eventSearch + 18);
                    const double src = beDouble(bytes + eventSearch + 26);

                    if (pos >= 0.0 && pos < 1.0e8 && std::fabs(pos - std::round(pos)) < 1.0e-9
                        && len >= 0.0 && len < 5.0e8 && src >= 0.0 && src < 5.0e8)
                        eventPositions.push_back(eventSearch);
                }

                eventSearch += 4;
            }
        }

        // The first audio event in a track can carry an inline MAudioEvent definition.
        {
            const uint8_t inlineEventDef[] = { 0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x0c,
                                               'M',  'A',  'u',  'd',  'i',  'o',  'E',  'v',
                                               'e',  'n',  't',  0x00, 0x00, 0x05 };
            size_t found = start;

            while (findBytes(raw, inlineEventDef, sizeof(inlineEventDef), found, found))
            {
                found += sizeof(inlineEventDef);

                if (found > end)
                    break;

                const size_t c = found - 4;

                if (c + 34 <= end && bytes[c + 8] == 0 && bytes[c + 9] == 0)
                {
                    const double pos = beDouble(bytes + c + 10);
                    const double len = beDouble(bytes + c + 18);
                    const double src = beDouble(bytes + c + 26);

                    if (pos >= 0.0 && pos < 1.0e8 && std::fabs(pos - std::round(pos)) < 1.0e-9
                        && len >= 0.0 && len < 5.0e8 && src >= 0.0 && src < 5.0e8)
                        eventPositions.push_back(c);
                }
            }
        }

        std::sort(eventPositions.begin(), eventPositions.end());
        eventPositions.erase(std::unique(eventPositions.begin(), eventPositions.end()),
                             eventPositions.end());

        CprClip* previousClip = nullptr;

        for (size_t eventIndex = 0; eventIndex < eventPositions.size(); ++eventIndex)
        {
            const size_t c = eventPositions[eventIndex];
            const size_t limit = eventIndex + 1 < eventPositions.size() ? eventPositions[eventIndex + 1]
                                                                         : end;
            const double posTicks = beDouble(bytes + c + 10);
            const double lenFrames = beDouble(bytes + c + 18);
            juce::String displayName;
            double gain = 1.0;

            for (size_t i = c + 34; i + 4 <= limit; ++i)
            {
                if (bytes[i] != 0x00 || bytes[i + 1] != 0xef || bytes[i + 2] != 0xbb
                    || bytes[i + 3] != 0xbf)
                    continue;

                juce::String candidate;

                if (!cprBomStringBefore(bytes, size, i, candidate, 100) || candidate.contains("\\")
                    || candidate.contains("/"))
                    continue;

                const size_t q = i + 4;

                if (q + 8 > limit)
                    continue;

                const uint32_t u0 = be32(bytes + q);
                const double g = beFloat(bytes + q + 4);

                if (u0 == 0 && g >= 0.0 && g < 16.0)
                {
                    displayName = candidate;
                    gain = g;
                    break;
                }
            }

            CprClip* matched = nullptr;

            for (auto& clip : poolClips)
                if (clip.offset > c && clip.offset < limit)
                {
                    matched = &clip;
                    break;
                }

            if (matched == nullptr && displayName.isNotEmpty())
                for (auto& clip : poolClips)
                    if (clip.name == displayName)
                    {
                        matched = &clip;
                        break;
                    }

            if (matched == nullptr)
                matched = previousClip;

            if (matched != nullptr)
                previousClip = matched;

            Clip clip;
            clip.name = displayName.isNotEmpty() ? displayName
                                                 : (matched != nullptr && matched->name.isNotEmpty()
                                                        ? matched->name
                                                        : "Audio event");
            clip.start = posTicks / 480.0;
            clip.length = juce::jmax(0.01, secondsToBeats(lenFrames / 44100.0, bpm));
            clip.colour = track->colour;
            clip.gain = static_cast<float>(juce::jlimit(0.0, 2.0, gain));

            const auto rawFile = matched != nullptr ? matched->file : juce::String();

            if (rawFile.isNotEmpty())
                attachAudio(clip, resolveProjectPath(file, rawFile));

            track->clips.push_back(std::move(clip));
        }
    }

    appendNote(project,
               "Imported from Cubase (.cpr): tempo, tracks and audio events. MIDI events, markers "
               "and plug-in state are not read by this importer.");
    finalizeProject(project);
    return true;
}

//==============================================================================
// Studio One / Fender Studio Pro .song
//==============================================================================

struct StudioOnePerformanceNote
{
    double start = 0.0;
    double length = 0.0;
    int pitch = 60;
    double velocity = 0.8;
};

struct StudioOneMedia
{
    juce::String filePath;
    juce::String dataPath;
    std::vector<StudioOnePerformanceNote> performance;
};

struct StudioOneLayerMixer
{
    double gain = 1.0;
    double pan = 0.5;
    bool mute = false;
    bool solo = false;
};

bool isStudioOneEventTag(const juce::String& tag)
{
    return tag.endsWith("Event") || tag == "MusicPart" || tag == "AudioPart" || tag == "Part";
}

void collectStudioOneEvents(juce::XmlElement& node, std::vector<juce::XmlElement*>& out)
{
    for (auto* child = node.getFirstChildElement(); child != nullptr;
         child = child->getNextElement())
    {
        const auto tag = child->getTagName();

        if (isStudioOneEventTag(tag))
            out.push_back(child);
        else if (tag == "Events" || tag == "List")
            collectStudioOneEvents(*child, out);
    }
}

void loadStudioOnePerformance(const std::vector<uint8_t>& bytes,
                              std::vector<StudioOnePerformanceNote>& notes)
{
    if (bytes.empty())
        return;

    UbjsonReader reader(bytes.data(), bytes.size());
    UbValue root;

    if (!reader.parse(root))
        return;

    const auto* events = root.find("events");

    if (events == nullptr || events->type != UbValue::Type::array)
        return;

    for (const auto& item : events->arrayValue)
    {
        if (item.type != UbValue::Type::object)
            continue;

        const auto* pitch = item.find("pitch");

        if (pitch == nullptr || pitch->type != UbValue::Type::integer)
            continue;

        StudioOnePerformanceNote note;
        note.start = item.find("start") != nullptr ? item.find("start")->asDouble() : 0.0;
        note.length = item.find("length") != nullptr ? item.find("length")->asDouble() : 1.0;
        note.pitch = static_cast<int>(pitch->intValue);
        note.velocity = item.find("velocity") != nullptr ? item.find("velocity")->asDouble(0.8) : 0.8;
        notes.push_back(note);
    }
}

void readStudioOneMediaPool(juce::XmlElement& poolRoot, std::map<juce::String, StudioOneMedia>& media)
{
    std::vector<juce::XmlElement*> all;
    xmlCollectDescendants(poolRoot, "", all);
    all.insert(all.begin(), &poolRoot);

    for (auto* element : all)
    {
        const auto mediaId = xmlAttr(*element, "mediaID");

        if (mediaId.isEmpty())
            continue;

        StudioOneMedia entry;

        auto* path = xmlByXid(*element, "path");
        if (path == nullptr)
            path = xmlChild(*element, "path");
        if (path != nullptr)
            entry.filePath = xmlAttr(*path, "url");

        auto* dataPath = xmlByXid(*element, "dataPath");
        if (dataPath == nullptr)
            dataPath = xmlChild(*element, "dataPath");
        if (dataPath != nullptr)
            entry.dataPath = xmlAttr(*dataPath, "url");

        media[mediaId] = std::move(entry);
    }
}

bool importStudioOne(Project& project, const juce::File& file, juce::String& error)
{
    juce::ZipFile zip(file);
    const auto songXml = zipEntryText(zip, "Song/song.xml");

    if (songXml.isEmpty())
    {
        error = "This is not a valid Studio One or Fender Studio project file.";
        return false;
    }

    auto songRoot = juce::XmlDocument::parse(songXml);

    if (songRoot == nullptr)
    {
        error = "The Studio One project XML could not be read.";
        return false;
    }

    resetProjectForImport(project, file, "Studio One project");
    auto* root = xmlFirstXid(*songRoot, "Root");
    if (root == nullptr)
        root = songRoot.get();

    double bpm = 120.0;
    int beatsPerBar = 4;

    if (auto* timeContext = xmlByXid(*root, "timeContext"))
    {
        if (auto* tempoMap = xmlByXid(*timeContext, "tempoMap"))
        {
            std::vector<juce::XmlElement*> segments;
            xmlCollectDescendants(*tempoMap, "TempoMapSegment", segments);
            double earliest = std::numeric_limits<double>::max();

            for (auto* segment : segments)
            {
                const double start = xmlDouble(*segment, "start", 0.0);
                const double secondsPerBeat = xmlDouble(*segment, "tempo", 0.0);

                if (start < earliest && secondsPerBeat > 0.0)
                {
                    earliest = start;
                    bpm = 60.0 / secondsPerBeat;
                }
            }
        }

        if (auto* sigMap = xmlByXid(*timeContext, "timeSignatureMap"))
        {
            std::vector<juce::XmlElement*> segments;
            xmlCollectDescendants(*sigMap, "TimeSignatureMapSegment", segments);
            double earliest = std::numeric_limits<double>::max();

            for (auto* segment : segments)
            {
                const double start = xmlDouble(*segment, "start", 0.0);

                if (start < earliest)
                {
                    earliest = start;
                    beatsPerBar = normalizeBeatsPerBar(xmlInt(*segment, "numerator", 4),
                                                      xmlInt(*segment, "denominator", 4));
                }
            }
        }
    }

    project.bpm.store(clampBpm(bpm));
    project.beatsPerBar.store(beatsPerBar);

    std::map<juce::String, StudioOneMedia> media;

    if (const auto poolXml = zipEntryText(zip, "Song/mediapool.xml"); poolXml.isNotEmpty())
        if (auto poolRoot = juce::XmlDocument::parse(poolXml))
            readStudioOneMediaPool(*poolRoot, media);

    for (auto& entry : media)
    {
        if (!entry.second.dataPath.startsWithIgnoreCase("media:///"))
            continue;

        auto relative = juce::URL::removeEscapeChars(entry.second.dataPath.substring(9));
        relative = relative.replaceCharacter('\\', '/');
        std::vector<uint8_t> bytes;

        if (zipEntryData(zip, relative, bytes))
            loadStudioOnePerformance(bytes, entry.second.performance);
    }

    std::map<juce::String, StudioOneLayerMixer> mixer;

    if (const auto mixerXml = zipEntryText(zip, "Devices/audiomixer.xml"); mixerXml.isNotEmpty())
    {
        if (auto mixerRoot = juce::XmlDocument::parse(mixerXml))
        {
            std::vector<juce::XmlElement*> allMixer;
            xmlCollectDescendants(*mixerRoot, "", allMixer);
            allMixer.insert(allMixer.begin(), mixerRoot.get());

            for (auto* element : allMixer)
            {
                if (!element->getTagName().endsWith("Channel"))
                    continue;

                auto* uniqueId = xmlByXid(*element, "uniqueID");

                if (uniqueId == nullptr)
                    continue;

                const auto uid = xmlAttr(*uniqueId, "uid");

                if (uid.isEmpty())
                    continue;

                StudioOneLayerMixer mix;
                mix.gain = xmlDouble(*element, "gain", 1.0);
                mix.pan = xmlDouble(*element, "pan", 0.5);
                mix.mute = xmlBool(*element, "mute");
                mix.solo = xmlBool(*element, "solo");
                mixer[uid] = mix;
            }
        }
    }

    if (const auto metainfoXml = zipEntryText(zip, "metainfo.xml"); metainfoXml.isNotEmpty())
    {
        if (auto metainfo = juce::XmlDocument::parse(metainfoXml))
        {
            std::vector<juce::XmlElement*> attributes;
            xmlCollectDescendants(*metainfo, "Attribute", attributes);

            for (auto* attribute : attributes)
            {
                const auto id = xmlAttr(*attribute, "id");
                const auto value = xmlAttr(*attribute, "value");

                if (id == "Document:Title")
                {
                    if (value.isNotEmpty())
                        project.name = value;
                }
                else if (id == "Media:Artist")
                    project.metadata.artist = value;
                else if (id == "Media:Album" || id == "Document:Album")
                    project.metadata.album = value;
                else if (id == "Media:Genre" || id == "Document:Genre")
                    project.metadata.genre = value;
                else if (id == "Media:Year" || id == "Document:Year")
                    project.metadata.year = value;
                else if (id == "Media:Copyright" || id == "Document:Copyright")
                    project.metadata.copyright = value;
                else if (id == "Media:KeySignature" && value != "-")
                    project.metadata.musicalKey = value;
            }
        }
    }

    const auto notesText = zipEntryText(zip, "notes.txt");

    if (notesText.isNotEmpty())
        project.metadata.notes = notesText.trim();

    auto* tracksNode = xmlByXid(*root, "Tracks");

    if (tracksNode == nullptr)
    {
        error = "The Studio One project has no track list.";
        return false;
    }

    for (auto* trackNode = tracksNode->getFirstChildElement(); trackNode != nullptr;
         trackNode = trackNode->getNextElement())
    {
        const auto tag = trackNode->getTagName();
        std::vector<juce::XmlElement*> events;

        if (tag == "MarkerTrack")
        {
            collectStudioOneEvents(*trackNode, events);

            for (auto* event : events)
            {
                const auto name = xmlAttr(*event, "name");

                if (name.isNotEmpty())
                    project.markers.push_back({ name, xmlDouble(*event, "start", 0.0) });
            }

            continue;
        }

        if (tag == "ArrangerTrack")
            continue;

        if (static_cast<int>(project.tracks.size()) >= maxTracks)
            continue;

        const int trackIndex = static_cast<int>(project.tracks.size());
        auto colour = parseColour(xmlAttr(*trackNode, "color"), paletteColour(trackIndex));
        const auto mediaType = xmlAttr(*trackNode, "mediaType");
        auto* track = addImportedTrack(project, xmlAttr(*trackNode, "name"),
                                       mediaType.isNotEmpty() ? mediaType : "Audio", colour);

        if (track == nullptr)
            continue;

        if (auto* channelId = xmlByXid(*trackNode, "channelID"))
        {
            const auto it = mixer.find(xmlAttr(*channelId, "uid"));

            if (it != mixer.end())
            {
                track->gain.store(static_cast<float>(juce::jlimit(0.0, 2.0, it->second.gain)));
                track->pan.store(static_cast<float>(juce::jlimit(-1.0, 1.0,
                                                                 (it->second.pan - 0.5) * 2.0)));
                track->mute.store(it->second.mute);
                track->solo.store(it->second.solo);
            }
        }

        if (auto* layers = xmlByXid(*trackNode, "Layers"))
        {
            const int activeLayer = xmlInt(*trackNode, "activeLayer", 0);
            juce::XmlElement* chosen = nullptr;

            for (auto* layer = layers->getFirstChildElement(); layer != nullptr;
                 layer = layer->getNextElement())
            {
                if (chosen == nullptr)
                    chosen = layer;

                if (xmlInt(*layer, "id", -1) == activeLayer)
                {
                    chosen = layer;
                    break;
                }
            }

            if (chosen != nullptr)
                if (auto* eventList = xmlByXid(*chosen, "Events"))
                    collectStudioOneEvents(*eventList, events);
        }
        else
        {
            collectStudioOneEvents(*trackNode, events);

            for (auto* child = trackNode->getFirstChildElement(); child != nullptr;
                 child = child->getNextElement())
                if (child->getTagName() == "List")
                    collectStudioOneEvents(*child, events);
        }

        for (auto* event : events)
        {
            const double clipStart = xmlDouble(*event, "start", 0.0);
            const double clipLength = xmlDouble(*event, "length", 0.0);

            if (clipLength <= 0.0)
                continue;

            const auto clipId = xmlAttr(*event, "clipID");
            const auto clipName = xmlAttr(*event, "name");
            const auto eventClipColour =
                parseColour(xmlAttr(*event, "color"), colour);
            StudioOneMedia* clipMedia = nullptr;

            if (clipId.isNotEmpty())
            {
                const auto it = media.find(clipId);

                if (it != media.end())
                    clipMedia = &it->second;
            }

            bool madeClip = false;

            if (clipMedia != nullptr && !clipMedia->performance.empty())
            {
                const double offset = xmlDouble(*event, "offset", 0.0);
                Clip clip;
                clip.name = clipName.isNotEmpty() ? clipName : "Music part";
                clip.start = clipStart;
                clip.length = clipLength;
                clip.colour = eventClipColour;

                for (const auto& perf : clipMedia->performance)
                {
                    if (perf.start < offset - 1.0e-6 || perf.start >= offset + clipLength - 1.0e-6)
                        continue;

                    const double velocity =
                        perf.velocity > 1.5 ? perf.velocity / 127.0 : perf.velocity;
                    clip.notes.push_back({ juce::jlimit(0, 127, perf.pitch),
                                           perf.start - offset,
                                           juce::jmax(0.01, perf.length), clampUnit(velocity) });
                }

                if (!clip.notes.empty())
                {
                    ensureClipLength(clip);
                    track->clips.push_back(std::move(clip));
                    madeClip = true;
                }
            }

            if (!madeClip && clipMedia != nullptr && clipMedia->filePath.isNotEmpty())
            {
                Clip clip;
                auto audioFile = decodeFileUrl(clipMedia->filePath);

                if (!audioFile.existsAsFile())
                    audioFile = resolveProjectPath(file, clipMedia->filePath);

                if (!audioFile.existsAsFile())
                {
                    auto relative = clipMedia->filePath;

                    if (relative.startsWithIgnoreCase("media:///"))
                        relative = relative.substring(9);

                    relative = juce::URL::removeEscapeChars(relative).replaceCharacter('\\', '/');
                    while (relative.startsWithChar('/'))
                        relative = relative.substring(1);

                    std::vector<uint8_t> embedded;
                    if (relative.isNotEmpty() && zipEntryData(zip, relative, embedded))
                        audioFile = extractZipEntry(zip, relative, file);
                }

                clip.name = clipName.isNotEmpty() ? clipName : audioFile.getFileName();
                clip.start = clipStart;
                clip.length = clipLength;
                clip.colour = eventClipColour;
                attachAudio(clip, audioFile);
                track->clips.push_back(std::move(clip));
                madeClip = true;
            }

            if (!madeClip)
            {
                std::vector<juce::XmlElement*> noteElements;
                std::vector<juce::XmlElement*> all;
                xmlCollectDescendants(*event, "", all);

                for (auto* node : all)
                    if (node->getTagName().contains("Note"))
                        noteElements.push_back(node);

                if (!noteElements.empty())
                {
                    Clip clip;
                    clip.name = clipName.isNotEmpty() ? clipName : "MIDI part";
                    clip.start = clipStart;
                    clip.length = clipLength;
                    clip.colour = eventClipColour;

                    for (auto* noteNode : noteElements)
                    {
                        const double noteStart = xmlDouble(*noteNode, "start", 0.0);
                        const double noteLength = xmlDouble(*noteNode, "length", 0.25);
                        const int pitch = xmlInt(*noteNode, "pitch", -1);
                        double velocity = xmlDouble(*noteNode, "velocity", 0.8);

                        if (pitch < 0 || pitch > 127)
                            continue;

                        if (velocity > 1.5)
                            velocity /= 127.0;

                        clip.notes.push_back({ pitch, noteStart, juce::jmax(0.01, noteLength),
                                               clampUnit(velocity) });
                    }

                    if (!clip.notes.empty())
                    {
                        ensureClipLength(clip);
                        track->clips.push_back(std::move(clip));
                    }
                }
            }
        }
    }

    finalizeProject(project);
    return true;
}

//==============================================================================
// DAWproject .dawproject
//==============================================================================

juce::String resolveDawprojectAudio(juce::ZipFile& zip, const juce::String& rawPath,
                                    const juce::File& projectFile)
{
    auto path = rawPath.trim().replaceCharacter('\\', '/');

    if (path.isEmpty())
        return {};

    std::vector<uint8_t> embedded;

    if (zipEntryData(zip, path, embedded))
    {
        const auto extracted = extractZipEntry(zip, path, projectFile);
        return extracted == juce::File() ? juce::String() : extracted.getFullPathName();
    }

    const auto resolved = resolveProjectPath(projectFile, path);
    return resolved.getFullPathName();
}

double dawTimeToBeats(double value, const juce::String& unit, double bpm)
{
    return unit.equalsIgnoreCase("seconds") ? secondsToBeats(value, bpm) : value;
}

bool importDawproject(Project& project, const juce::File& file, juce::String& error)
{
    juce::ZipFile zip(file);
    const auto projectXml = zipEntryText(zip, "project.xml");

    if (projectXml.isEmpty())
    {
        error = "This is not a valid DAWproject file: project.xml is missing.";
        return false;
    }

    auto projectRoot = juce::XmlDocument::parse(projectXml);

    if (projectRoot == nullptr || projectRoot->getTagName() != "Project")
    {
        error = "The DAWproject project.xml file could not be read.";
        return false;
    }

    resetProjectForImport(project, file, "DAWproject");
    double bpm = 120.0;
    int beatsPerBar = 4;

    if (auto* transport = xmlChild(*projectRoot, "Transport"))
    {
        if (auto* tempo = xmlChild(*transport, "Tempo"))
            bpm = xmlDouble(*tempo, "value", 120.0);

        if (auto* sig = xmlChild(*transport, "TimeSignature"))
            beatsPerBar = normalizeBeatsPerBar(xmlInt(*sig, "numerator", 4),
                                              xmlInt(*sig, "denominator", 4));
    }

    bpm = clampBpm(bpm);
    project.bpm.store(bpm);
    project.beatsPerBar.store(beatsPerBar);

    auto* structure = xmlChild(*projectRoot, "Structure");

    if (structure == nullptr)
    {
        error = "The DAWproject file has no track structure.";
        return false;
    }

    std::map<juce::String, Track*> trackById;
    std::vector<juce::XmlElement*> trackNodes;
    xmlCollectDescendants(*structure, "Track", trackNodes);

    for (auto* trackNode : trackNodes)
    {
        auto* channel = xmlChild(*trackNode, "Channel");
        const auto role = channel != nullptr ? xmlAttr(*channel, "role") : juce::String();

        if (role == "master" || static_cast<int>(project.tracks.size()) >= maxTracks)
            continue;

        const auto contentType = xmlAttr(*trackNode, "contentType");

        if (contentType.trim() == "markers")
            continue;

        const int index = static_cast<int>(project.tracks.size());
        auto colour = parseColour(xmlAttr(*trackNode, "color"), paletteColour(index));
        auto* track = addImportedTrack(project, xmlAttr(*trackNode, "name"),
                                       contentType.contains("notes") ? "Instrument" : "Audio",
                                       colour);

        if (track == nullptr)
            continue;

        if (channel != nullptr)
        {
            if (auto* volume = xmlChild(*channel, "Volume"))
            {
                double gain = xmlDouble(*volume, "value", 0.8);
                const auto unit = xmlAttr(*volume, "unit").toLowerCase();

                if (unit == "decibel")
                    gain = std::pow(10.0, gain / 20.0);
                else if (unit == "percent")
                    gain /= 100.0;

                track->gain.store(static_cast<float>(juce::jlimit(0.0, 2.0, gain)));
            }

            if (auto* pan = xmlChild(*channel, "Pan"))
            {
                double value = xmlDouble(*pan, "value", 0.5);
                const auto unit = xmlAttr(*pan, "unit").toLowerCase();

                if (unit == "normalized" || (value >= 0.0 && value <= 1.0))
                    value = (value - 0.5) * 2.0;
                else if (unit == "percent")
                    value = (value / 100.0 - 0.5) * 2.0;

                track->pan.store(static_cast<float>(juce::jlimit(-1.0, 1.0, value)));
            }

            if (auto* mute = xmlChild(*channel, "Mute"))
                track->mute.store(xmlBool(*mute, "value"));

            track->solo.store(xmlBool(*channel, "solo"));
        }

        std::vector<juce::XmlElement*> devices;
        xmlCollectDescendants(*trackNode, "Device", devices);
        for (const auto& tag : { "Vst2Plugin", "Vst3Plugin", "ClapPlugin", "AuPlugin",
                                 "BuiltinDevice" })
            xmlCollectDescendants(*trackNode, tag, devices);

        for (auto* device : devices)
        {
            const auto name = xmlAttr(*device, "deviceName");
            const auto roleText = xmlAttr(*device, "deviceRole");

            if (name.isNotEmpty() && (roleText == "instrument" || track->instrument == "Instrument"))
            {
                track->instrument = name;
                break;
            }
        }

        const auto id = xmlAttr(*trackNode, "id");

        if (id.isNotEmpty())
            trackById[id] = track;
    }

    double maxEndBeat = 0.0;

    auto addDawClip = [&](juce::XmlElement& clipElement, Track& track,
                          const juce::String& timelineUnit)
    {
        const auto clipTimeUnit = xmlAttr(clipElement, "timeUnit").isNotEmpty()
                                      ? xmlAttr(clipElement, "timeUnit")
                                      : timelineUnit;
        const double clipStart =
            dawTimeToBeats(xmlDouble(clipElement, "time", 0.0), clipTimeUnit, bpm);
        double clipLength =
            dawTimeToBeats(xmlDouble(clipElement, "duration", 0.0), clipTimeUnit, bpm);

        if (clipLength <= 0.0)
            clipLength = 0.25;

        if (auto* notesList = xmlChild(clipElement, "Notes"))
        {
            const auto notesUnit = xmlAttr(*notesList, "timeUnit").isNotEmpty()
                                       ? xmlAttr(*notesList, "timeUnit")
                                       : (xmlAttr(clipElement, "contentTimeUnit").isNotEmpty()
                                              ? xmlAttr(clipElement, "contentTimeUnit")
                                              : clipTimeUnit);
            const auto contentUnit = notesUnit;
            const double playStart =
                dawTimeToBeats(xmlDouble(clipElement, "playStart", 0.0), contentUnit, bpm);
            Clip clip;
            clip.name = xmlAttr(clipElement, "name");
            if (clip.name.isEmpty())
                clip.name = "Clip";
            clip.start = clipStart;
            clip.length = clipLength;
            clip.colour = parseColour(xmlAttr(clipElement, "color"), track.colour);
            clip.fadeIn = dawTimeToBeats(xmlDouble(clipElement, "fadeInTime", 0.0),
                                         xmlAttr(clipElement, "fadeTimeUnit").isNotEmpty()
                                             ? xmlAttr(clipElement, "fadeTimeUnit")
                                             : clipTimeUnit,
                                         bpm);
            clip.fadeOut = dawTimeToBeats(xmlDouble(clipElement, "fadeOutTime", 0.0),
                                          xmlAttr(clipElement, "fadeTimeUnit").isNotEmpty()
                                              ? xmlAttr(clipElement, "fadeTimeUnit")
                                              : clipTimeUnit,
                                          bpm);

            for (auto* note = xmlChild(*notesList, "Note"); note != nullptr;
                 note = note->getNextElement())
            {
                if (note->getTagName() != "Note")
                    continue;

                const double noteTime =
                    dawTimeToBeats(xmlDouble(*note, "time", 0.0), contentUnit, bpm);
                const double noteLength =
                    juce::jmax(0.01, dawTimeToBeats(xmlDouble(*note, "duration", 0.25),
                                                    contentUnit, bpm));
                const int key = xmlInt(*note, "key", -1);
                double velocity = xmlDouble(*note, "vel", 0.8);

                if (key < 0 || key > 127)
                    continue;

                if (velocity > 1.5)
                    velocity /= 127.0;

                clip.notes.push_back({ key, juce::jmax(0.0, noteTime - playStart), noteLength,
                                       clampUnit(velocity) });
            }

            if (!clip.notes.empty())
            {
                for (const auto& note : clip.notes)
                    maxEndBeat = juce::jmax(maxEndBeat, clip.start + note.start + note.length);

                ensureClipLength(clip);
                maxEndBeat = juce::jmax(maxEndBeat, clip.start + clip.length);
                track.clips.push_back(std::move(clip));
            }

            return;
        }

        std::vector<juce::XmlElement*> audioElements;
        xmlCollectDescendants(clipElement, "Audio", audioElements);

        if (!audioElements.empty())
        {
            juce::String filePath;
            juce::XmlElement* audioElement = audioElements.front();

            for (auto* audio : audioElements)
            {
                std::vector<juce::XmlElement*> fileNodes;
                xmlCollectDescendants(*audio, "File", fileNodes);

                if (!fileNodes.empty())
                {
                    filePath = xmlAttr(*fileNodes.front(), "path");
                    audioElement = audio;
                    break;
                }
            }

            if (filePath.isNotEmpty())
            {
                Clip clip;
                clip.name = xmlAttr(clipElement, "name");
                if (clip.name.isEmpty())
                    clip.name = juce::File(filePath).getFileName();
                clip.start = clipStart;
                clip.length = clipLength;
                clip.colour = parseColour(xmlAttr(clipElement, "color"), track.colour);
                const auto fadeUnit = xmlAttr(clipElement, "fadeTimeUnit").isNotEmpty()
                                          ? xmlAttr(clipElement, "fadeTimeUnit")
                                          : clipTimeUnit;
                clip.fadeIn = dawTimeToBeats(xmlDouble(clipElement, "fadeInTime", 0.0), fadeUnit,
                                             bpm);
                clip.fadeOut = dawTimeToBeats(xmlDouble(clipElement, "fadeOutTime", 0.0),
                                              fadeUnit, bpm);
                const auto audioStart =
                    dawTimeToBeats(xmlDouble(clipElement, "playStart", 0.0),
                                   xmlAttr(*audioElement, "timeUnit").isNotEmpty()
                                       ? xmlAttr(*audioElement, "timeUnit")
                                       : clipTimeUnit,
                                   bpm);
                clip.snapOffset = juce::jmax(0.0, audioStart);

                const auto resolved = resolveDawprojectAudio(zip, filePath, file);
                if (resolved.isNotEmpty())
                    attachAudio(clip, juce::File(resolved));

                maxEndBeat = juce::jmax(maxEndBeat, clip.start + clip.length);
                track.clips.push_back(std::move(clip));
            }
        }
    };

    auto* arrangement = xmlChild(*projectRoot, "Arrangement");

    if (arrangement != nullptr)
    {
        auto* topLanes = xmlChild(*arrangement, "Lanes");
        auto defaultUnit = xmlAttr(*arrangement, "timeUnit");

        if (defaultUnit.isEmpty() && topLanes != nullptr)
            defaultUnit = xmlAttr(*topLanes, "timeUnit");

        if (defaultUnit.isEmpty())
            defaultUnit = "beats";

        auto* markersNode = xmlChild(*arrangement, "Markers");
        if (markersNode == nullptr)
            markersNode = xmlChild(*arrangement, "markers");

        if (markersNode != nullptr)
        {
            const auto markerUnit = xmlAttr(*markersNode, "timeUnit").isNotEmpty()
                                        ? xmlAttr(*markersNode, "timeUnit")
                                        : defaultUnit;
            for (auto* marker = markersNode->getFirstChildElement(); marker != nullptr;
                 marker = marker->getNextElement())
            {
                if (marker->getTagName() != "Marker")
                    continue;

                const auto name = xmlAttr(*marker, "name");
                const double beat =
                    dawTimeToBeats(xmlDouble(*marker, "time", 0.0), markerUnit, bpm);
                project.markers.push_back({ name.isNotEmpty() ? name : "Marker", beat });
            }
        }

        std::function<void(juce::XmlElement&, const juce::String&, const juce::String&)> walkLanes;

        auto processClips = [&](juce::XmlElement& clipsElement, Track& track,
                                const juce::String& unit)
        {
            for (auto* clip = clipsElement.getFirstChildElement(); clip != nullptr;
                 clip = clip->getNextElement())
                if (clip->getTagName() == "Clip")
                    addDawClip(*clip, track, unit);
        };

        walkLanes = [&](juce::XmlElement& node, const juce::String& inheritedTrackId,
                        const juce::String& inheritedUnit)
        {
            auto unit = xmlAttr(node, "timeUnit").isNotEmpty() ? xmlAttr(node, "timeUnit")
                                                               : inheritedUnit;
            auto trackId = xmlAttr(node, "track").isNotEmpty() ? xmlAttr(node, "track")
                                                               : inheritedTrackId;

            if (node.getTagName() == "Markers" || node.getTagName() == "markers")
            {
                const auto markerUnit = unit.isNotEmpty() ? unit : juce::String("beats");
                for (auto* marker = node.getFirstChildElement(); marker != nullptr;
                     marker = marker->getNextElement())
                {
                    if (marker->getTagName() != "Marker")
                        continue;

                    const auto name = xmlAttr(*marker, "name");
                    const double beat =
                        dawTimeToBeats(xmlDouble(*marker, "time", 0.0), markerUnit, bpm);
                    project.markers.push_back({ name.isNotEmpty() ? name : "Marker", beat });
                }
                return;
            }

            if (node.getTagName() == "Clips" || node.getTagName() == "ClipSlot")
            {
                const auto it = trackById.find(trackId);

                if (it != trackById.end())
                {
                    if (node.getTagName() == "Clips")
                        processClips(node, *it->second, unit.isNotEmpty() ? unit : "beats");
                    else if (auto* clip = xmlChild(node, "Clip"))
                        addDawClip(*clip, *it->second, unit.isNotEmpty() ? unit : "beats");
                }
                return;
            }

            if (node.getTagName() == "Clip")
            {
                const auto it = trackById.find(trackId);

                if (it != trackById.end())
                    addDawClip(node, *it->second, unit.isNotEmpty() ? unit : "beats");
                return;
            }

            for (auto* child = node.getFirstChildElement(); child != nullptr;
                 child = child->getNextElement())
                walkLanes(*child, trackId, unit);
        };

        if (topLanes != nullptr)
        {
            auto topUnit = xmlAttr(*topLanes, "timeUnit");
            if (topUnit.isEmpty())
                topUnit = defaultUnit;

            for (auto* child = topLanes->getFirstChildElement(); child != nullptr;
                 child = child->getNextElement())
                walkLanes(*child, {}, topUnit);
        }
        else
        {
            for (auto* child = arrangement->getFirstChildElement(); child != nullptr;
                 child = child->getNextElement())
            {
                if (child->getTagName().equalsIgnoreCase("Markers"))
                    continue;

                walkLanes(*child, {}, defaultUnit);
            }
        }
    }

    if (const auto metadataXml = zipEntryText(zip, "metadata.xml"); metadataXml.isNotEmpty())
    {
        if (auto metadata = juce::XmlDocument::parse(metadataXml))
        {
            const auto textOf = [&](const char* tag) -> juce::String
            {
                if (auto* element = xmlChild(*metadata, tag))
                    return element->getAllSubText().trim();
                return {};
            };

            const auto title = textOf("Title");
            const auto artist = textOf("Artist");
            const auto album = textOf("Album");
            const auto year = textOf("Year");
            const auto genre = textOf("Genre");
            const auto copyrightText = textOf("Copyright");
            const auto comment = textOf("Comment");

            if (title.isNotEmpty())
                project.name = title;
            project.metadata.artist = artist;
            project.metadata.album = album;
            project.metadata.year = year;
            project.metadata.genre = genre;
            project.metadata.copyright = copyrightText;
            if (comment.isNotEmpty())
                appendNote(project, comment);
        }
    }

    finalizeProject(project, maxEndBeat);
    return true;
}

//==============================================================================
// Cakewalk WRK (legacy Cakewalk/Sonar format)
//==============================================================================

struct WrkTrack
{
    juce::String name;
    bool muted = false;
    std::vector<Note> notes;
};

void parseWrkNoteArray(const uint8_t* payload, size_t payloadSize, size_t& position, int trackNo,
                       std::map<int, WrkTrack>& tracks, double division,
                       std::vector<std::pair<int, Note>>& output, int maxEvents)
{
    auto addNote = [&](int targetTrack, uint32_t time, uint8_t data1, uint8_t data2, uint16_t dur)
    {
        (void) time;
        Note note;
        note.pitch = juce::jlimit(0, 127, static_cast<int>(data1));
        note.velocity = clampUnit(data2 / 127.0);
        note.start = 0.0;
        note.length = juce::jmax(0.05, static_cast<double>(dur) / juce::jmax(1.0, division));
        output.push_back({ targetTrack, note });
        tracks[targetTrack];
    };

    for (int event = 0; event < maxEvents && position < payloadSize; ++event)
    {
        if (!inRange(payloadSize, position, 4))
            break;

        const uint32_t time = le24(payload + position);
        const uint8_t status = payload[position + 3];
        position += 4;

        if (status >= 0x90)
        {
            const int type = status & 0xf0;

            if (position >= payloadSize)
                break;

            const uint8_t data1 = payload[position++];

            if (type == 0x90 || type == 0xa0 || type == 0xb0 || type == 0xe0)
            {
                if (position >= payloadSize)
                    break;

                const uint8_t data2 = payload[position++];
                uint16_t duration = 0;

                if (type == 0x90)
                {
                    if (!inRange(payloadSize, position, 2))
                        break;

                    duration = le16(payload + position);
                    position += 2;
                    addNote(trackNo, time, data1, data2, duration);
                }
            }
        }
        else if (status == 5)
        {
            if (!inRange(payloadSize, position, 6))
                break;

            position += 2;
            const uint32_t length = le32(payload + position);
            position += 4;

            if (!inRange(payloadSize, position, length))
                break;

            position += length;
        }
        else if (status == 6)
        {
            if (!inRange(payloadSize, position, 8))
                break;

            position += 8;
        }
        else if (status == 7)
        {
            if (!inRange(payloadSize, position, 4))
                break;

            const uint32_t length = le32(payload + position);
            position += 4;

            if (!inRange(payloadSize, position, length + 13))
                break;

            position += length + 13;
        }
        else if (status == 8)
        {
            if (!inRange(payloadSize, position, 2))
                break;

            const uint16_t length = le16(payload + position);
            position += 2;

            if (!inRange(payloadSize, position, length))
                break;

            position += length;
        }
        else
        {
            if (!inRange(payloadSize, position, 4))
                break;

            const uint32_t length = le32(payload + position);
            position += 4;

            if (!inRange(payloadSize, position, length))
                break;

            position += length;
        }
    }
}

bool importCakewalkWrk(Project& project, const juce::File& file, const juce::MemoryBlock& data,
                       juce::String& error)
{
    const auto* bytes = static_cast<const uint8_t*>(data.getData());
    const size_t size = data.getSize();

    if (size < 12 || std::memcmp(bytes, "CAKEWALK", 8) != 0)
    {
        error = "This is not a valid Cakewalk project file.";
        return false;
    }

    resetProjectForImport(project, file, "Cakewalk project");
    double division = 120.0;
    double bpm = 120.0;
    int beatsPerBar = 4;
    std::map<int, WrkTrack> tracks;
    std::vector<std::pair<int, Note>> parsedNotes;
    std::vector<Marker> markers;

    size_t position = 11;

    while (position < size)
    {
        const uint8_t chunk = bytes[position++];

        if (chunk == 255)
            break;

        if (!inRange(size, position, 4))
            break;

        const uint32_t length = le32(bytes + position);
        position += 4;

        if (!inRange(size, position, length))
            break;

        const uint8_t* payload = bytes + position;
        const size_t payloadSize = length;
        size_t local = 0;

        switch (chunk)
        {
            case 10: // timebase
                if (payloadSize >= 2)
                    division = juce::jmax(1.0, static_cast<double>(le16(payload)));
                break;
            case 3: // global variables
                if (payloadSize >= 13)
                {
                    const uint32_t now = le32(payload);
                    const uint32_t from = le32(payload + 4);
                    const uint32_t thru = le32(payload + 8);
                    (void) now;
                    (void) from;
                    (void) thru;
                }
                break;
            case 4:
            case 15: // tempo map
            {
                const int factor = chunk == 4 ? 100 : 1;

                if (payloadSize >= 2)
                {
                    const uint16_t count = le16(payload);
                    local = 2;

                    if (count > 0 && inRange(payloadSize, local, 18))
                    {
                        const uint16_t rawTempo = le16(payload + local + 8);
                        bpm = clampBpm((rawTempo * factor) / 100.0);
                    }
                }
                break;
            }
            case 5:
            case 23: // meter map
            {
                if (payloadSize >= 2)
                {
                    const uint16_t count = le16(payload);
                    local = 2;

                    if (count > 0 && inRange(payloadSize, local, 8))
                    {
                        const int numerator = payload[local + 6];
                        const int denominatorPower = payload[local + 7];
                        const int denominator = 1 << juce::jlimit(0, 8, denominatorPower);
                        beatsPerBar = normalizeBeatsPerBar(numerator, denominator);
                    }
                }
                break;
            }
            case 8: // comments
                if (payloadSize >= 2)
                {
                    const uint16_t textLength = le16(payload);

                    if (textLength > 0 && inRange(payloadSize, 2, textLength))
                        project.metadata.notes = utf8(payload + 2, textLength).trim();
                }
                break;
            case 36: // new track
            {
                if (payloadSize >= 3)
                {
                    int trackNo = le16(payload);
                    const uint8_t nameLength = payload[2];
                    local = 3;

                    if (!inRange(payloadSize, local, nameLength + 2 + 2 + 2 + 2 + 2 + 7 + 3))
                        break;

                    auto name = cString(payload + local, nameLength);
                    local += nameLength;
                    local += 2 + 2 + 2 + 2 + 1 + 1 + 7;
                    local += 1; // port
                    local += 1; // channel
                    const bool muted = payload[local] != 0;
                    auto& track = tracks[trackNo];
                    if (name.isNotEmpty())
                        track.name = name;
                    track.muted = muted;
                }
                break;
            }
            case 1: // old track prefix
            {
                if (payloadSize >= 3)
                {
                    const int trackNo = le16(payload);
                    local = 2;
                    const uint8_t nameLength1 = payload[local++];
                    juce::String name1;

                    if (inRange(payloadSize, local, nameLength1))
                    {
                        name1 = cString(payload + local, nameLength1);
                        local += nameLength1;
                    }

                    if (local >= payloadSize)
                        break;

                    const uint8_t nameLength2 = payload[local++];
                    juce::String name2;

                    if (inRange(payloadSize, local, nameLength2))
                    {
                        name2 = cString(payload + local, nameLength2);
                        local += nameLength2;
                    }

                    if (inRange(payloadSize, local, 5))
                    {
                        local += 4;
                        const uint8_t flags = payload[local];
                        auto& track = tracks[trackNo];
                        if (name1.isNotEmpty())
                            track.name = name1;
                        else if (name2.isNotEmpty())
                            track.name = name2;
                        track.muted = (flags & 2) != 0;
                    }
                }
                break;
            }
            case 24: // track name
            {
                if (payloadSize >= 3)
                {
                    const int trackNo = le16(payload);
                    const uint8_t nameLength = payload[2];

                    if (inRange(payloadSize, 3, nameLength))
                    {
                        const auto name = cString(payload + 3, nameLength);
                        if (name.isNotEmpty())
                            tracks[trackNo].name = name;
                    }
                }
                break;
            }
            case 2: // fixed event stream
            {
                if (payloadSize >= 4)
                {
                    const int trackNo = le16(payload);
                    const int eventCount = le16(payload + 2);
                    tracks[trackNo];
                    local = 4;

                    for (int event = 0; event < eventCount && inRange(payloadSize, local, 8); ++event)
                    {
                        const uint32_t time = le24(payload + local);
                        const uint8_t status = payload[local + 3];
                        const uint8_t data1 = payload[local + 4];
                        const uint8_t data2 = payload[local + 5];
                        const uint16_t duration = le16(payload + local + 6);
                        local += 8;

                        if ((status & 0xf0) == 0x90 && data2 > 0)
                        {
                            Note note;
                            note.pitch = juce::jlimit(0, 127, static_cast<int>(data1));
                            note.velocity = clampUnit(data2 / 127.0);
                            note.start = static_cast<double>(time) / division;
                            note.length = juce::jmax(0.05, static_cast<double>(duration) / division);
                            parsedNotes.push_back({ trackNo, note });
                        }
                    }
                }
                break;
            }
            case 45: // new stream
            {
                if (payloadSize >= 3)
                {
                    const int trackNo = le16(payload);
                    const uint8_t nameLength = payload[2];
                    local = 3;

                    if (!inRange(payloadSize, local, nameLength + 4))
                        break;

                    const auto name = cString(payload + local, nameLength);
                    local += nameLength;
                    const uint32_t eventCount = le32(payload + local);
                    local += 4;
                    const auto before = parsedNotes.size();
                    parseWrkNoteArray(payload, payloadSize, local, trackNo, tracks, division,
                                      parsedNotes, static_cast<int>(juce::jmin<uint32_t>(eventCount, 100000)));

                    if (name.isNotEmpty())
                        tracks[trackNo].name = name;

                    (void) before;
                }
                break;
            }
            case 49: // segment prefix
            {
                if (payloadSize >= 2)
                {
                    const int trackNo = le16(payload);
                    local = 2;

                    if (!inRange(payloadSize, local, 4 + 8 + 1))
                        break;

                    local += 4 + 8;
                    const uint8_t nameLength = payload[local++];

                    if (!inRange(payloadSize, local, nameLength + 20 + 4))
                        break;

                    const auto name = cString(payload + local, nameLength);
                    local += nameLength + 20;
                    const uint32_t eventCount = le32(payload + local);
                    local += 4;
                    parseWrkNoteArray(payload, payloadSize, local, trackNo, tracks, division,
                                      parsedNotes, static_cast<int>(juce::jmin<uint32_t>(eventCount, 100000)));

                    if (name.isNotEmpty())
                        tracks[trackNo].name = name;
                }
                break;
            }
            case 21: // markers
            {
                if (payloadSize >= 4)
                {
                    const uint32_t count = le32(payload);
                    local = 4;

                    for (uint32_t marker = 0; marker < count && local < payloadSize; ++marker)
                    {
                        if (!inRange(payloadSize, local, 11))
                            break;

                        const int smpte = payload[local];
                        const uint32_t time = le24(payload + local + 2);
                        const uint8_t nameLength = payload[local + 10];
                        local += 11;

                        if (!inRange(payloadSize, local, nameLength))
                            break;

                        const auto name = cString(payload + local, nameLength);
                        local += nameLength;

                        if (smpte == 0 && name.isNotEmpty())
                            markers.push_back({ name, static_cast<double>(time) / division });
                    }
                }
                break;
            }
            default:
                break;
        }

        position += length;
    }

    project.bpm.store(clampBpm(bpm));
    project.beatsPerBar.store(beatsPerBar);
    project.markers = std::move(markers);

    for (auto& entry : parsedNotes)
        tracks[entry.first].notes.push_back(entry.second);

    for (auto& entry : tracks)
    {
        if (static_cast<int>(project.tracks.size()) >= maxTracks)
            break;

        const int trackNo = entry.first;
        auto& source = entry.second;
        const int index = static_cast<int>(project.tracks.size());
        auto* track = addImportedTrack(project,
                                       source.name.isNotEmpty() ? source.name
                                                                : ("Track " + juce::String(trackNo + 1)),
                                       "Cakewalk", paletteColour(index));

        if (track == nullptr)
            break;

        track->mute.store(source.muted);

        if (source.notes.empty())
            continue;

        std::sort(source.notes.begin(), source.notes.end(),
                  [](const Note& a, const Note& b) { return a.start < b.start; });
        const double clipStart = source.notes.front().start;
        double clipEnd = clipStart;

        for (const auto& note : source.notes)
            clipEnd = juce::jmax(clipEnd, note.start + note.length);

        Clip clip;
        clip.name = source.name.isNotEmpty() ? source.name : "MIDI";
        clip.start = clipStart;
        clip.length = juce::jmax(0.25, clipEnd - clipStart);
        clip.colour = track->colour;

        for (const auto& note : source.notes)
        {
            Note shifted = note;
            shifted.start = juce::jmax(0.0, note.start - clipStart);
            clip.notes.push_back(shifted);
        }

        track->clips.push_back(std::move(clip));
    }

    finalizeProject(project);
    return true;
}

//==============================================================================
// Cakewalk Sonar .cwp (tracks, MIDI clips, notes, tempo and meter maps)
//==============================================================================

constexpr double kCwpTicksPerBeat = 960.0;
constexpr uint32_t kCwpTrack = 0x10030000u;
constexpr uint32_t kCwpTrackProps = 0x100b0000u;
constexpr uint32_t kCwpTrackPropsGroup = 0x100b0005u;
constexpr uint32_t kCwpClip = 0x10100000u;
constexpr uint32_t kCwpMeterMap = 0x100d0000u;
constexpr uint32_t kCwpTempoMap = 0x10120002u;
constexpr uint32_t kCwpTempoMapOld = 0x10120000u;
constexpr uint32_t kCwpMaxEvents = 1000000u;
constexpr size_t kCwpMaxChunks = 200000u;

struct CwpChunk
{
    size_t position = 0;
    uint32_t size = 0;
};

struct CwpChunks
{
    std::vector<CwpChunk> tracks;
    std::vector<CwpChunk> trackProperties;
    std::vector<CwpChunk> trackPropertyGroups;
    std::vector<CwpChunk> clips;
    std::vector<CwpChunk> meters;
    std::vector<CwpChunk> tempos;
    std::vector<CwpChunk> oldTempos;
    bool damaged = false;
};

juce::String cwpDecodeText(const uint8_t* data, size_t length)
{
    static const juce::juce_wchar extra[] = {
        0x20ac, 0xfffd, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021,
        0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0xfffd, 0x017d, 0xfffd,
        0xfffd, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
        0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0xfffd, 0x017e, 0x0178
    };
    juce::String result;

    for (size_t i = 0; i < length; ++i)
    {
        const uint8_t c = data[i];

        if (c == 0)
            continue;

        if (c < 0x80)
        {
            result << static_cast<char>(c);
        }
        else
        {
            const juce::juce_wchar code = c < 0xa0 ? extra[c - 0x80]
                                                     : static_cast<juce::juce_wchar>(c);
            result += juce::String::charToString(code);
        }
    }

    return result;
}

bool readCwpCString(const uint8_t* bytes, size_t size, size_t position, juce::String& text,
                    size_t& nextPosition)
{
    if (!inRange(size, position, 4))
        return false;

    const uint32_t length = le32(bytes + position);

    if (length < 1 || length > 4096 || !inRange(size, position + 4, length))
        return false;

    const uint8_t* raw = bytes + position + 4;

    if (raw[length - 1] != 0)
        return false;

    for (size_t i = 0; i + 1 < length; ++i)
    {
        const uint8_t c = raw[i];

        if (c < 0x20 && c != 9 && c != 10 && c != 13)
            return false;
    }

    text = cwpDecodeText(raw, length - 1);
    nextPosition = position + 4 + length;
    return true;
}

CwpChunks collectCwpChunks(const uint8_t* bytes, size_t size)
{
    CwpChunks chunks;
    size_t chunkCount = 0;
    size_t maxValidEnd = 0;

    for (size_t position = 0; position + 12 <= size; ++position)
    {
        if (bytes[position + 4] != 0 || bytes[position + 5] != 0 || bytes[position + 6] != 0
            || bytes[position + 7] != 0)
            continue;

        const uint32_t id = le32(bytes + position + 8);

        if (id != kCwpTrack && id != kCwpTrackProps && id != kCwpTrackPropsGroup
            && id != kCwpClip && id != kCwpMeterMap && id != kCwpTempoMap
            && id != kCwpTempoMapOld)
            continue;

        const uint32_t chunkSize = le32(bytes + position);

        if (chunkSize < 12 || !inRange(size, position, chunkSize))
        {
            // Ignore matching byte patterns inside a complete chunk; a header
            // that starts after every complete chunk is a truncated chunk.
            if (position >= maxValidEnd)
                chunks.damaged = true;
            continue;
        }

        if (chunkCount >= kCwpMaxChunks)
            break;

        maxValidEnd = juce::jmax(maxValidEnd, position + chunkSize);
        const CwpChunk chunk { position, chunkSize };

        switch (id)
        {
            case kCwpTrack: chunks.tracks.push_back(chunk); break;
            case kCwpTrackProps: chunks.trackProperties.push_back(chunk); break;
            case kCwpTrackPropsGroup: chunks.trackPropertyGroups.push_back(chunk); break;
            case kCwpClip: chunks.clips.push_back(chunk); break;
            case kCwpMeterMap: chunks.meters.push_back(chunk); break;
            case kCwpTempoMap: chunks.tempos.push_back(chunk); break;
            case kCwpTempoMapOld: chunks.oldTempos.push_back(chunk); break;
            default: break;
        }

        ++chunkCount;
    }

    return chunks;
}

struct CwpProjectInfo
{
    uint32_t timebase = 0;
    juce::String title;
    juce::String author;
    juce::String copyright;
    juce::String comments;
};

bool isCwpTimebase(uint32_t value)
{
    static const uint32_t values[] = { 48, 72, 96, 120, 144, 168, 192,
                                       216, 240, 384, 480, 960 };

    for (const auto candidate : values)
        if (candidate == value)
            return true;

    return false;
}

CwpProjectInfo parseCwpInfo(const uint8_t* bytes, size_t size)
{
    CwpProjectInfo info;

    for (size_t i = 0; i + 4 <= size; ++i)
    {
        const uint32_t timebase = le32(bytes + i);

        if (!isCwpTimebase(timebase) || i + 24 > size)
            continue;

        size_t position = i + 24;
        juce::String fields[7];
        bool valid = true;

        for (auto& field : fields)
        {
            size_t next = 0;

            if (!readCwpCString(bytes, size, position, field, next))
            {
                valid = false;
                break;
            }

            position = next;
        }

        if (!valid)
            continue;

        info.timebase = timebase;
        info.title = fields[0];
        info.author = fields[3];
        info.copyright = fields[4];
        info.comments = fields[6];
        return info;
    }

    return {};
}

bool parseCwpTempoMap(const uint8_t* bytes, size_t size, const CwpChunks& chunks,
                      double& bpmResult)
{
    const auto parseList = [&](const std::vector<CwpChunk>& list, size_t skip) -> bool
    {
        for (const auto& chunk : list)
        {
            const size_t base = chunk.position + 12 + skip;

            if (!inRange(size, base, 4))
                continue;

            const uint32_t count = le32(bytes + base);

            if (count == 0 || count > kCwpMaxEvents
                || !inRange(size, base + 4, static_cast<size_t>(count) * 8))
                continue;

            const size_t expected = 16 + skip + static_cast<size_t>(count) * 8;

            if (chunk.size != expected && chunk.size != expected + 4)
                continue;

            bool found = false;
            uint32_t bestTick = 0;
            double bestBpm = 120.0;

            for (uint32_t i = 0; i < count; ++i)
            {
                const uint32_t bpm100 = le32(bytes + base + 4 + static_cast<size_t>(i) * 8);
                const uint32_t tick = le32(bytes + base + 8 + static_cast<size_t>(i) * 8);

                if (bpm100 == 0)
                    continue;

                if (!found || tick < bestTick)
                {
                    found = true;
                    bestTick = tick;
                    bestBpm = static_cast<double>(bpm100) / 100.0;
                }
            }

            if (found)
            {
                bpmResult = bestBpm;
                return true;
            }
        }

        return false;
    };

    return parseList(chunks.tempos, 0) || parseList(chunks.oldTempos, 24);
}

bool parseCwpMeterMap(const uint8_t* bytes, size_t size, const CwpChunks& chunks,
                      int& beatsPerBarResult)
{
    bool found = false;
    uint32_t bestMeasure = 0;
    uint8_t bestNumerator = 0;
    uint8_t bestDenominatorPower = 0;

    for (const auto& chunk : chunks.meters)
    {
        if (!inRange(size, chunk.position + 12, 4))
            continue;

        const size_t base = chunk.position + 12;
        const uint32_t count = le32(bytes + base);

        if (count == 0 || count > kCwpMaxEvents
            || !inRange(size, base + 4, static_cast<size_t>(count) * 7))
            continue;

        const size_t expected = 16 + static_cast<size_t>(count) * 7;

        if (chunk.size != expected && chunk.size != expected + 4)
            continue;

        for (uint32_t i = 0; i < count; ++i)
        {
            const size_t entry = base + 4 + static_cast<size_t>(i) * 7;
            const uint32_t measure = juce::jmax<uint32_t>(1, le32(bytes + entry));
            const uint8_t numerator = bytes[entry + 4];
            const uint8_t denominatorPower = bytes[entry + 5];

            if (numerator == 0 || denominatorPower >= 8)
                continue;

            if (!found || measure < bestMeasure)
            {
                found = true;
                bestMeasure = measure;
                bestNumerator = numerator;
                bestDenominatorPower = denominatorPower;
            }
        }
    }

    if (!found)
        return false;

    beatsPerBarResult =
        normalizeBeatsPerBar(bestNumerator, 1 << bestDenominatorPower);
    return true;
}

bool cwpEventHeaderMatches(const uint8_t* bytes, size_t size, size_t searchEnd, size_t position,
                           bool requireMarker)
{
    if (position + 18 > searchEnd || !inRange(size, position, 18))
        return false;

    if (bytes[position] != 0x01)
        return false;

    if (requireMarker
        && (bytes[position + 1] != 0xff || bytes[position + 2] != 0xff
            || bytes[position + 3] != 0xff || bytes[position + 4] != 0xff))
        return false;

    const uint32_t count = le32(bytes + position + 5);

    if (count == 0 || count > kCwpMaxEvents || bytes[position + 9] != 0
        || bytes[position + 10] != 0)
        return false;

    if (le16(bytes + position + 15) != 0xffff)
        return false;

    const uint8_t status = bytes[position + 17];
    return status == 0x02 || (status >= 0x80 && status <= 0xef);
}

bool findCwpEventArray(const uint8_t* bytes, size_t size, size_t start, size_t end,
                       size_t& eventsPosition, uint32_t& eventCount)
{
    const size_t searchEnd = juce::jmin(end, size);

    if (start > searchEnd)
        return false;

    bool haveFallback = false;
    size_t fallbackPosition = 0;

    for (size_t position = start; position + 18 <= searchEnd; ++position)
    {
        if (bytes[position] != 0x01)
            continue;

        if (cwpEventHeaderMatches(bytes, size, searchEnd, position, true))
        {
            eventsPosition = position + 11;
            eventCount = le32(bytes + position + 5);
            return true;
        }

        if (!haveFallback
            && cwpEventHeaderMatches(bytes, size, searchEnd, position, false))
        {
            haveFallback = true;
            fallbackPosition = position;
        }
    }

    if (!haveFallback)
        return false;

    eventsPosition = fallbackPosition + 11;
    eventCount = le32(bytes + fallbackPosition + 5);
    return true;
}

struct CwpLyric
{
    int64_t tick = 0;
    juce::String text;
};

bool importCakewalkCwp(Project& project, const juce::File& file, const juce::MemoryBlock& data,
                       juce::String& error)
{
    const auto* bytes = static_cast<const uint8_t*>(data.getData());
    const size_t size = data.getSize();

    if (size < 64)
    {
        error = "This is not a valid Cakewalk Sonar project file.";
        return false;
    }

    bool signatureFound = false;
    const size_t signatureScan = juce::jmin<size_t>(size, 64);

    for (size_t i = 0; i + 14 <= signatureScan; ++i)
    {
        if (std::memcmp(bytes + i, "Cakewalk_SONAR", 14) == 0
            || std::memcmp(bytes + i, "Cakewalk SONAR", 14) == 0)
        {
            signatureFound = true;
            break;
        }
    }

    if (!signatureFound)
    {
        error = "This is not a valid Cakewalk Sonar project file.";
        return false;
    }

    const CwpChunks chunks = collectCwpChunks(bytes, size);
    const CwpProjectInfo info = parseCwpInfo(bytes, size);
    std::vector<CwpChunk> outerTracks;
    size_t lastOuterEnd = 0;
    bool haveOuter = false;

    for (const auto& track : chunks.tracks)
    {
        const size_t extent = track.position + track.size;

        if (haveOuter && track.position < lastOuterEnd)
            continue;

        outerTracks.push_back(track);
        lastOuterEnd = extent;
        haveOuter = true;
    }

    if (chunks.damaged
        || (outerTracks.empty() && chunks.tempos.empty() && chunks.oldTempos.empty()
            && chunks.meters.empty()))
    {
        error = "This Cakewalk Sonar project file is damaged or incomplete.";
        return false;
    }

    resetProjectForImport(project, file, "Cakewalk Sonar project");

    if (info.title.trim().isNotEmpty())
        project.name = info.title.trim();

    project.metadata.artist = info.author.trim();
    project.metadata.copyright = info.copyright.trim();
    project.metadata.notes = info.comments.trim();

    double bpm = 120.0;

    if (parseCwpTempoMap(bytes, size, chunks, bpm))
        project.bpm.store(clampBpm(bpm));

    int beatsPerBar = 4;

    if (parseCwpMeterMap(bytes, size, chunks, beatsPerBar))
        project.beatsPerBar.store(beatsPerBar);

    std::vector<CwpLyric> lyrics;

    for (size_t trackIndex = 0;
         trackIndex < outerTracks.size() && static_cast<int>(project.tracks.size()) < maxTracks;
         ++trackIndex)
    {
        const auto& trackChunk = outerTracks[trackIndex];
        const size_t trackStart = trackChunk.position;
        const size_t trackEnd = juce::jmin<size_t>(size, trackChunk.position + trackChunk.size + 4);
        int port = -1;
        bool hasProperties = false;

        for (const auto& props : chunks.trackProperties)
        {
            if (props.position < trackStart || props.position >= trackEnd)
                continue;

            hasProperties = true;

            if (inRange(size, props.position + 12, 4))
                port = static_cast<int32_t>(le32(bytes + props.position + 12));

            break;
        }

        juce::String trackName;

        for (const auto& group : chunks.trackPropertyGroups)
        {
            if (group.position < trackStart || group.position >= trackEnd)
                continue;

            size_t next = 0;
            readCwpCString(bytes, size, group.position + group.size, trackName, next);
            break;
        }

        auto* track = addImportedTrack(
            project,
            trackName.trim().isNotEmpty() ? trackName.trim()
                                           : ("Track " + juce::String(trackIndex + 1)),
            (hasProperties && port < 0) ? "Audio" : "Cakewalk Sonar",
            paletteColour(static_cast<int>(project.tracks.size())));

        if (track == nullptr)
            break;

        std::vector<CwpChunk> trackClips;

        for (const auto& clip : chunks.clips)
            if (clip.position >= trackStart && clip.position < trackEnd)
                trackClips.push_back(clip);

        bool hasNotes = false;

        for (size_t clipIndex = 0; clipIndex < trackClips.size(); ++clipIndex)
        {
            const auto& clipChunk = trackClips[clipIndex];
            const size_t nextClip = clipIndex + 1 < trackClips.size() ? trackClips[clipIndex + 1].position
                                                                       : trackEnd;
            const size_t eventLimit = juce::jmin(nextClip, size);
            size_t eventsPosition = 0;
            uint32_t eventCount = 0;

            if (!findCwpEventArray(bytes, size, clipChunk.position + 12, eventLimit,
                                   eventsPosition, eventCount))
                continue;

            const size_t payload = clipChunk.position + 12;

            if (!inRange(size, payload, 38))
                continue;

            const int32_t startTick = static_cast<int32_t>(le32(bytes + payload + 10));
            const int32_t slipTick = static_cast<int32_t>(le32(bytes + payload + 22));
            const uint16_t lengthFlag = le16(bytes + payload + 32);
            const int32_t clipLengthTicks = static_cast<int32_t>(le32(bytes + payload + 34));
            const bool hasWindow = clipLengthTicks > 0;
            const int64_t windowStart = static_cast<int64_t>(slipTick);
            const int64_t windowEnd = static_cast<int64_t>(slipTick) + clipLengthTicks;
            const bool inclusiveWindow = lengthFlag == 1;
            std::vector<Note> notes;
            double maxNoteEnd = 0.0;
            size_t position = eventsPosition;

            for (uint32_t event = 0; event < eventCount; ++event)
            {
                if (!inRange(eventLimit, position, 7))
                    break;

                const uint32_t tick = le32(bytes + position);

                if (le16(bytes + position + 4) != 0xffff)
                    break;

                const uint8_t status = bytes[position + 6];
                const uint8_t command = status & 0xf0;
                bool audible = true;

                if (hasWindow)
                {
                    const int64_t relativeTick = static_cast<int64_t>(tick);
                    audible = (relativeTick >= windowStart && relativeTick < windowEnd)
                              || (inclusiveWindow && relativeTick == windowEnd);
                }

                if (command == 0x90)
                {
                    if (!inRange(eventLimit, position, 17))
                        break;

                    const int pitch = static_cast<int>(bytes[position + 7] & 0x7f);
                    const int velocity = static_cast<int>(bytes[position + 8] & 0x7f);
                    const uint32_t duration = le32(bytes + position + 9);
                    position += 17;

                    if (velocity > 0 && audible)
                    {
                        const int64_t relativeTick =
                            hasWindow ? static_cast<int64_t>(tick)
                                            - static_cast<int64_t>(slipTick)
                                      : static_cast<int64_t>(tick);
                        Note note;
                        note.pitch = juce::jlimit(0, 127, pitch);
                        note.velocity = static_cast<float>(velocity) / 127.0f;
                        note.start = static_cast<double>(juce::jmax<int64_t>(0, relativeTick))
                                     / kCwpTicksPerBeat;
                        note.length = static_cast<double>(juce::jmax<uint32_t>(duration, 1u))
                                      / kCwpTicksPerBeat;
                        maxNoteEnd = juce::jmax(maxNoteEnd, note.start + note.length);
                        notes.push_back(note);
                    }
                }
                else if (command == 0xa0 || command == 0xb0 || command == 0xe0)
                {
                    if (!inRange(eventLimit, position, 11))
                        break;

                    position += 11;
                }
                else if (command == 0xc0 || command == 0xd0)
                {
                    if (!inRange(eventLimit, position, 10))
                        break;

                    position += 10;
                }
                else if (status == 0x02)
                {
                    juce::String lyric;
                    size_t next = 0;

                    if (!readCwpCString(bytes, eventLimit, position + 7, lyric, next)
                        || !inRange(eventLimit, next, 2))
                        break;

                    position = next + 2;

                    if (audible && lyric.trim().isNotEmpty())
                        lyrics.push_back({ static_cast<int64_t>(startTick) + static_cast<int64_t>(tick),
                                           lyric.trim() });
                }
                else
                {
                    break;
                }
            }

            if (notes.empty())
                continue;

            std::stable_sort(notes.begin(), notes.end(),
                             [](const Note& a, const Note& b) { return a.start < b.start; });
            const int64_t clipStartTicks =
                static_cast<int64_t>(startTick)
                + (hasWindow ? static_cast<int64_t>(slipTick) : 0);
            Clip clip;
            clip.name = "MIDI clip";
            clip.start = static_cast<double>(juce::jmax<int64_t>(0, clipStartTicks))
                         / kCwpTicksPerBeat;
            clip.length = juce::jmax(
                0.01, juce::jmax(clipLengthTicks > 0
                                     ? static_cast<double>(clipLengthTicks) / kCwpTicksPerBeat
                                     : 0.0,
                                 maxNoteEnd));
            clip.colour = track->colour;
            clip.notes = std::move(notes);
            track->clips.push_back(std::move(clip));
            hasNotes = true;
        }

        std::sort(track->clips.begin(), track->clips.end(),
                  [](const Clip& a, const Clip& b) { return a.start < b.start; });

        if (hasNotes && track->instrument == "Audio")
            track->instrument = "Cakewalk Sonar";
    }

    if (!lyrics.empty())
    {
        std::stable_sort(lyrics.begin(), lyrics.end(),
                         [](const CwpLyric& a, const CwpLyric& b) { return a.tick < b.tick; });
        juce::String lyricText;

        for (const auto& lyric : lyrics)
        {
            if (lyric.text.trim().isEmpty())
                continue;

            if (lyricText.isNotEmpty())
                lyricText << "\n";

            lyricText << lyric.text.trim();
        }

        if (lyricText.isNotEmpty())
            project.metadata.lyrics = lyricText;
    }

    std::vector<juce::String> referencedAudio;
    std::set<juce::String> seenAudio;

    for (size_t i = 0; i + 4 < size; ++i)
    {
        if (bytes[i] < 0x20 || bytes[i] > 0x7e)
            continue;

        size_t end = i;

        while (end < size && bytes[end] >= 0x20 && bytes[end] <= 0x7e && end - i < 512)
            ++end;

        if (end - i >= 5)
        {
            const auto text = utf8(bytes + i, end - i);
            const auto lower = text.toLowerCase();

            if ((lower.endsWith(".wav") || lower.endsWith(".aif") || lower.endsWith(".aiff")
                 || lower.endsWith(".flac") || lower.endsWith(".mp3") || lower.endsWith(".ogg"))
                && (text.contains("/") || text.contains("\\")))
            {
                if (seenAudio.insert(text).second)
                    referencedAudio.push_back(text);
            }

            i = end;
        }
    }

    appendNote(project,
               "Imported from Cakewalk Sonar (.cwp): track names and readable MIDI clips, "
               "notes, lyrics, tempo and meter data. Audio clips, automation, plug-in state "
               "and later tempo or meter changes were not imported.");

    if (!referencedAudio.empty())
    {
        appendNote(project, "Referenced audio files:");
        for (const auto& audio : referencedAudio)
            appendNote(project, audio);
    }

    finalizeProject(project);
    return true;
}

//==============================================================================
// Cakewalk Next .cnp (best-effort track/media import)
//==============================================================================

bool isHexText(const juce::String& text)
{
    if (text.isEmpty())
        return false;

    for (auto c : text)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')))
            return false;

    return true;
}

bool importCakewalkNext(Project& project, const juce::File& file, const juce::MemoryBlock& data,
                        juce::String& error)
{
    const auto* bytes = static_cast<const uint8_t*>(data.getData());
    const size_t size = data.getSize();

    if (size < 32 || std::memcmp(bytes + 8, "ucod", 4) != 0)
    {
        error = "This is not a valid Cakewalk Next project file.";
        return false;
    }

    resetProjectForImport(project, file, "Cakewalk Next project");

    struct CnpString
    {
        size_t offset = 0;
        juce::String text;
    };

    std::vector<CnpString> strings;
    size_t position = 0;

    while (position + 4 < size)
    {
        const uint32_t length = le32(bytes + position);
        const size_t end = position + 4 + static_cast<size_t>(length);

        if (length >= 2 && length <= 512 && end <= size && bytes[end - 1] == 0)
        {
            bool printable = true;

            for (size_t i = position + 4; i + 1 < end; ++i)
            {
                if (bytes[i] < 0x20 || bytes[i] > 0x7e)
                {
                    printable = false;
                    break;
                }
            }

            if (printable)
            {
                const auto text = utf8(bytes + position + 4, length - 1);
                strings.push_back({ position, text });
                position = end;
                continue;
            }
        }

        ++position;
    }

    if (strings.empty())
    {
        error = "No readable information was found in this Cakewalk Next project.";
        return false;
    }

    struct Classified
    {
        std::vector<CnpString> tracks;
        std::vector<CnpString> media;
        std::vector<CnpString> colors;
        std::vector<CnpString> paths;
        std::vector<CnpString> plain;
    } groups;
    const auto isAudioFile = [](const juce::String& text)
    {
        const auto lower = text.toLowerCase();
        return lower.endsWith(".wav") || lower.endsWith(".aif") || lower.endsWith(".aiff")
               || lower.endsWith(".flac") || lower.endsWith(".mp3") || lower.endsWith(".ogg")
               || lower.endsWith(".oga") || lower.endsWith(".w64");
    };

    for (const auto& entry : strings)
    {
        const auto& text = entry.text;

        if ((text.length() == 32 || text.length() == 36) && isHexText(text.replace("-", "")))
            continue;

        if (text.startsWith("Track: "))
            groups.tracks.push_back({ entry.offset, text.substring(7) });
        else if (text.startsWith("Bus: "))
            continue;
        else if (isAudioFile(text))
            groups.media.push_back(entry);
        else if (text.contains("\\") || text.contains("/"))
            groups.paths.push_back(entry);
        else if (text.length() == 8 && isHexText(text))
            groups.colors.push_back(entry);
        else
            groups.plain.push_back(entry);
    }

    auto nearestBefore = [](const std::vector<CnpString>& list, size_t offset) -> juce::String
    {
        const CnpString* best = nullptr;

        for (const auto& entry : list)
        {
            if (entry.offset < offset && (best == nullptr || entry.offset > best->offset))
                best = &entry;
        }

        return best != nullptr ? best->text : juce::String();
    };

    juce::String projectName;
    juce::String originalPath;

    for (const auto& entry : groups.paths)
    {
        if (entry.text.toLowerCase().endsWith(".cnp"))
        {
            originalPath = entry.text;
            projectName = nearestBefore(groups.plain, entry.offset);
            break;
        }
    }

    if (projectName.isNotEmpty())
        project.name = projectName;

    for (size_t index = 0; index < groups.tracks.size()
                           && static_cast<int>(project.tracks.size()) < maxTracks;
         ++index)
    {
        const auto& entry = groups.tracks[index];
        auto colour = paletteColour(static_cast<int>(index));
        const auto colourText = nearestBefore(groups.colors, entry.offset);

        if (colourText.isNotEmpty())
            colour = parseColour(colourText, colour);

        addImportedTrack(project, entry.text, "Cakewalk Next", colour);
    }

    std::vector<juce::String> mediaFiles;
    std::set<juce::String> seenMedia;

    for (const auto& entry : groups.media)
        if (seenMedia.insert(entry.text).second)
            mediaFiles.push_back(entry.text);

    appendNote(project,
               "Imported from Cakewalk Next (.cnp): track names, colours and media references. "
               "Tempo, clip positions and note data are not readable in this format and were not "
               "imported.");

    if (!mediaFiles.empty())
    {
        appendNote(project, "Referenced media files:");
        for (const auto& mediaPath : mediaFiles)
            appendNote(project, mediaPath);
    }

    (void) originalPath;
    finalizeProject(project);
    return true;
}

juce::String lowerExtension(const juce::File& file)
{
    return file.getFileExtension().toLowerCase();
}
} // namespace

juce::String fileChooserPattern()
{
    return "*.tandemproj;*.rpp;*.flp;*.cpr;*.song;*.cwp;*.wrk;*.cnp;*.dawproject";
}

juce::File importedSaveTarget(const juce::File& sourceFile)
{
    const auto folder = sourceFile.getParentDirectory();
    const auto stem = sourceFile.getFileNameWithoutExtension();
    auto candidate = folder.getChildFile(stem + ".tandemproj");

    if (!candidate.existsAsFile())
        return candidate;

    candidate = folder.getChildFile(stem + " (imported).tandemproj");

    for (int suffix = 2; candidate.existsAsFile() && suffix < 10000; ++suffix)
        candidate = folder.getChildFile(stem + " (imported " + juce::String(suffix) + ").tandemproj");

    return candidate;
}

bool isSupported(const juce::File& file)
{
    const auto extension = lowerExtension(file);
    return extension == ".rpp" || extension == ".flp" || extension == ".cpr"
           || extension == ".song" || extension == ".cwp" || extension == ".wrk"
           || extension == ".cnp" || extension == ".dawproject";
}

bool load(Project& project, const juce::File& file, juce::String& error)
{
    if (!file.existsAsFile())
    {
        error = "The project file does not exist.";
        return false;
    }

    if (file.getSize() > static_cast<juce::int64>(kMaxImportBytes))
    {
        error = "The project file is too large to import.";
        return false;
    }

    const auto extension = lowerExtension(file);
    Project importedProject;
    bool imported = false;

    if (extension == ".song")
    {
        imported = importStudioOne(importedProject, file, error);
    }
    else if (extension == ".dawproject")
    {
        imported = importDawproject(importedProject, file, error);
    }
    else
    {
        juce::MemoryBlock data;

        if (!file.loadFileAsData(data))
        {
            error = "The project file could not be read.";
            return false;
        }

        if (extension == ".rpp")
            imported = importReaper(importedProject, file, data, error);
        else if (extension == ".flp")
            imported = importFlStudio(importedProject, file, data, error);
        else if (extension == ".cpr")
            imported = importCubase(importedProject, file, data, error);
        else if (extension == ".wrk")
            imported = importCakewalkWrk(importedProject, file, data, error);
        else if (extension == ".cwp")
            imported = importCakewalkCwp(importedProject, file, data, error);
        else if (extension == ".cnp")
            imported = importCakewalkNext(importedProject, file, data, error);
        else
            error = "This project file format is not supported.";
    }

    if (!imported)
        return false;

    // Never let a later Save overwrite the source project in its own format.
    commitImportedProject(project, importedProject, importedSaveTarget(file));
    return true;
}
} // namespace ProjectImport
} // namespace tandem
