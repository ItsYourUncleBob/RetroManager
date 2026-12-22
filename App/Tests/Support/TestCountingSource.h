#pragma once

#include <atomic>
#include <memory>

#include "Sources/FileSource.h"

namespace RetroManagerTests
{

// Passes everything to another source and counts how many files were opened, so that a test can show that nothing was read.
class TestCountingSource : public RetroManager::FileSource
{
public:
    explicit TestCountingSource(std::shared_ptr<RetroManager::FileSource> inner) : m_inner(std::move(inner)) {}

    int OpenCount() const { return m_opens.load(); }

    std::string Describe() const override { return m_inner->Describe(); }
    std::string SystemDirectory(std::string_view systemId) const override { return m_inner->SystemDirectory(systemId); }
    std::expected<RetroManager::FileEntry, GenericData::Error> Stat(std::string_view sharePath) const override { return m_inner->Stat(sharePath); }
    std::expected<std::vector<RetroManager::FileEntry>, GenericData::Error> ListDirectory(std::string_view sharePath) const override
    {
        return m_inner->ListDirectory(sharePath);
    }
    std::expected<std::unique_ptr<GenericData::IReadSource>, GenericData::Error> OpenFile(std::string_view sharePath) const override
    {
        ++m_opens;
        return m_inner->OpenFile(sharePath);
    }

private:
    std::shared_ptr<RetroManager::FileSource> m_inner;
    mutable std::atomic<int> m_opens {0};
};

} // namespace RetroManagerTests
