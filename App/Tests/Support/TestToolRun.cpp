#include "Support/TestToolRun.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>

#include "ImageTool/ImageToolContext.h"
#include "ImageTool/ImageToolRunner.h"
#include "JsonParser.h"
#include "Path.h"
#include "StringUtil.h"
#include "Support/TestFolder.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace RetroManagerTests
{

using GenericData::JsonValue;

const JsonValue* TestToolResult::WithKey(const std::string& key, std::size_t index) const
{
    for (const JsonValue& line : lines)
    {
        if (line.Find(key) != nullptr && index-- == 0)
            return &line;
    }
    return nullptr;
}

std::vector<const JsonValue*> TestToolResult::AllWithKey(const std::string& key) const
{
    std::vector<const JsonValue*> found;
    for (const JsonValue& line : lines)
    {
        if (line.Find(key) != nullptr)
            found.push_back(&line);
    }
    return found;
}

const JsonValue* TestToolResult::ForPath(const std::string& path) const
{
    for (const JsonValue& line : lines)
    {
        const JsonValue* value = line.Find("path");
        if (value != nullptr && value->IsString() && value->AsString() == path)
            return &line;
    }
    return nullptr;
}

const JsonValue* TestToolResult::Summary() const
{
    const JsonValue* line = WithKey("summary");
    return line != nullptr ? line->Find("summary") : nullptr;
}

long long TestToolResult::SummaryNumber(const std::string& field) const
{
    const JsonValue* summary = Summary();
    return summary != nullptr ? Number(*summary, field) : -1;
}

std::string TestToolResult::Text(const JsonValue& line, const std::string& key)
{
    const JsonValue* value = line.Find(key);
    return value != nullptr && value->IsString() ? std::string(value->AsString()) : std::string();
}

long long TestToolResult::Number(const JsonValue& line, const std::string& key)
{
    const JsonValue* value = line.Find(key);
    if (value == nullptr || !value->IsNumber())
        return -1;
    const auto integer = value->ToInt64();
    return integer ? *integer : -2;
}

void TestToolRun::ParseLines(TestToolResult& result)
{
    result.lines.clear();
    result.allJson = true;
    std::istringstream stream(result.out);
    std::string line;
    while (std::getline(stream, line))
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty())
            continue;
        auto parsed = GenericData::JsonParser::Parse(line);
        if (parsed && parsed->IsObject())
            result.lines.push_back(std::move(*parsed));
        else
            result.allJson = false;
    }
}

TestToolResult TestToolRun::Run(std::vector<std::string> arguments, const std::string& input, const std::atomic<bool>* cancel)
{
    if (std::ranges::find(arguments, "--quiet") == arguments.end())
        arguments.push_back("--quiet");
    std::ostringstream out(std::ios::binary);
    std::ostringstream err(std::ios::binary);
    std::istringstream in(input, std::ios::binary);
    RetroManager::ImageToolContext context(out, err, in, cancel);
    TestToolResult result;
    result.code = RetroManager::ImageToolRunner::Run(arguments, context);
    result.out = out.str();
    result.err = err.str();
    ParseLines(result);
    return result;
}

#ifdef _WIN32

namespace
{

std::wstring Quote(const std::string& argument)
{
    const std::wstring wide = GenericData::StringUtil::ToWide(argument);
    std::wstring quoted = L"\"";
    std::size_t backslashes = 0;
    for (const wchar_t c : wide)
    {
        if (c == L'\\')
            ++backslashes;
        else if (c == L'"')
        {
            quoted.append(backslashes * 2 + 1, L'\\');
            quoted += c;
            backslashes = 0;
        }
        else
        {
            quoted.append(backslashes, L'\\');
            quoted += c;
            backslashes = 0;
        }
    }
    quoted.append(backslashes * 2, L'\\');
    quoted += L'"';
    return quoted;
}

HANDLE OpenInheritable(const std::filesystem::path& path, bool write)
{
    SECURITY_ATTRIBUTES attributes{};
    attributes.nLength = sizeof(attributes);
    attributes.bInheritHandle = TRUE;
    return CreateFileW(path.c_str(), write ? GENERIC_WRITE : GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &attributes,
                       write ? CREATE_ALWAYS : OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
}

std::string ReadWhole(const std::filesystem::path& path)
{
    std::ifstream stream(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
}

} // namespace

TestToolResult TestToolRun::RunProcess(const std::vector<std::string>& arguments, const std::string& input, const std::string& exe)
{
    static int counter = 0;
    TestFolder folder("ToolProcess" + std::to_string(++counter));
    const std::filesystem::path outFile = folder.Path() / "out.bin";
    const std::filesystem::path errFile = folder.Path() / "err.bin";
    const std::filesystem::path inFile = folder.Path() / "in.bin";
    {
        std::ofstream stream(inFile, std::ios::binary);
        stream.write(input.data(), static_cast<std::streamsize>(input.size()));
    }
    const std::string program = exe.empty() ? std::string(RETRO_IMAGE_TOOL_EXE) : exe;
    std::wstring command = Quote(program);
    for (const std::string& argument : arguments)
        command += L" " + Quote(argument);

    HANDLE hOut = OpenInheritable(outFile, true);
    HANDLE hErr = OpenInheritable(errFile, true);
    HANDLE hIn = OpenInheritable(inFile, false);
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = hIn;
    startup.hStdOutput = hOut;
    startup.hStdError = hErr;
    PROCESS_INFORMATION process{};
    std::vector<wchar_t> mutableCommand(command.begin(), command.end());
    mutableCommand.push_back(0);
    const BOOL started = CreateProcessW(nullptr, mutableCommand.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process);
    CloseHandle(hIn);
    CloseHandle(hOut);
    CloseHandle(hErr);
    if (!started)
        throw std::runtime_error("cannot start " + program);
    TestToolResult result;
    if (WaitForSingleObject(process.hProcess, 120000) != WAIT_OBJECT_0)
    {
        TerminateProcess(process.hProcess, 99);
        WaitForSingleObject(process.hProcess, 5000);
    }
    DWORD code = 99;
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hProcess);
    CloseHandle(process.hThread);
    result.code = static_cast<int>(code);
    result.out = ReadWhole(outFile);
    result.err = ReadWhole(errFile);
    ParseLines(result);
    return result;
}

#else

TestToolResult TestToolRun::RunProcess(const std::vector<std::string>&, const std::string&, const std::string&)
{
    throw std::runtime_error("running the program as a process is only done on Windows");
}

#endif

} // namespace RetroManagerTests
