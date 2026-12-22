#include "Sources/MemFileTree.h"

#include <algorithm>
#include <format>

#include "Sources/SharePath.h"

namespace RetroManager
{

using GenericData::Error;

std::expected<void, Error> MemFileTree::ReadDirectory(const FileSource& source, const std::string& path, MemFileNode& node, int depthLeft,
                                                      const std::atomic<bool>* cancel, MemFileTree& tree)
{
    if (cancel != nullptr && cancel->load())
        return std::unexpected(Error(std::format("reading the tree below '{}' was cancelled", path)));
    std::expected<std::vector<FileEntry>, Error> entries = source.ListDirectory(path);
    if (!entries)
        return std::unexpected(entries.error());
    node.childrenLoaded = true;
    for (FileEntry& entry : *entries)
    {
        auto child = std::make_unique<MemFileNode>();
        child->entry = std::move(entry);
        ++tree.m_nodeCount;
        if (child->entry.kind == FileKind::File)
            tree.m_totalBytes += child->entry.size;
        if (child->entry.kind == FileKind::Directory && !child->entry.isSymlink)
        {
            if (depthLeft == 0)
            {
                child->childrenLoaded = false;
            }
            else if (std::expected<void, Error> sub = ReadDirectory(source, SharePath::Join(path, child->entry.name), *child, depthLeft - 1, cancel, tree); !sub)
            {
                return sub;
            }
        }
        else if (child->entry.kind == FileKind::Directory)
        {
            child->childrenLoaded = false;
        }
        node.children.push_back(std::move(child));
    }
    return {};
}

std::expected<MemFileTree, Error> MemFileTree::Build(const FileSource& source, std::string_view root, int maxDepth, const std::atomic<bool>* cancel)
{
    MemFileTree tree;
    tree.m_rootPath = SharePath::Clean(root);
    tree.m_root = std::make_unique<MemFileNode>();
    tree.m_root->entry.name = SharePath::FileName(tree.m_rootPath);
    tree.m_root->entry.kind = FileKind::Directory;
    if (std::expected<void, Error> read = ReadDirectory(source, tree.m_rootPath, *tree.m_root, maxDepth < 0 ? -1 : maxDepth, cancel, tree); !read)
        return std::unexpected(read.error());
    return tree;
}

const MemFileNode* MemFileTree::Find(std::string_view sharePath) const
{
    const std::string cleaned = SharePath::Clean(sharePath);
    const std::vector<std::string> rootParts = SharePath::Split(m_rootPath);
    const std::vector<std::string> parts = SharePath::Split(cleaned);
    if (parts.size() < rootParts.size() || !std::equal(rootParts.begin(), rootParts.end(), parts.begin()))
        return nullptr;
    const MemFileNode* node = m_root.get();
    for (std::size_t i = rootParts.size(); i < parts.size(); ++i)
    {
        const auto found = std::ranges::lower_bound(node->children, parts[i], {}, [](const std::unique_ptr<MemFileNode>& c) -> const std::string& { return c->entry.name; });
        if (found == node->children.end() || (*found)->entry.name != parts[i])
            return nullptr;
        node = found->get();
    }
    return node;
}

bool MemFileTree::IsFile(std::string_view sharePath) const
{
    const MemFileNode* node = Find(sharePath);
    return node != nullptr && node->entry.kind == FileKind::File;
}

bool MemFileTree::IsDirectory(std::string_view sharePath) const
{
    const MemFileNode* node = Find(sharePath);
    return node != nullptr && node->entry.kind == FileKind::Directory;
}

std::int64_t MemFileTree::FileSize(std::string_view sharePath) const
{
    const MemFileNode* node = Find(sharePath);
    return node != nullptr && node->entry.kind == FileKind::File ? static_cast<std::int64_t>(node->entry.size) : -1;
}

std::vector<const MemFileNode*> MemFileTree::Children(std::string_view sharePath) const
{
    std::vector<const MemFileNode*> result;
    if (const MemFileNode* node = Find(sharePath))
    {
        for (const std::unique_ptr<MemFileNode>& child : node->children)
            result.push_back(child.get());
    }
    return result;
}

} // namespace RetroManager
