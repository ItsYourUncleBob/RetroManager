#include "Bios/BiosListReader.h"

#include <cstddef>
#include <format>

#include "Systems/BiosHeadingMatch.h"

namespace RetroManager
{

namespace
{

constexpr std::size_t MaxNotes = 20;

bool IsHex(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

std::string_view TrimEnd(std::string_view text)
{
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r'))
        text.remove_suffix(1);
    return text;
}

std::string_view TrimStart(std::string_view text)
{
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t'))
        text.remove_prefix(1);
    return text;
}

std::string Lower(std::string_view text)
{
    std::string result(text);
    for (char& c : result)
    {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }
    return result;
}

// The text up to the first '\n' (removed from `text`).
std::string_view NextLine(std::string_view& text)
{
    const std::size_t end = text.find('\n');
    std::string_view line = text.substr(0, end);
    text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
    return line;
}

class Parser
{
public:
    BiosList Run(std::string_view text)
    {
        if (text.starts_with("\xEF\xBB\xBF"))
            text.remove_prefix(3);
        std::size_t lineNumber = 0;
        while (!text.empty())
        {
            ++lineNumber;
            HandleLine(TrimEnd(NextLine(text)), lineNumber);
        }
        return std::move(m_list);
    }

private:
    void HandleLine(std::string_view line, std::size_t number)
    {
        if (line.empty())
        {
            m_current = nullptr;
            return;
        }
        const bool indented = line.front() == ' ' || line.front() == '\t';
        const std::string_view body = TrimStart(line);
        if (!indented && line.back() == ':' && !IsHashLine(line))
        {
            StartSystem(TrimEnd(line.substr(0, line.size() - 1)));
            return;
        }
        if (m_current == nullptr)
        {
            Note(number, line, "outside any system");
            return;
        }
        if (IsHashLine(body))
        {
            const std::string_view path = TrimStart(body.substr(32));
            if (path.empty())
            {
                Note(number, line, "a hash and no path");
                return;
            }
            AddFile(path, Lower(body.substr(0, 32)));
            return;
        }
        if (indented)
        {
            AddFile(body, {});
            return;
        }
        Note(number, line, "not understood");
    }

    // 32 hex digits and then white space and something.
    static bool IsHashLine(std::string_view body)
    {
        if (body.size() < 34)
            return false;
        for (std::size_t i = 0; i < 32; ++i)
        {
            if (!IsHex(body[i]))
                return false;
        }
        return body[32] == ' ' || body[32] == '\t';
    }

    void StartSystem(std::string_view heading)
    {
        if (BiosHeadingMatch::Key(heading).empty())
        {
            m_current = nullptr;
            return;
        }
        for (BiosListSystem& system : m_list.systems)
        {
            if (BiosHeadingMatch::Key(system.heading) == BiosHeadingMatch::Key(heading))
            {
                m_current = &system;
                return;
            }
        }
        BiosListSystem system;
        system.heading = std::string(heading);
        m_list.systems.push_back(std::move(system));
        m_current = &m_list.systems.back();
    }

    void AddFile(std::string_view path, std::string md5)
    {
        std::string clean(path);
        for (char& c : clean)
        {
            if (c == '\\')
                c = '/';
        }
        for (BiosListFile& file : m_current->files)
        {
            if (file.path == clean)
            {
                if (!md5.empty())
                    file.md5.push_back(std::move(md5));
                return;
            }
        }
        BiosListFile file;
        file.path = std::move(clean);
        if (!md5.empty())
            file.md5.push_back(std::move(md5));
        m_current->files.push_back(std::move(file));
    }

    void Note(std::size_t number, std::string_view line, const char* why)
    {
        if (m_list.notes.size() < MaxNotes)
            m_list.notes.push_back(std::format("line {} ({}): {}", number, why, std::string(line.substr(0, 80))));
    }

    BiosList m_list;
    // Points into m_list.systems; only used before the next push_back.
    BiosListSystem* m_current = nullptr;
};

} // namespace

BiosList BiosListReader::Parse(std::string_view text)
{
    return Parser().Run(text);
}

std::expected<std::optional<BiosList>, GenericData::Error> BiosListReader::ReadFrom(const FileSource& source)
{
    const std::expected<FileEntry, GenericData::Error> entry = source.Stat(SharePath);
    if (!entry)
        return std::unexpected(entry.error());
    if (entry->kind != FileKind::File)
        return std::optional<BiosList>();
    const std::expected<std::vector<std::byte>, GenericData::Error> bytes = source.ReadFile(SharePath, MaxBytes);
    if (!bytes)
        return std::unexpected(bytes.error());
    const std::string_view text(reinterpret_cast<const char*>(bytes->data()), bytes->size());
    return std::optional<BiosList>(Parse(text));
}

} // namespace RetroManager
