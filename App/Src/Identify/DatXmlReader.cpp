#include "Identify/DatXmlReader.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "Identify/DatHash.h"
#include "StringUtil.h"

namespace RetroManager
{

namespace
{

constexpr std::size_t MaxProblems = 5;

void AppendUtf8(std::string& text, std::uint32_t code)
{
    if (code < 0x80)
        text += static_cast<char>(code);
    else if (code < 0x800)
    {
        text += static_cast<char>(0xC0 | (code >> 6));
        text += static_cast<char>(0x80 | (code & 0x3F));
    }
    else if (code < 0x10000)
    {
        text += static_cast<char>(0xE0 | (code >> 12));
        text += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
        text += static_cast<char>(0x80 | (code & 0x3F));
    }
    else if (code <= 0x10FFFF)
    {
        text += static_cast<char>(0xF0 | (code >> 18));
        text += static_cast<char>(0x80 | ((code >> 12) & 0x3F));
        text += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
        text += static_cast<char>(0x80 | (code & 0x3F));
    }
}

bool IsSpace(int c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

bool IsKnownRoot(std::string_view name)
{
    return name == "datafile" || name == "mame" || name == "mess" || name == "softwarelist" || name == "softwarelists";
}

bool IsEntryName(std::string_view name)
{
    return name == "game" || name == "machine" || name == "software" || name == "resource";
}

// One read of a file.
class Parser
{
public:
    Parser(DatCharReader& input, DatEntrySink& sink, DatReadResult& result, const std::atomic<bool>* cancel)
        : m_in(input), m_sink(sink), m_result(result), m_cancel(cancel)
    {
    }

    void Run()
    {
        std::uint32_t counter = 0;
        int c = 0;
        while ((c = m_in.Get()) >= 0)
        {
            if (c == '<')
            {
                if (!Markup() || m_stop)
                    return;
            }
            else if (m_collecting)
            {
                if (c == '&')
                    ReadEntity(m_text);
                else
                    m_text += static_cast<char>(c);
            }
            if ((++counter & 0xFFFFu) == 0 && m_cancel != nullptr && m_cancel->load())
            {
                m_result.cancelled = true;
                return;
            }
        }
        if (c == -2)
            m_result.unreadable = true;
        else if (m_haveRoot && !m_stack.empty())
            Problem("the file ends inside the element '" + m_stack.back() + "'");
    }

private:
    struct Attribute
    {
        std::string name;
        std::string value;
    };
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

    // After '<'. False when the file ended inside the markup.
    bool Markup()
    {
        const int c = m_in.Get();
        if (c < 0)
            return Cut();
        if (c == '!')
            return Declaration();
        if (c == '?')
            return SkipUntil("?>") || Cut();
        if (c == '/')
            return EndTag();
        return StartTag(static_cast<char>(c));
    }

    bool Cut()
    {
        if (m_in.Failed())
            m_result.unreadable = true;
        else
            Problem("the file ends inside a tag");
        return false;
    }

    // Reads up to and including the terminator; false at the end of the file.
    bool SkipUntil(const char* terminator)
    {
        const std::size_t length = std::char_traits<char>::length(terminator);
        std::size_t matched = 0;
        int c = 0;
        while ((c = m_in.Get()) >= 0)
        {
            // The longest end of (what matched so far + c) that starts the terminator.
            const std::string seen = std::string(terminator, matched) + static_cast<char>(c);
            matched = std::min(seen.size(), length);
            while (matched > 0 && seen.compare(seen.size() - matched, matched, terminator, matched) != 0)
                --matched;
            if (matched == length)
                return true;
        }
        return false;
    }

    // After "<!": a comment, CDATA or a DOCTYPE.
    bool Declaration()
    {
        const int c = m_in.Peek();
        if (c == '-')
            return SkipUntil("-->") || Cut();
        if (c == '[')
        {
            // <![CDATA[ ... ]]>: its text is text.
            std::string head;
            for (int i = 0; i < 7 && m_in.Peek() >= 0; ++i)
                head += static_cast<char>(m_in.Get());
            if (head != "[CDATA[")
                return SkipUntil(">") || Cut();
            std::string raw;
            int ch = 0;
            while ((ch = m_in.Get()) >= 0)
            {
                raw += static_cast<char>(ch);
                if (raw.size() >= 3 && raw.compare(raw.size() - 3, 3, "]]>") == 0)
                {
                    raw.resize(raw.size() - 3);
                    break;
                }
            }
            if (ch < 0)
                return Cut();
            if (m_collecting)
                m_text += raw;
            return true;
        }
        // <!DOCTYPE name [ internal subset ]>: skip to the '>' outside the brackets and quotes.
        int depth = 0;
        int quote = 0;
        int ch = 0;
        while ((ch = m_in.Get()) >= 0)
        {
            if (quote != 0)
            {
                if (ch == quote)
                    quote = 0;
            }
            else if (ch == '"' || ch == '\'')
                quote = ch;
            else if (ch == '[')
                ++depth;
            else if (ch == ']')
                --depth;
            else if (ch == '>' && depth <= 0)
                return true;
        }
        return Cut();
    }

    bool EndTag()
    {
        std::string name;
        int c = 0;
        while ((c = m_in.Get()) >= 0 && c != '>')
        {
            if (!IsSpace(c))
                name += static_cast<char>(c);
        }
        if (c < 0)
            return Cut();
        EndElement(name);
        return true;
    }

    bool StartTag(char first)
    {
        std::string name(1, first);
        int c = 0;
        while ((c = m_in.Peek()) >= 0 && !IsSpace(c) && c != '/' && c != '>')
            name += static_cast<char>(m_in.Get());
        m_attributeCount = 0;
        bool selfClosing = false;
        for (;;)
        {
            while ((c = m_in.Peek()) >= 0 && IsSpace(c))
                m_in.Get();
            if (c < 0)
                return Cut();
            if (c == '>')
            {
                m_in.Get();
                break;
            }
            if (c == '/')
            {
                m_in.Get();
                if (m_in.Peek() == '>')
                {
                    m_in.Get();
                    selfClosing = true;
                    break;
                }
                continue;
            }
            if (!ReadAttribute())
                return Cut();
        }
        StartElement(name, selfClosing);
        return true;
    }

    bool ReadAttribute()
    {
        if (m_attributeCount == m_attributes.size())
            m_attributes.emplace_back();
        Attribute& attribute = m_attributes[m_attributeCount];
        attribute.name.clear();
        attribute.value.clear();
        int c = 0;
        while ((c = m_in.Peek()) >= 0 && !IsSpace(c) && c != '=' && c != '>' && c != '/')
            attribute.name += static_cast<char>(m_in.Get());
        while ((c = m_in.Peek()) >= 0 && IsSpace(c))
            m_in.Get();
        if (c == '=')
        {
            m_in.Get();
            while ((c = m_in.Peek()) >= 0 && IsSpace(c))
                m_in.Get();
            if (c == '"' || c == '\'')
            {
                const int quote = m_in.Get();
                while ((c = m_in.Get()) >= 0 && c != quote)
                {
                    if (c == '&')
                        ReadEntity(attribute.value);
                    else
                        attribute.value += static_cast<char>(c);
                }
                if (c < 0)
                    return false;
            }
            else
            {
                // Not valid XML, but harmless to take: a bare value up to white space or the end of the tag.
                while ((c = m_in.Peek()) >= 0 && !IsSpace(c) && c != '>')
                    attribute.value += static_cast<char>(m_in.Get());
            }
        }
        if (attribute.name.empty())
        {
            // A stray character (for example a lone quote): drop it so that the loop moves on.
            m_in.Get();
            return true;
        }
        ++m_attributeCount;
        return true;
    }

    // After '&': appends the character the reference stands for, or the text as it is.
    void ReadEntity(std::string& into)
    {
        std::string name;
        int c = 0;
        while (name.size() < 12 && (c = m_in.Peek()) >= 0 && c != ';' && c != '<' && c != '&' && !IsSpace(c))
            name += static_cast<char>(m_in.Get());
        if (m_in.Peek() != ';')
        {
            into += '&';
            into += name;
            return;
        }
        m_in.Get();
        if (name == "amp")
            into += '&';
        else if (name == "lt")
            into += '<';
        else if (name == "gt")
            into += '>';
        else if (name == "quot")
            into += '"';
        else if (name == "apos")
            into += '\'';
        else if (name.size() > 1 && name[0] == '#')
        {
            const bool hex = name[1] == 'x' || name[1] == 'X';
            std::uint32_t code = 0;
            bool valid = name.size() > (hex ? 2u : 1u);
            for (std::size_t i = hex ? 2 : 1; i < name.size() && valid; ++i)
            {
                const char d = name[i];
                const int digit = d >= '0' && d <= '9' ? d - '0' : (hex && d >= 'a' && d <= 'f') ? d - 'a' + 10 : (hex && d >= 'A' && d <= 'F') ? d - 'A' + 10 : -1;
                if (digit < 0)
                    valid = false;
                else
                    code = code * (hex ? 16u : 10u) + static_cast<std::uint32_t>(digit);
            }
            if (valid && code != 0)
                AppendUtf8(into, code);
            else
                into += "&" + name + ";";
        }
        else
            into += "&" + name + ";";
    }

    const std::string* AttributeValue(std::string_view name) const
    {
        for (std::size_t i = 0; i < m_attributeCount; ++i)
        {
            if (m_attributes[i].name == name)
                return &m_attributes[i].value;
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
            if (const std::string* value = AttributeValue("name"))
                m_entry.name = *value;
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
            const Attribute& attribute = m_attributes[i];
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
    std::vector<Attribute> m_attributes;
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
