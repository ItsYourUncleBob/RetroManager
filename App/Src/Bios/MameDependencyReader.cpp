#include "Bios/MameDependencyReader.h"

#include <chrono>
#include <format>
#include <mutex>
#include <string>
#include <unordered_set>
#include <vector>

#include "Identify/DatCharReader.h"
#include "Identify/XmlTagScanner.h"
#include "Systems/BiosHeadingMatch.h"

namespace RetroManager
{

using GenericData::Error;

namespace
{

// What one machine looked like while it was read: the device references are all kept, the ROM-bearing ones are chosen at the end.
struct RawMachine
{
    std::string name;
    MameMachine machine;
    std::vector<std::string> deviceRefs;
};

class Handler : public XmlTagHandler
{
public:
    explicit Handler(MameDependencies& output) : m_output(output) {}

    bool OnStartElement(const std::string& name, const std::vector<XmlAttribute>& attributes, std::size_t count, bool selfClosing) override
    {
        if (!m_haveRoot)
        {
            m_haveRoot = true;
            m_root = name;
            if (name != "mame" && name != "datafile" && name != "mess")
            {
                m_notMame = true;
                return false;
            }
        }
        m_stack.push_back(name);
        const std::size_t depth = m_stack.size();
        if (depth == 2 && (name == "machine" || name == "game"))
        {
            m_inMachine = true;
            m_current = RawMachine();
            m_current.name = BiosHeadingMatch::Key(Attribute(attributes, count, "name"));
            m_current.machine.romof = BiosHeadingMatch::Key(Attribute(attributes, count, "romof"));
            // Some DATs name the parent in cloneof alone. (The output of 'mame -listxml' always has romof with it.)
            if (m_current.machine.romof.empty() && m_root == "datafile")
                m_current.machine.romof = BiosHeadingMatch::Key(Attribute(attributes, count, "cloneof"));
            m_current.machine.isBios = Attribute(attributes, count, "isbios") == "yes";
            m_current.machine.isDevice = Attribute(attributes, count, "isdevice") == "yes";
            m_current.machine.isRunnable = Attribute(attributes, count, "runnable") != "no";
        }
        else if (m_inMachine && depth == 3)
        {
            const std::string status = Attribute(attributes, count, "status");
            if (name == "rom" && status != "nodump")
                m_current.machine.hasRom = true;
            else if (name == "disk" && status != "nodump")
                m_current.machine.hasDisk = true;
            else if (name == "device_ref")
            {
                std::string device = BiosHeadingMatch::Key(Attribute(attributes, count, "name"));
                if (!device.empty())
                    m_current.deviceRefs.push_back(std::move(device));
                ++m_deviceRefCount;
            }
        }
        if (selfClosing)
            Close();
        return true;
    }

    void OnEndTag(const std::string& name) override
    {
        // The matching open element (normally the top: a missing end tag closes what is above it).
        for (std::size_t i = m_stack.size(); i > 0; --i)
        {
            if (m_stack[i - 1] == name)
            {
                while (m_stack.size() >= i)
                    Close();
                return;
            }
        }
    }

    std::string* TextTarget() override { return nullptr; }
    void OnProblem(const std::string& text) override { m_problem = text; }
    void OnUnreadable() override { m_unreadable = true; }
    void OnCancelled() override { m_cancelled = true; }
    void OnEndOfInput(bool readFailed) override
    {
        if (readFailed)
            m_unreadable = true;
        else if (!m_stack.empty() && m_problem.empty())
            m_problem = "the file ends inside <" + m_stack.back() + ">";
    }

    // After the run: chooses the ROM-bearing devices of every machine and fills the table. Returns an error text, or empty.
    std::string Finish(MameDependencies& output)
    {
        if (m_notMame)
            return std::format("the file is not a MAME list (its first element is <{}>)", m_root);
        if (m_unreadable)
            return "the file could not be read to its end";
        if (m_cancelled)
            return "cancelled";
        if (m_machines.empty())
            return "the file holds no machines";
        std::unordered_set<std::string> withRoms;
        for (const RawMachine& raw : m_machines)
        {
            if (raw.machine.hasRom)
                withRoms.insert(raw.name);
        }
        for (RawMachine& raw : m_machines)
        {
            for (std::string& device : raw.deviceRefs)
            {
                if (device != raw.name && withRoms.contains(device))
                    raw.machine.devices.push_back(std::move(device));
            }
            output.Add(raw.name, std::move(raw.machine));
        }
        if (m_root == "datafile" || m_deviceRefCount == 0)
            output.notes.emplace_back(MameDependencyReader::NoDevicesNote);
        if (!m_problem.empty())
            output.notes.push_back("the file ended early or is damaged: " + m_problem);
        return {};
    }

private:
    static std::string Attribute(const std::vector<XmlAttribute>& attributes, std::size_t count, std::string_view name)
    {
        for (std::size_t i = 0; i < count; ++i)
        {
            if (attributes[i].name == name)
                return attributes[i].value;
        }
        return {};
    }

