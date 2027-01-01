#include "Identify/DatClrMameReader.h"

#include <string>
#include <string_view>

#include "Identify/DatHash.h"
#include "StringUtil.h"

namespace RetroManager
{

namespace
{

constexpr std::size_t MaxProblems = 5;

bool IsSpace(int c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

struct Token
{
    enum class Kind
    {
        End,
        Open,
        Close,
        Word,
        Text
    };
    Kind kind = Kind::End;
    std::string text;
};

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
        Token key;
        while (!m_stop && Next(key))
        {
            if (key.kind == Token::Kind::Close)
            {
                Problem("a ')' closes nothing");
                continue;
            }
            if (key.kind != Token::Kind::Word && key.kind != Token::Kind::Text)
            {
                Problem("a '(' without a name before it");
                SkipBlock();
                continue;
            }
            Token open;
            if (!Next(open))
                break;
            if (open.kind != Token::Kind::Open)
            {
                // A word that is not followed by a block: not part of any entry. Look at what came instead.
                Push(std::move(open));
                continue;
            }
            const std::string name = GenericData::StringUtil::ToLowerAscii(key.text);
            if (name == "clrmamepro" || name == "header")
                ReadHeader();
            else if (name == "game" || name == "machine" || name == "resource")
                ReadEntry();
            else
                SkipBlock();
        }
        if (m_unreadable)
            m_result.unreadable = true;
    }

private:
    void Problem(const std::string& text)
    {
        ++m_result.malformed;
        if (m_result.problems.size() < MaxProblems)
            m_result.problems.push_back(text + " (near byte " + std::to_string(m_in.Position()) + ")");
    }

    void Push(Token token)
    {
        m_pushed = std::move(token);
        m_hasPushed = true;
    }

    // The next token; false at the end of the file (the token is End).
    bool Next(Token& token)
    {
        if (m_hasPushed)
        {
            token = std::move(m_pushed);
            m_hasPushed = false;
            return true;
        }
        token.text.clear();
        int c = 0;
        while ((c = m_in.Peek()) >= 0 && IsSpace(c))
            m_in.Get();
        if ((++m_counter & 0x3FFFu) == 0 && m_cancel != nullptr && m_cancel->load())
        {
            m_result.cancelled = true;
            m_stop = true;
            token.kind = Token::Kind::End;
            return false;
        }
        if (c < 0)
        {
            if (c == -2)
                m_unreadable = true;
            token.kind = Token::Kind::End;
            return false;
        }
        m_in.Get();
        if (c == '(')
        {
            token.kind = Token::Kind::Open;
            return true;
        }
        if (c == ')')
        {
            token.kind = Token::Kind::Close;
            return true;
        }
        if (c == '"')
        {
            token.kind = Token::Kind::Text;
            int d = 0;
            while ((d = m_in.Get()) >= 0 && d != '"')
            {
                if (d == '\\')
                {
                    const int escaped = m_in.Peek();
                    if (escaped == '"' || escaped == '\\')
                        d = m_in.Get();
                }
                token.text += static_cast<char>(d);
            }
            if (d < 0)
                Problem("a quoted text is not closed");
            return true;
        }
        token.kind = Token::Kind::Word;
        token.text += static_cast<char>(c);
        while ((c = m_in.Peek()) >= 0 && !IsSpace(c) && c != '(' && c != ')')
            token.text += static_cast<char>(m_in.Get());
        return true;
    }

    // After an Open: reads to the matching Close. False when the file ends first.
    bool SkipBlock()
    {
        int depth = 1;
        Token token;
        while (depth > 0 && Next(token))
        {
            if (token.kind == Token::Kind::Open)
                ++depth;
            else if (token.kind == Token::Kind::Close)
                --depth;
        }
        return depth == 0;
    }

    void ReadHeader()
    {
        Token key;
        Token value;
        while (Next(key))
        {
            if (key.kind == Token::Kind::Close)
                return;
            if (key.kind == Token::Kind::Open)
            {
                SkipBlock();
                continue;
            }
            if (!Next(value))
                return;
            if (value.kind == Token::Kind::Open)
            {
                SkipBlock();
                continue;
            }
            if (value.kind == Token::Kind::Close)
                return;
            if (!m_headerSent && GenericData::StringUtil::ToLowerAscii(key.text) == "name" && !value.text.empty())
            {
                m_headerSent = true;
                m_result.headerName = value.text;
                m_sink.OnHeader(value.text);
            }
        }
        Problem("the file ends inside the header");
    }

    void ReadEntry()
    {
        DatEntry entry;
        Token key;
        Token value;
        bool closed = false;
        while (Next(key))
        {
            if (key.kind == Token::Kind::Close)
            {
                closed = true;
                break;
            }
            if (key.kind == Token::Kind::Open)
            {
                if (!SkipBlock())
                    break;
                continue;
            }
            if (!Next(value))
                break;
            if (value.kind == Token::Kind::Close)
            {
                closed = true;
                break;
            }
            const std::string name = GenericData::StringUtil::ToLowerAscii(key.text);
            if (value.kind == Token::Kind::Open)
            {
                if (name == "rom")
                {
                    if (!ReadRom(entry))
                        break;
                }
                else if (!SkipBlock())
                    break;
                continue;
            }
            if (name == "name")
                entry.name = value.text;
            else if (name == "description")
                entry.description = value.text;
            else if (name == "cloneof")
                entry.cloneOf = value.text;
        }
        if (!closed)
        {
            if (!m_stop)
                Problem("the file ends inside an entry");
            return;
        }
        if (entry.name.empty())
        {
            Problem("an entry has no name");
            return;
        }
        ++m_result.entries;
        m_result.roms += entry.roms.size();
        m_sink.OnEntry(entry);
    }

    // After "rom (": false when the file ends inside.
    bool ReadRom(DatEntry& entry)
    {
        DatRom rom;
        Token key;
        Token value;
        while (Next(key))
        {
            if (key.kind == Token::Kind::Close)
            {
                entry.roms.push_back(std::move(rom));
                return true;
            }
            if (key.kind == Token::Kind::Open)
            {
                if (!SkipBlock())
                    return false;
                continue;
            }
            if (!Next(value))
                return false;
            if (value.kind == Token::Kind::Close)
            {
                entry.roms.push_back(std::move(rom));
                return true;
            }
            if (value.kind == Token::Kind::Open)
            {
                if (!SkipBlock())
                    return false;
                continue;
            }
            const std::string name = GenericData::StringUtil::ToLowerAscii(key.text);
            if (name == "name")
                rom.name = value.text;
            else if (name == "size")
                rom.size = DatHash::Size(value.text);
            else if (name == "crc" || name == "crc32")
                rom.crc32 = DatHash::Crc32(value.text);
            else if (name == "md5")
                rom.md5 = DatHash::Md5(value.text);
            else if (name == "sha1")
                rom.sha1 = DatHash::Sha1(value.text);
        }
        return false;
    }

    DatCharReader& m_in;
    DatEntrySink& m_sink;
    DatReadResult& m_result;
    const std::atomic<bool>* m_cancel;
    Token m_pushed;
    bool m_hasPushed = false;
    bool m_headerSent = false;
    bool m_stop = false;
    bool m_unreadable = false;
    std::uint32_t m_counter = 0;
};

} // namespace

void DatClrMameReader::Read(DatCharReader& input, DatEntrySink& sink, DatReadResult& result, const std::atomic<bool>* cancel)
{
    result.form = DatReadResult::Form::ClrMamePro;
    Parser parser(input, sink, result, cancel);
    parser.Run();
}

} // namespace RetroManager
