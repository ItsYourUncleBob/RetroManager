#pragma once

#include <atomic>
#include <cstdint>

#include "BlockHasher.h"
#include "IByteSink.h"

namespace RetroManager
{

// A sink that feeds a BlockHasher, counts progress (never above `limit`) and stops on the cancel flag.
class HashingSink : public GenericData::IByteSink
{
public:
    HashingSink(const std::atomic<bool>* cancel, std::atomic<std::uint64_t>* bytesDone, std::uint64_t limit, std::uint64_t alreadyReported = 0)
        : m_cancel(cancel), m_bytesDone(bytesDone), m_limit(limit), m_reported(alreadyReported)
    {
    }

    [[nodiscard]] std::expected<void, GenericData::Error> Write(std::span<const std::byte> block) override;

    GenericData::HashResult Result() const { return m_hasher.Result(); }
    // How much progress this sink has added (plus what it was told had been added before).
    std::uint64_t Reported() const { return m_reported; }

private:
    GenericData::BlockHasher m_hasher;
    const std::atomic<bool>* m_cancel;
    std::atomic<std::uint64_t>* m_bytesDone;
    std::uint64_t m_limit;
    std::uint64_t m_reported;
};

} // namespace RetroManager
