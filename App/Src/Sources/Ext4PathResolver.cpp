#include "Sources/Ext4PathResolver.h"

#include <algorithm>
#include <format>

#include "Sources/Ext4FileSystem.h"

namespace RetroManager
{

using GenericData::Error;

std::vector<std::string> Ext4PathResolver::Split(std::string_view path)
{
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (start <= path.size())
    {
        std::size_t end = path.find('/', start);
        if (end == std::string_view::npos)
            end = path.size();
        const std::string_view part = path.substr(start, end - start);
        if (!part.empty() && part != ".")
            parts.emplace_back(part);
        start = end + 1;
    }
    return parts;
}

std::expected<Ext4PathStatus, Error> Ext4PathResolver::Walk(std::vector<Step>& stack, const std::vector<std::string>& components,
                                                            bool followFinalLink, int depth, Ext4PathResult* topLevel)
{
    for (std::size_t i = 0; i < components.size(); ++i)
    {
        const std::string& component = components[i];
        const bool isLast = i + 1 == components.size();
        if (component == "..")
        {
            if (stack.size() > 1)
                stack.pop_back();
            continue;
        }

        std::expected<Ext4InodeInfo, Error> directory = m_fs.ReadInode(stack.back().inode);
        if (!directory)
            return std::unexpected(directory.error());
        if (!directory->IsDirectory())
            return Ext4PathStatus::NotADirectory;
        std::expected<std::vector<Ext4DirEntry>, Error> entries = m_fs.ReadDirectory(*directory);
        if (!entries)
            return std::unexpected(entries.error());
        const auto found = std::ranges::find(*entries, component, &Ext4DirEntry::name);
        if (found == entries->end())
            return Ext4PathStatus::NotFound;
        std::expected<Ext4InodeInfo, Error> inode = m_fs.ReadInode(found->inode);
        if (!inode)
            return std::unexpected(inode.error().WithContext(std::format("'{}'", component)));

        if (!inode->IsSymlink())
        {
            stack.push_back(Step{inode->number, component});
            continue;
        }

        const bool isTopLevelFinal = depth == 0 && isLast;
        std::expected<std::string, Error> target = m_fs.ReadLinkTarget(*inode);
        if (!target)
            return std::unexpected(target.error());
        if (isTopLevelFinal && topLevel != nullptr)
        {
            topLevel->finalIsSymlink = true;
            topLevel->linkTarget = *target;
        }
        if (isLast && !followFinalLink)
        {
            stack.push_back(Step{inode->number, component});
            continue;
        }

        if (std::ranges::find(m_activeLinks, inode->number) != m_activeLinks.end())
            return Ext4PathStatus::LinkLoop;
        if (depth + 1 > MaxLinkDepth || m_linksFollowed + 1 > MaxLinkCount)
            return Ext4PathStatus::LinkTooDeep;
        ++m_linksFollowed;

        std::string_view text = *target;
        const std::string& mountPoint = m_fs.MountPoint();
        std::vector<Step> linkStack = stack;
        if (!text.empty() && text.front() == '/')
        {
            linkStack.resize(1);
            if (!mountPoint.empty() && text.starts_with(mountPoint) && (text.size() == mountPoint.size() || text[mountPoint.size()] == '/'))
                text.remove_prefix(mountPoint.size());
        }
        m_activeLinks.push_back(inode->number);
        std::expected<Ext4PathStatus, Error> status = Walk(linkStack, Split(text), true, depth + 1, nullptr);
        m_activeLinks.pop_back();
        if (!status)
            return status;
        if (*status == Ext4PathStatus::NotFound || *status == Ext4PathStatus::NotADirectory)
            return Ext4PathStatus::BrokenLink;
        if (*status != Ext4PathStatus::Found)
            return status;
        stack = std::move(linkStack);
    }
    return Ext4PathStatus::Found;
}

std::expected<Ext4PathResult, Error> Ext4PathResolver::Resolve(const Ext4FileSystem& fs, std::string_view path, bool followFinalLink)
{
    Ext4PathResolver resolver(fs);
    std::vector<Step> stack{Step{Ext4::RootInode, std::string()}};
    Ext4PathResult result;
    std::expected<Ext4PathStatus, Error> status = resolver.Walk(stack, Split(path), followFinalLink, 0, &result);
    if (!status)
        return std::unexpected(status.error().WithContext(std::format("looking up '{}'", path)));
    result.status = *status;
    if (*status != Ext4PathStatus::Found)
        return result;

    std::expected<Ext4InodeInfo, Error> inode = fs.ReadInode(stack.back().inode);
    if (!inode)
        return std::unexpected(inode.error().WithContext(std::format("looking up '{}'", path)));
    result.inode = *inode;
    for (std::size_t i = 1; i < stack.size(); ++i)
    {
        result.resolvedPath += '/';
        result.resolvedPath += stack[i].name;
    }
    if (result.resolvedPath.empty())
        result.resolvedPath = "/";
    return result;
}

} // namespace RetroManager
