// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <map>
#include <set>

#include "Sources/SharePath.h"
#include "Support/TestBytes.h"
#include "Support/TestSourceChecks.h"

namespace RetroManagerTests
{

using namespace RetroManager;

void TestSourceChecks::CheckMatchesTree(const FileSource& source, const TestShareTree& tree, const std::string& pathPrefix)
{
    std::map<std::string, std::set<std::string>> children;
    children["/"];
    for (const TestShareEntry& entry : tree.Entries())
    {
        if (entry.isSymlink || !entry.path.starts_with(pathPrefix))
            continue;
        const std::string path = SharePath::Clean(entry.path.substr(pathPrefix.size()));
        if (path == "/")
            continue;
        // Every parent directory exists, even when the tree names only the file.
        std::string parent = SharePath::Parent(path);
        std::string child = path;
        while (true)
        {
            children[parent].insert(SharePath::FileName(child));
            if (parent == "/")
                break;
            child = parent;
            parent = SharePath::Parent(parent);
        }
        if (entry.isDirectory)
            children[path];

        const auto stat = source.Stat(path);
        REQUIRE_MESSAGE(stat.has_value(), path);
        CHECK_MESSAGE(stat->kind == (entry.isDirectory ? FileKind::Directory : FileKind::File), path);
        if (!entry.isDirectory)
        {
            CHECK_MESSAGE(stat->size == entry.bytes.size(), path);
            const auto bytes = source.ReadFile(path);
            REQUIRE_MESSAGE(bytes.has_value(), path);
            CHECK_MESSAGE(*bytes == entry.bytes, path);
        }
    }
    for (const auto& [directory, names] : children)
    {
        const auto listing = source.ListDirectory(directory);
        REQUIRE_MESSAGE(listing.has_value(), directory);
        std::set<std::string> listed;
        for (const FileEntry& item : *listing)
            listed.insert(item.name);
        // A source may hold more than the tree (the links, or the folder's own files): the tree's children must all be listed.
        for (const std::string& name : names)
            CHECK_MESSAGE(listed.contains(name), directory << " lacks " << name);
        CHECK(std::ranges::is_sorted(*listing, {}, &FileEntry::name));
    }
}

} // namespace RetroManagerTests