    void Close()
    {
        if (m_stack.empty())
            return;
        if (m_inMachine && m_stack.size() == 2)
        {
            m_inMachine = false;
            if (!m_current.name.empty())
                m_machines.push_back(std::move(m_current));
        }
        m_stack.pop_back();
    }

    MameDependencies& m_output;
    std::vector<std::string> m_stack;
    std::vector<RawMachine> m_machines;
    RawMachine m_current;
    std::string m_root;
    std::string m_problem;
    std::size_t m_deviceRefCount = 0;
    bool m_haveRoot = false;
    bool m_notMame = false;
    bool m_inMachine = false;
    bool m_unreadable = false;
    bool m_cancelled = false;
};

std::expected<MameDependencies, Error> Read(DatCharReader& input, const std::atomic<bool>* cancel)
{
    MameDependencies output;
    Handler handler(output);
    XmlTagScanner scanner(input, handler, cancel);
    scanner.Run();
    const std::string failure = handler.Finish(output);
    if (!failure.empty())
        return std::unexpected(Error(failure));
    return output;
}

struct CacheEntry
{
    std::filesystem::path path;
    std::uintmax_t size = 0;
    std::filesystem::file_time_type time;
    std::shared_ptr<const MameDependencies> value;
};

std::mutex& CacheMutex()
{
    static std::mutex mutex;
    return mutex;
}

// One list per setting: MAME's and FBNeo's. The older one is forgotten first.
constexpr std::size_t MaxCached = 2;

std::vector<CacheEntry>& Cache()
{
    static std::vector<CacheEntry> entries;
    return entries;
}

} // namespace

std::expected<MameDependencies, Error> MameDependencyReader::ReadText(std::string_view text, const std::atomic<bool>* cancel)
{
    DatCharReader input(text);
    return Read(input, cancel);
}

std::expected<MameDependencies, Error> MameDependencyReader::ReadFile(const std::filesystem::path& file, const std::atomic<bool>* cancel)
{
    DatCharReader input(file);
    if (!input.IsOpen())
        return std::unexpected(Error(std::format("the file '{}' cannot be opened", file.generic_string())));
    return Read(input, cancel);
}

std::expected<std::shared_ptr<const MameDependencies>, Error> MameDependencyReader::ReadCached(const std::filesystem::path& file, const std::atomic<bool>* cancel)
{
    std::error_code ec;
    const std::uintmax_t size = std::filesystem::file_size(file, ec);
    if (ec)
        return std::unexpected(Error(std::format("the file '{}' cannot be read: {}", file.generic_string(), ec.message())));
    const std::filesystem::file_time_type time = std::filesystem::last_write_time(file, ec);
    {
        const std::lock_guard<std::mutex> lock(CacheMutex());
        for (const CacheEntry& entry : Cache())
        {
            if (entry.path == file && entry.size == size && entry.time == time)
                return entry.value;
        }
    }
    std::expected<MameDependencies, Error> read = ReadFile(file, cancel);
    if (!read)
        return std::unexpected(read.error());
    auto value = std::make_shared<const MameDependencies>(std::move(*read));
    const std::lock_guard<std::mutex> lock(CacheMutex());
    std::vector<CacheEntry>& entries = Cache();
    for (auto at = entries.begin(); at != entries.end(); ++at)
    {
        if (at->path == file)
        {
            entries.erase(at);
            break;
        }
    }
    if (entries.size() >= MaxCached)
        entries.erase(entries.begin());
    entries.push_back(CacheEntry{file, size, time, value});
    return value;
}

void MameDependencyReader::ClearCache()
{
    const std::lock_guard<std::mutex> lock(CacheMutex());
    Cache().clear();
}

} // namespace RetroManager
