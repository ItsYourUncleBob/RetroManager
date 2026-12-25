#include "Identify/DatFileReader.h"

#include "Identify/DatCharReader.h"
#include "Identify/DatClrMameReader.h"
#include "Identify/DatXmlReader.h"

namespace RetroManager
{

DatReadResult DatFileReader::Read(const std::filesystem::path& file, DatEntrySink& sink, const std::atomic<bool>* cancel)
{
    DatCharReader input(file);
    if (!input.IsOpen())
    {
        DatReadResult result;
        result.unreadable = true;
        result.problems.push_back("the file cannot be opened");
        return result;
    }
    return ReadFrom(input, sink, cancel);
}

DatReadResult DatFileReader::ReadText(std::string_view text, DatEntrySink& sink, const std::atomic<bool>* cancel)
{
    DatCharReader input(text);
    return ReadFrom(input, sink, cancel);
}

DatReadResult DatFileReader::ReadFrom(DatCharReader& input, DatEntrySink& sink, const std::atomic<bool>* cancel)
{
    DatReadResult result;
    // A byte order mark and white space come first in some files.
    if (input.Peek() == 0xEF)
    {
        input.Get();
        if (input.Peek() == 0xBB)
        {
            input.Get();
            if (input.Peek() == 0xBF)
                input.Get();
        }
    }
    int c = 0;
    while ((c = input.Peek()) == ' ' || c == '\t' || c == '\r' || c == '\n')
        input.Get();
    if (c == -2)
    {
        result.unreadable = true;
        return result;
    }
    if (c < 0)
        return result;
    if (c == '<')
        DatXmlReader::Read(input, sink, result, cancel);
    else
    {
        DatClrMameReader::Read(input, sink, result, cancel);
        // Text that holds no header and no entry is not a DAT file.
        if (result.entries == 0 && result.headerName.empty())
            result.form = DatReadResult::Form::Unknown;
    }
    return result;
}

} // namespace RetroManager
