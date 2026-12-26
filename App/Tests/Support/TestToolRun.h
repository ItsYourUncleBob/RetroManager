#pragma once

#include <atomic>
#include <string>
#include <vector>

#include "JsonValue.h"

namespace RetroManagerTests
{

// What a run of RetroImageTool wrote and returned.
struct TestToolResult
{
    int code = -1;
    std::string out;
    std::string err;
    // The lines of `out` that parsed as JSON, in order; `allJson` is false when a non-empty line did not.
    std::vector<GenericData::JsonValue> lines;
    bool allJson = true;

    // The line with the key (the first, or the one at `index` counting only lines that have the key), or null.
    const GenericData::JsonValue* WithKey(const std::string& key, std::size_t index = 0) const;
    // The lines that have the key.
    std::vector<const GenericData::JsonValue*> AllWithKey(const std::string& key) const;
    // The line of the file or entry with this path (key "path"), or null.
    const GenericData::JsonValue* ForPath(const std::string& path) const;
    // The "summary" object, or null.
    const GenericData::JsonValue* Summary() const;
    // Number of the summary's field, -1 when absent.
    long long SummaryNumber(const std::string& field) const;

    static std::string Text(const GenericData::JsonValue& line, const std::string& key);
    static long long Number(const GenericData::JsonValue& line, const std::string& key);
};

// Runs RetroImageTool for the tests: in this process on string streams (the whole of the program but its console), or as the built
// program in a process of its own.
class TestToolRun
{
public:
    TestToolRun() = delete;

    // `--quiet` is added unless the arguments have it. `input` is standard input.
    static TestToolResult Run(std::vector<std::string> arguments, const std::string& input = {}, const std::atomic<bool>* cancel = nullptr);
    // The built RetroImageTool.exe; standard output and error are captured separately. `exe` overrides the program.
    static TestToolResult RunProcess(const std::vector<std::string>& arguments, const std::string& input = {}, const std::string& exe = {});

    // Fills `lines` and `allJson` from `out`.
    static void ParseLines(TestToolResult& result);
};

} // namespace RetroManagerTests
