#pragma once

#include <atomic>
#include <expected>
#include <filesystem>
#include <memory>
#include <string_view>

#include "Bios/MameDependencies.h"
#include "Error.h"

namespace RetroManager
{

// Reads the dependencies of MAME machines from the output of `mame -listxml` (250 MB or more): a stream through the tokenizer of the DAT
// readers (XmlTagScanner), never a document in memory. Per <machine name="...">: isbios, isdevice, runnable, romof, whether it has a <rom> that is not a
// nodump, whether it has a <disk> that is not a nodump, and its <device_ref name="..."> list; the devices kept for a machine are those that
// have ROMs of their own.
//
// A MAME-style Logiqx DAT (<datafile> with <machine> or <game> entries), such as FBNeo's arcade list, is accepted as well; where such an entry
// has no romof its cloneof names the parent. It has no device references, so devices are not found from it (a note says so, NoDevicesNote).
// Any other XML is an Error.
class MameDependencyReader
{
public:
    MameDependencyReader() = delete;

    // The note about a list without device references; it says nothing worth hearing about FBNeo's list.
    static constexpr std::string_view NoDevicesNote =
        "the file has no device references (a DAT, not the output of 'mame -listxml'): device sets are not found from it";

    [[nodiscard]] static std::expected<MameDependencies, GenericData::Error> ReadText(std::string_view text, const std::atomic<bool>* cancel = nullptr);
    [[nodiscard]] static std::expected<MameDependencies, GenericData::Error> ReadFile(const std::filesystem::path& file, const std::atomic<bool>* cancel = nullptr);
    // ReadFile, remembered for the session (the last two files read, MAME's list and FBNeo's, by path, size and modification time): the next
    // export of the same files does not read 250 MB again.
    [[nodiscard]] static std::expected<std::shared_ptr<const MameDependencies>, GenericData::Error> ReadCached(const std::filesystem::path& file,
                                                                                                                const std::atomic<bool>* cancel = nullptr);
    // Forgets what ReadCached remembers (tests).
    static void ClearCache();
};

} // namespace RetroManager
