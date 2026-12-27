#include "Scraper/LaunchBox/LaunchBoxDownloader.h"

#include <format>
#include <fstream>

#include "GDHttpProgress.h"
#include "IByteSink.h"
#include "Path.h"
#include "Scraper/LaunchBox/LaunchBoxFiles.h"
#include "ZipReader.h"

namespace RetroManager
{

namespace
{

using GenericData::Error;

constexpr const char* CancelledText = "cancelled";

// Streams one zip entry into a file.
class FileSink final : public GenericData::IByteSink
{
public:
    FileSink(const std::filesystem::path& file, LaunchBoxProgress* progress, std::uint64_t base, std::uint64_t total, const std::atomic<bool>* cancel)
        : m_out(file, std::ios::binary | std::ios::trunc), m_progress(progress), m_base(base), m_total(total), m_cancel(cancel)
    {
    }

    bool IsOpen() const { return m_out.is_open(); }
    std::uint64_t Written() const { return m_written; }
    bool Close()
    {
        m_out.flush();
        const bool good = m_out.good();
        m_out.close();
        return good;
    }

    std::expected<void, Error> Write(std::span<const std::byte> block) override
    {
        if (m_cancel != nullptr && m_cancel->load())
            return std::unexpected(Error(CancelledText));
        m_out.write(reinterpret_cast<const char*>(block.data()), static_cast<std::streamsize>(block.size()));
        if (!m_out)
            return std::unexpected(Error("cannot write the unpacked file (is the disk full?)"));
        m_written += block.size();
        if (m_progress != nullptr)
            m_progress->bytesReceived = m_base + m_written;
        return {};
    }

private:
    std::ofstream m_out;
    LaunchBoxProgress* m_progress;
    std::uint64_t m_base;
    std::uint64_t m_total;
    const std::atomic<bool>* m_cancel;
    std::uint64_t m_written = 0;
};

void RemoveQuietly(const std::filesystem::path& file)
{
    std::error_code ec;
    std::filesystem::remove(file, ec);
}

void RemoveAll(const std::vector<std::filesystem::path>& files)
{
    for (const std::filesystem::path& file : files)
        RemoveQuietly(file);
}

} // namespace

Error LaunchBoxDownloader::CancelledError()
{
    return Error(CancelledText);
}

bool LaunchBoxDownloader::IsCancelled(const Error& error)
{
    return error.Message().ends_with(CancelledText) || GenericData::GDHttpClient::IsCancelled(error);
}

std::expected<std::vector<std::string>, Error> LaunchBoxDownloader::Unpack(const std::filesystem::path& zip, const std::filesystem::path& folder,
                                                                           LaunchBoxProgress* progress, const std::atomic<bool>* cancel)
{
    std::expected<GenericData::ZipReader, Error> reader = GenericData::ZipReader::OpenFile(zip);
    if (!reader)
        return std::unexpected(reader.error().WithContext("the LaunchBox dump is not a usable zip"));

    struct Wanted
    {
        std::string name;
        int index = -1;
        std::uint64_t size = 0;
        bool required = false;
    };
    std::vector<Wanted> wanted = {{LaunchBoxFiles::MetadataFile, -1, 0, true}, {LaunchBoxFiles::MameFile, -1, 0, false}, {LaunchBoxFiles::FilesFile, -1, 0, false}};
    std::uint64_t total = 0;
    std::vector<Wanted> present;
    for (Wanted& item : wanted)
    {
        item.index = reader->Find(item.name);
        if (item.index < 0)
        {
            if (item.required)
                return std::unexpected(Error(std::format("the LaunchBox dump has no {}", item.name)));
            continue;
        }
        const GenericData::ZipEntry& entry = reader->Entries()[static_cast<std::size_t>(item.index)];
        if (entry.isDirectory || !entry.isReadable)
            return std::unexpected(Error(std::format("the {} of the LaunchBox dump cannot be read", item.name)));
        item.size = entry.uncompressedSize;
        total += item.size;
        present.push_back(item);
    }

    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    const std::filesystem::space_info space = std::filesystem::space(folder, ec);
    if (!ec && space.available < total + (16ull << 20))
        return std::unexpected(Error(std::format("not enough free space to unpack the LaunchBox dump: {} MB needed, {} MB free", total >> 20, space.available >> 20)));

    if (progress != nullptr)
        progress->Set(LaunchBoxPhase::Unpacking, 0, total);
    std::vector<std::filesystem::path> parts;
    std::uint64_t base = 0;
    for (const Wanted& item : present)
    {
        const std::filesystem::path part = folder / (item.name + ".part");
        parts.push_back(part);
        FileSink sink(part, progress, base, total, cancel);
        if (!sink.IsOpen())
        {
            RemoveAll(parts);
            return std::unexpected(Error(std::format("cannot write {}", GenericData::Path::ToNativeUtf8(part))));
        }
        std::expected<void, Error> read = reader->ReadEntryTo(static_cast<std::size_t>(item.index), sink);
        const bool closed = sink.Close();
        if (!read)
        {
            RemoveAll(parts);
            return std::unexpected(read.error());
        }
        if (!closed || sink.Written() != item.size)
        {
            RemoveAll(parts);
            return std::unexpected(Error(std::format("{} was not written completely", item.name)));
        }
        base += item.size;
    }

    // All entries are complete and their CRC-32 matched: now the old files are replaced.
    std::vector<std::string> names;
    for (const Wanted& item : present)
    {
        const std::filesystem::path part = folder / (item.name + ".part");
        std::filesystem::rename(part, folder / item.name, ec);
        if (ec)
        {
            RemoveAll(parts);
            return std::unexpected(Error(std::format("cannot replace {}: {}", item.name, ec.message())));
        }
        names.push_back(item.name);
    }
    return names;
}

std::expected<LaunchBoxDownloader::Result, Error> LaunchBoxDownloader::Download(GenericData::GDHttpClient& client, const std::filesystem::path& folder,
                                                                                LaunchBoxProgress* progress, const std::atomic<bool>* cancel,
                                                                                std::string_view url)
{
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    if (!std::filesystem::is_directory(folder))
        return std::unexpected(Error(std::format("cannot create {}", GenericData::Path::ToNativeUtf8(folder))));

    GenericData::GDHttpRequest request;
    request.url = url.empty() ? std::string(LaunchBoxFiles::DumpUrl) : std::string(url);
    request.userAgent = LaunchBoxFiles::UserAgent;
    request.receiveTimeoutMs = 60000;
    const std::filesystem::path zip = folder / "Metadata.download.zip";

    // The client updates the progress record itself (LaunchBoxProgress is one); without one, a local record takes the updates.
    GenericData::GDHttpProgress local;
    if (progress != nullptr)
        progress->Set(LaunchBoxPhase::Downloading);
    std::expected<GenericData::GDHttpResponse, Error> response =
        client.Download(request, zip, progress != nullptr ? static_cast<GenericData::GDHttpProgress*>(progress) : &local, cancel);

    if (!response)
    {
        if (GenericData::GDHttpClient::IsCancelled(response.error()))
            return std::unexpected(CancelledError());
        return std::unexpected(response.error().WithContext("downloading the LaunchBox dump"));
    }
    if (response->status < 200 || response->status > 299)
    {
        RemoveQuietly(zip);
        return std::unexpected(Error(std::format("the LaunchBox server answered HTTP {}", response->status)));
    }
    Result result;
    result.zipBytes = std::filesystem::file_size(zip, ec);
    std::expected<std::vector<std::string>, Error> unpacked = Unpack(zip, folder, progress, cancel);
    RemoveQuietly(zip);
    if (!unpacked)
        return std::unexpected(unpacked.error());
    result.unpacked = std::move(*unpacked);
    if (progress != nullptr)
        progress->Set(LaunchBoxPhase::Done);
    return result;
}

} // namespace RetroManager
