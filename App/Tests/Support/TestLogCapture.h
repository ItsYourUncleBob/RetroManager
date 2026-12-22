#pragma once

#include <string>
#include <vector>

#include "LogEntry.h"
#include "Log.h"

namespace RetroManagerTests
{

// Collects what is logged while it exists.
class TestLogCapture : public GenericData::ILogSink
{
public:
    TestLogCapture() { GenericData::Log::AddSink(this); }
    ~TestLogCapture() override { GenericData::Log::RemoveSink(this); }
    TestLogCapture(const TestLogCapture&) = delete;
    TestLogCapture& operator=(const TestLogCapture&) = delete;

    void Write(const GenericData::LogEntry& entry) override { m_entries.push_back(entry); }

    const std::vector<GenericData::LogEntry>& Entries() const { return m_entries; }
    // The number of entries of the level whose message contains the text.
    std::size_t Count(GenericData::LogLevel level, const std::string& text) const
    {
        std::size_t count = 0;
        for (const GenericData::LogEntry& entry : m_entries)
        {
            if (entry.level == level && entry.message.find(text) != std::string::npos)
                ++count;
        }
        return count;
    }

private:
    std::vector<GenericData::LogEntry> m_entries;
};

} // namespace RetroManagerTests
