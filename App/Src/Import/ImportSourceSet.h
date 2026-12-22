#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "Import/ImportProblem.h"
#include "Import/ImportSourceInfo.h"
#include "Sources/FileSource.h"

namespace RetroManager
{

// The sources of an import opened as read-only FileSource objects, in priority order. Each is opened the first time it is asked for
// (from any thread; once), so a source that no system needs is never opened. A source that cannot be opened (no file, not an image, a
// damaged one) is a problem to report, not a failure of the import: Get returns null for it.
class ImportSourceSet
{
public:
    explicit ImportSourceSet(std::vector<ImportSourceInfo> sources);
    ~ImportSourceSet();
    ImportSourceSet(const ImportSourceSet&) = delete;
    ImportSourceSet& operator=(const ImportSourceSet&) = delete;

    std::size_t Count() const { return m_infos.size(); }
    const ImportSourceInfo& Info(std::size_t index) const { return m_infos.at(index); }

    // The opened source, or null when it cannot be opened (see Problem). Opens on the first call; safe from several threads.
    [[nodiscard]] std::shared_ptr<const FileSource> Get(std::size_t index) const;
    // Why Get gave null (empty when it opened). Opens the source if that has not happened.
    [[nodiscard]] std::string Problem(std::size_t index) const;
    // Opens every source that is read when games are imported (UseInImport), in order.
    void OpenAll() const;
    // The problems of the sources opened so far.
    [[nodiscard]] std::vector<ImportProblem> Problems() const;

    // Opens one source now (no caching): the file of an image or the folder, relative paths already resolved in the info.
    [[nodiscard]] static std::shared_ptr<const FileSource> Open(const ImportSourceInfo& info, std::string& problem);

private:
    struct Slot
    {
        std::once_flag once;
        std::atomic<bool> opened {false};
        std::shared_ptr<const FileSource> source;
        std::string problem;
    };
    Slot& Opened(std::size_t index) const;
    void OpenSlot(Slot& slot, std::size_t index) const;

    std::vector<ImportSourceInfo> m_infos;
    mutable std::vector<std::unique_ptr<Slot>> m_slots;
};

} // namespace RetroManager
