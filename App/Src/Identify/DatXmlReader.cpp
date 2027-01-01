#include "Identify/DatXmlReader.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "Identify/DatHash.h"
#include "Identify/XmlTagScanner.h"
#include "StringUtil.h"

namespace RetroManager
{

namespace
{

constexpr std::size_t MaxProblems = 5;

bool IsKnownRoot(std::string_view name)
{
    return name == "datafile" || name == "mame" || name == "mess" || name == "softwarelist" || name == "softwarelists";
}

bool IsEntryName(std::string_view name)
{
    return name == "game" || name == "machine" || name == "software" || name == "resource";
}

// One read of a file: the scanner's handler.
class Parser : public XmlTagHandler
{
public:
    Parser(DatCharReader& input, DatEntrySink& sink, DatReadResult& result, const std::atomic<bool>* cancel)
        : m_in(input), m_sink(sink), m_result(result), m_cancel(cancel)
    {
    }

    void Run()
    {
        XmlTagScanner scanner(m_in, *this, m_cancel);
        scanner.Run();
    }

    bool OnStartElement(const std::string& name, const std::vector<XmlAttribute>& attributes, std::size_t count, bool selfClosing) override
    {
        m_attributes = &attributes;
        m_attributeCount = count;
        StartElement(name, selfClosing);
        return !m_stop;
    }
    void OnEndTag(const std::string& name) override { EndElement(name); }
    std::string* TextTarget() override { return m_collecting ? &m_text : nullptr; }
    void OnProblem(const std::string& text) override { Problem(text); }
    void OnUnreadable() override { m_result.unreadable = true; }
    void OnCancelled() override { m_result.cancelled = true; }
    void OnEndOfInput(bool readFailed) override
    {
        if (readFailed)
            m_result.unreadable = true;
        else if (m_haveRoot && !m_stack.empty())
            Problem("the file ends inside the element '" + m_stack.back() + "'");
    }

private:
    enum class Target
    {
        None,
        HeaderName,
        Description
    };

    void Problem(const std::string& text)
    {
        ++m_result.malformed;
        if (m_result.problems.size() < MaxProblems)
            m_result.problems.push_back(text + " (near byte " + std::to_string(m_in.Position()) + ")");
    }

    const std::string* AttributeValue(std::string_view name) const
    {
        for (std::size_t i = 0; i < m_attributeCount; ++i)
        {
            if ((*m_attributes)[i].name == name)
                return &(*m_attributes)[i].value;
        }
        return nullptr;
    }

    void StartElement(const std::string& name, bool selfClosing)
    {
        if (!m_haveRoot)
        {
            m_haveRoot = true;
            if (!IsKnownRoot(name))
            {
                m_stop = true; // another XML document: not a DAT
                return;
            }
            m_result.form = DatReadResult::Form::LogiqxXml;
        }
        const std::string parent = m_stack.empty() ? std::string() : m_stack.back();
        m_stack.push_back(name);
        const std::size_t depth = m_stack.size();
        if (m_inEntry)
        {
            if (name == "rom")
                AddRom();
            else if (name == "description" && depth == m_entryDepth + 1)
                StartCollect(Target::Description, depth);
        }
        else if (IsEntryName(name) && depth > 1)
        {
            m_inEntry = true;
            m_entryDepth = depth;
            m_entry.name.clear();
            m_entry.description.clear();
            m_entry.roms.clear();
            m_entry.cloneOf.clear();
            if (const std::string* value = AttributeValue("name"))
                m_entry.name = *value;
            if (const std::string* value = AttributeValue("cloneof"))
                m_entry.cloneOf = *value;
        }
        else if (name == "name" && parent == "header")
            StartCollect(Target::HeaderName, depth);
        if (selfClosing)
            EndElement(name);
    }

    void StartCollect(Target target, std::size_t depth)
    {
        m_target = target;
        m_targetDepth = depth;
        m_collecting = true;
        m_text.clear();
    }

    void AddRom()
    {
        DatRom rom;
        for (std::size_t i = 0; i < m_attributeCount; ++i)
        {
            const XmlAttribute& attribute = (*m_attributes)[i];
            if (attribute.name == "name")
                rom.name = attribute.value;
            else if (attribute.name == "size")
                rom.size = DatHash::Size(attribute.value);
            else if (attribute.name == "crc" || attribute.name == "crc32")
                rom.crc32 = DatHash::Crc32(attribute.value);
            else if (attribute.name == "md5")
                rom.md5 = DatHash::Md5(attribute.value);
            else if (attribute.name == "sha1")
                rom.sha1 = DatHash::Sha1(attribute.value);
        }
        m_entry.roms.push_back(std::move(rom));
    }

    void EndElement(const std::string& name)
    {
        // The matching open element (normally the top; a missing end tag closes what is above it).
        std::size_t found = m_stack.size();
        for (std::size_t i = m_stack.size(); i > 0; --i)
        {
            if (m_stack[i - 1] == name)
            {
                found = i - 1;
                break;
            }
        }
        if (found == m_stack.size())
        {
            Problem("the end tag </" + name + "> has no start tag");
            return;
        }
        if (found + 1 != m_stack.size())
            Problem("the element '" + m_stack.back() + "' is not closed");
        while (m_stack.size() > found)
        {
            const std::size_t depth = m_stack.size();
            if (m_collecting && depth == m_targetDepth)
                FinishCollect();
            if (m_inEntry && depth == m_entryDepth)
                EndEntry();
            m_stack.pop_back();
        }
    }

    void FinishCollect()
    {
        const std::string text(GenericData::StringUtil::Trim(m_text));
        if (m_target == Target::HeaderName && !m_headerSent && !text.empty())
        {
            m_headerSent = true;
            m_result.headerName = text;
            m_sink.OnHeader(text);
        }
        else if (m_target == Target::Description && m_inEntry)
            m_entry.description = text;
        m_collecting = false;
        m_target = Target::None;
    }

    void EndEntry()
    {
        m_inEntry = false;
        if (m_entry.name.empty())
        {
            Problem("an entry has no name");
            return;
        }
        ++m_result.entries;
        m_result.roms += m_entry.roms.size();
        m_sink.OnEntry(m_entry);
    }
    DatCharReader& m_in;
    DatEntrySink& m_sink;
    DatReadResult& m_result;
    const std::atomic<bool>* m_cancel;
    const std::vector<XmlAttribute>* m_attributes = nullptr;
    std::size_t m_attributeCount = 0;
    std::vector<std::string> m_stack;
    DatEntry m_entry;
    std::string m_text;
    Target m_target = Target::None;
    std::size_t m_targetDepth = 0;
    std::size_t m_entryDepth = 0;
    bool m_haveRoot = false;
    bool m_stop = false;
    bool m_inEntry = false;
    bool m_collecting = false;
    bool m_headerSent = false;
};

} // namespace

void DatXmlReader::Read(DatCharReader& input, DatEntrySink& sink, DatReadResult& result, const std::atomic<bool>* cancel)
{
    Parser parser(input, sink, result, cancel);
    parser.Run();
}

} // namespace RetroManager
