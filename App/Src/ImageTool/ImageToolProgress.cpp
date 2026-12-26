#include "ImageTool/ImageToolProgress.h"

#include <format>
#include <ostream>

namespace RetroManager
{

namespace
{

std::string Megabytes(std::uint64_t bytes)
{
    if (bytes >= 1024ull * 1024 * 1024)
        return std::format("{:.2f} GB", static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0));
    return std::format("{:.1f} MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
}

} // namespace

ImageToolProgress::ImageToolProgress(ImageToolContext& context, std::uint64_t filesTotal, std::uint64_t bytesTotal)
    : m_context(context), m_filesTotal(filesTotal), m_bytesTotal(bytesTotal)
{
    if (!context.quiet)
        m_thread = std::thread(&ImageToolProgress::Run, this);
}

ImageToolProgress::~ImageToolProgress()
{
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        m_stop = true;
    }
    m_wake.notify_all();
    if (m_thread.joinable())
        m_thread.join();
}

void ImageToolProgress::SetTotals(std::uint64_t filesTotal, std::uint64_t bytesTotal)
{
    m_filesTotal = filesTotal;
    m_bytesTotal = bytesTotal;
}

std::string ImageToolProgress::FormatLine(std::uint64_t filesDone, std::uint64_t filesTotal, std::uint64_t bytesDone, std::uint64_t bytesTotal,
                                          double megabytesPerSecond)
{
    std::string line = "progress: ";
    line += filesTotal != 0 ? std::format("{}/{} files", filesDone, filesTotal) : std::format("{} files", filesDone);
    line += ", " + Megabytes(bytesDone);
    if (bytesTotal != 0)
        line += " of " + Megabytes(bytesTotal);
    line += std::format(", {:.1f} MB/s", megabytesPerSecond);
    return line;
}

void ImageToolProgress::Run()
{
    using Clock = std::chrono::steady_clock;
    Clock::time_point lastTime = Clock::now();
    std::uint64_t lastBytes = 0;
    std::unique_lock<std::mutex> lock(m_mutex);
    while (!m_stop)
    {
        const Clock::time_point deadline = lastTime + std::chrono::seconds(1);
        while (!m_stop && Clock::now() < deadline)
            m_wake.wait_until(lock, deadline);
        if (m_stop)
            break;
        const Clock::time_point now = Clock::now();
        const std::uint64_t bytes = m_bytesDone.load();
        const double seconds = std::chrono::duration<double>(now - lastTime).count();
        const double rate = seconds > 0 ? static_cast<double>(bytes - lastBytes) / (1024.0 * 1024.0) / seconds : 0.0;
        lastTime = now;
        lastBytes = bytes;
        const std::string line = FormatLine(m_filesDone.load(), m_filesTotal.load(), bytes, m_bytesTotal.load(), rate);
        const std::lock_guard<std::mutex> errLock(m_context.errMutex);
        m_context.err << line << '\n';
        m_context.err.flush();
    }
}

} // namespace RetroManager
