#include "Identify/XmlTagScanner.h"

#include <algorithm>
#include <cstdint>
#include <string>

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

} // namespace

void XmlTagScanner::Run()
{
    std::uint32_t counter = 0;
    int c = 0;
    while ((c = m_in.Get()) >= 0)
    {
        if (c == '<')
        {
            if (!Markup() || m_stopped)
                return;
        }
        else if (std::string* text = m_handler.TextTarget())
        {
            if (c == '&')
                ReadEntity(*text);
            else
                *text += static_cast<char>(c);
        }
        if ((++counter & 0xFFFFu) == 0 && m_cancel != nullptr && m_cancel->load())
        {
            m_handler.OnCancelled();
            return;
        }
    }
    m_handler.OnEndOfInput(c == -2);
}

// After '<'. False when the file ended inside the markup.
bool XmlTagScanner::Markup()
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

bool XmlTagScanner::Cut()
{
    if (m_in.Failed())
        m_handler.OnUnreadable();
    else
        m_handler.OnProblem("the file ends inside a tag");
    return false;
}

// Reads up to and including the terminator; false at the end of the file.
bool XmlTagScanner::SkipUntil(const char* terminator)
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
bool XmlTagScanner::Declaration()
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
        if (std::string* text = m_handler.TextTarget())
            *text += raw;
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

bool XmlTagScanner::EndTag()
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
    m_handler.OnEndTag(name);
    return true;
}

bool XmlTagScanner::StartTag(char first)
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
    if (!m_handler.OnStartElement(name, m_attributes, m_attributeCount, selfClosing))
        m_stopped = true;
    return true;
}

bool XmlTagScanner::ReadAttribute()
{
    if (m_attributeCount == m_attributes.size())
        m_attributes.emplace_back();
    XmlAttribute& attribute = m_attributes[m_attributeCount];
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
void XmlTagScanner::ReadEntity(std::string& into)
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

} // namespace RetroManager
