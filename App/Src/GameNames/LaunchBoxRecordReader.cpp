#include "GameNames/LaunchBoxRecordReader.h"

#include <cstdint>
#include <string_view>

namespace RetroManager
{

namespace
{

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

std::string_view Trim(std::string_view text)
{
    while (!text.empty() && IsSpace(static_cast<unsigned char>(text.front())))
        text.remove_prefix(1);
    while (!text.empty() && IsSpace(static_cast<unsigned char>(text.back())))
        text.remove_suffix(1);
    return text;
}

class Parser
{
public:
    Parser(DatCharReader& input, LaunchBoxRecordSink& sink, const std::atomic<bool>* cancel, std::atomic<std::uint64_t>* bytesRead, std::uint64_t bytesBase)
        : m_in(input), m_sink(sink), m_cancel(cancel), m_bytesRead(bytesRead), m_bytesBase(bytesBase)
    {
    }

    LaunchBoxReadResult Run()
    {
        std::uint32_t counter = 0;
        int c = 0;
        if (m_cancel != nullptr && m_cancel->load())
        {
            m_result.cancelled = true;
            return m_result;
        }
        while ((c = m_in.Get()) >= 0)
        {
            if (c == '<')
            {
                if (!Markup())
                    break;
            }
            else if (m_collecting)
            {
                if (c == '&')
                    ReadEntity();
                else
                    m_text += static_cast<char>(c);
            }
            if ((++counter & 0xFFFFFu) == 0)
            {
                if (m_bytesRead != nullptr)
                    m_bytesRead->store(m_bytesBase + m_in.Position());
                if (m_cancel != nullptr && m_cancel->load())
                {
                    m_result.cancelled = true;
                    return m_result;
                }
            }
        }
        if (c == -2)
            Damage("a block of the file could not be read");
        return m_result;
    }

private:
    void Damage(const char* text)
    {
        if (!m_result.damaged)
        {
            m_result.damaged = true;
            m_result.problem = text;
        }
    }

    // After '&': an entity or a numeric reference, appended to the text (an unknown one is kept as written).
    void ReadEntity()
    {
        std::string name;
        int c = 0;
        while (name.size() < 12 && (c = m_in.Get()) >= 0 && c != ';')
            name += static_cast<char>(c);
        if (c != ';')
        {
            m_text += '&';
            m_text += name;
            return;
        }
        if (name == "amp")
            m_text += '&';
        else if (name == "lt")
            m_text += '<';
        else if (name == "gt")
            m_text += '>';
        else if (name == "quot")
            m_text += '"';
        else if (name == "apos")
            m_text += '\'';
        else if (name.size() > 1 && name[0] == '#')
        {
            const bool hex = name[1] == 'x' || name[1] == 'X';
            std::uint32_t code = 0;
            for (std::size_t i = hex ? 2 : 1; i < name.size(); ++i)
            {
                const char d = name[i];
                const int digit = d >= '0' && d <= '9' ? d - '0' : (hex && d >= 'a' && d <= 'f') ? d - 'a' + 10 : (hex && d >= 'A' && d <= 'F') ? d - 'A' + 10 : -1;
                if (digit < 0)
                {
                    code = 0;
                    break;
                }
                code = code * (hex ? 16 : 10) + static_cast<std::uint32_t>(digit);
            }
            AppendUtf8(m_text, code);
        }
        else
        {
            m_text += '&';
            m_text += name;
            m_text += ';';
        }
    }

    bool SkipUntil(const char* terminator)
    {
        const std::string_view end(terminator);
        std::string tail;
        int c = 0;
        while ((c = m_in.Get()) >= 0)
        {
            tail += static_cast<char>(c);
            if (tail.size() > end.size())
                tail.erase(0, tail.size() - end.size());
            if (tail == end)
                return true;
        }
        return false;
    }

    // After '<'. False when the file ended inside the markup.
    bool Markup()
    {
        int c = m_in.Get();
        if (c < 0)
        {
            Damage("the file ends inside a tag");
            return false;
        }
        if (c == '?')
            return SkipUntil("?>") || Cut();
        if (c == '!')
        {
            if (m_in.Peek() == '-')
                return SkipUntil("-->") || Cut();
            if (m_in.Peek() == '[')
                return CData();
            return SkipUntil(">") || Cut();
        }
        const bool closing = c == '/';
        std::string name;
        if (!closing)
            name += static_cast<char>(c);
        bool selfClosing = false;
        bool inName = true;
        int quote = 0;
        while ((c = m_in.Get()) >= 0)
        {
            if (quote != 0)
            {
                if (c == quote)
                    quote = 0;
                continue;
            }
            if (c == '"' || c == '\'')
                quote = c;
            else if (c == '>')
                break;
            else if (c == '/')
                selfClosing = true;
            else if (IsSpace(c))
                inName = false;
            else
            {
                selfClosing = false;
                if (inName)
                    name += static_cast<char>(c);
            }
        }
        if (c < 0)
            return Cut();
        if (closing)
            EndElement();
        else
        {
            StartElement(name);
            if (selfClosing)
                EndElement();
        }
        return true;
    }

    bool Cut()
    {
        Damage("the file ends inside a tag");
        return false;
    }

    // After "<!": "[CDATA[" text "]]>" is text; anything else is skipped to its '>'.
    bool CData()
    {
        std::string head;
        for (int i = 0; i < 7 && m_in.Peek() >= 0; ++i)
            head += static_cast<char>(m_in.Get());
        if (head != "[CDATA[")
            return SkipUntil(">") || Cut();
        std::string raw;
        int c = 0;
        while ((c = m_in.Get()) >= 0)
        {
            raw += static_cast<char>(c);
            if (raw.size() >= 3 && raw.compare(raw.size() - 3, 3, "]]>") == 0)
            {
                raw.resize(raw.size() - 3);
                break;
            }
        }
        if (c < 0)
            return Cut();
        if (m_collecting)
            m_text += raw;
        return true;
    }

    void StartElement(const std::string& name)
    {
        ++m_depth;
        if (m_depth == 2)
        {
            m_record.type = name;
            m_record.fields.clear();
        }
        else if (m_depth == 3)
        {
            m_field = name;
            m_collecting = m_sink.WantsField(m_record.type, name);
            m_text.clear();
        }
    }

    void EndElement()
    {
        if (m_depth == 3 && m_collecting)
        {
            m_record.fields.emplace_back(m_field, std::string(Trim(m_text)));
            m_collecting = false;
        }
        else if (m_depth == 2)
        {
            ++m_result.records;
            m_sink.OnRecord(m_record);
        }
        if (m_depth > 0)
            --m_depth;
    }

    DatCharReader& m_in;
    LaunchBoxRecordSink& m_sink;
    const std::atomic<bool>* m_cancel;
    std::atomic<std::uint64_t>* m_bytesRead;
    std::uint64_t m_bytesBase;
    LaunchBoxReadResult m_result;
    LaunchBoxRecord m_record;
    std::string m_field;
    std::string m_text;
    int m_depth = 0;
    bool m_collecting = false;
};

} // namespace

LaunchBoxReadResult LaunchBoxRecordReader::Read(DatCharReader& input, LaunchBoxRecordSink& sink, const std::atomic<bool>* cancel,
                                                std::atomic<std::uint64_t>* bytesRead, std::uint64_t bytesBase)
{
    return Parser(input, sink, cancel, bytesRead, bytesBase).Run();
}

} // namespace RetroManager
