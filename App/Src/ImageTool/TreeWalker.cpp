#include "ImageTool/TreeWalker.h"


namespace RetroManager
{

TreeWalker::TreeWalker(const FileSource& source, std::string root, bool recursive, PathFilter filter)
    : m_source(source), m_root(std::move(root)), m_recursive(recursive), m_filter(std::move(filter))
{
}

bool TreeWalker::Push(std::string path, std::string relative, TreeWalkItem& failure)
{
    std::expected<std::vector<FileEntry>, GenericData::Error> listing = m_source.ListDirectory(path);
    if (!listing)
    {
        failure = TreeWalkItem();
        failure.path = path;
        failure.relativePath = relative;
        failure.failed = true;
        failure.error = listing.error().ToString();
        return false;
    }
    Level level;
    level.path = std::move(path);
    level.relative = std::move(relative);
    level.entries = std::move(*listing);
    m_stack.push_back(std::move(level));
    return true;
}

bool TreeWalker::Next(TreeWalkItem& item)
{
    if (m_pending)
    {
        item = std::move(*m_pending);
        m_pending.reset();
        return true;
    }
    if (!m_started)
    {
        m_started = true;
        if (!Push(m_root, {}, item))
            return true;
    }
    while (!m_stack.empty())
    {
        Level& level = m_stack.back();
        if (level.next >= level.entries.size())
        {
            m_stack.pop_back();
            continue;
        }
        FileEntry entry = std::move(level.entries[level.next++]);
        std::string path = level.path == "/" ? "/" + entry.name : level.path + "/" + entry.name;
        std::string relative = level.relative.empty() ? entry.name : level.relative + "/" + entry.name;
        if (m_filter.IsExcluded(relative))
            continue;
        const bool descend = m_recursive && entry.kind == FileKind::Directory && !entry.isSymlink;
        const bool wanted = m_filter.IsWanted(relative);
        if (descend)
        {
            // Pushing invalidates `level`; the item is built before.
            TreeWalkItem failure;
            const bool pushed = Push(path, relative, failure);
            if (wanted)
            {
                item = TreeWalkItem();
                item.path = std::move(path);
                item.relativePath = std::move(relative);
                item.entry = std::move(entry);
                // A folder that failed to read is reported by the next call.
                if (!pushed)
                    m_pending = std::move(failure);
                return true;
            }
            if (!pushed)
            {
                item = std::move(failure);
                return true;
            }
            continue;
        }
        if (wanted)
        {
            item = TreeWalkItem();
            item.path = std::move(path);
            item.relativePath = std::move(relative);
            item.entry = std::move(entry);
            return true;
        }
    }
    return false;
}

} // namespace RetroManager
