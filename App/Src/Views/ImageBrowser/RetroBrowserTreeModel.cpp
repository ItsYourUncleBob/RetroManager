#include "Views/ImageBrowser/RetroBrowserTreeModel.h"

#include "Browser/BrowserFormat.h"
#include "Sources/SharePath.h"

namespace RetroManager
{

using namespace GenericData;

RetroBrowserTreeModel::RetroBrowserTreeModel()
{
    GDETreeColumn size;
    size.id = SizeColumn;
    size.width = 72.0f;
    size.alignment = GDEAlignment::Right;
    size.toolTip = "Size";
    m_columns.push_back(size);
    GDETreeColumn modified;
    modified.id = ModifiedColumn;
    modified.width = 120.0f;
    modified.alignment = GDEAlignment::Right;
    modified.toolTip = "Modified (UTC)";
    m_columns.push_back(modified);
    Start();
}

RetroBrowserNode& RetroBrowserTreeModel::AddNode(RetroBrowserNode node)
{
    node.id = m_nextId++;
    const GDETreeNodeId id = node.id;
    return m_nodes.emplace(id, std::move(node)).first->second;
}

void RetroBrowserTreeModel::AddFolderPlaceholder(RetroBrowserNode& folder)
{
    RetroBrowserNode placeholder;
    placeholder.isPlaceholder = true;
    placeholder.parent = folder.id;
    placeholder.owner = folder.id;
    placeholder.state = RetroBrowserNode::State::Loaded;
    const GDETreeNodeId owner = folder.id;
    const GDETreeNodeId id = AddNode(std::move(placeholder)).id;
    m_nodes.at(owner).placeholder = id;
}

void RetroBrowserTreeModel::Start()
{
    m_nodes.clear();
    m_searchNodes.clear();
    m_searching = false;
    m_nextId = 1;
    RetroBrowserNode root;
    root.id = 0;
    root.path = "/";
    root.entry.kind = FileKind::Directory;
    root.expandable = true;
    m_nodes.emplace(0, std::move(root));
    AddFolderPlaceholder(m_nodes.at(0));
    Reset.Emit();
}

std::string RetroBrowserTreeModel::BeginLoad(GDETreeNodeId folder)
{
    const auto it = m_nodes.find(folder);
    if (it == m_nodes.end() || !it->second.expandable || it->second.state != RetroBrowserNode::State::NotLoaded)
        return {};
    it->second.state = RetroBrowserNode::State::Loading;
    return it->second.path;
}

void RetroBrowserTreeModel::RemoveBelow(GDETreeNodeId folder)
{
    RetroBrowserNode& node = m_nodes.at(folder);
    for (const GDETreeNodeId child : node.children)
        m_nodes.erase(child);
    node.children.clear();
}

bool RetroBrowserTreeModel::ApplyListing(GDETreeNodeId folder, std::expected<std::vector<FileEntry>, Error> listing)
{
    const auto it = m_nodes.find(folder);
    if (it == m_nodes.end() || it->second.state != RetroBrowserNode::State::Loading)
        return false;
    RetroBrowserNode& node = it->second;
    if (!listing)
    {
        node.state = RetroBrowserNode::State::Failed;
        node.error = listing.error().ToString();
        NodeChanged.Emit(node.placeholder);
        return true;
    }
    node.state = RetroBrowserNode::State::Loaded;
    node.error.clear();
    const std::string folderPath = node.path;
    std::vector<GDETreeNodeId> children;
    children.reserve(listing->size());
    for (FileEntry& entry : *listing)
    {
        RetroBrowserNode child;
        child.parent = folder;
        child.path = SharePath::Join(folderPath, entry.name);
        // A link to a folder is shown but not entered: it could lead back up the tree.
        child.expandable = entry.kind == FileKind::Directory && !entry.isSymlink;
        child.entry = std::move(entry);
        RetroBrowserNode& added = AddNode(std::move(child));
        children.push_back(added.id);
        if (added.expandable)
            AddFolderPlaceholder(added);
    }
    // `node` may have been invalidated by the map growing: look it up again.
    RetroBrowserNode& again = m_nodes.at(folder);
    // The placeholder row that stood in the folder is gone (the folder is loaded and empty): announce that, then the children that come in.
    again.children.clear();
    NodesRemoved.Emit(folder, 0, 1);
    const int count = static_cast<int>(children.size());
    if (count > 0)
    {
        m_nodes.at(folder).children = std::move(children);
        NodesInserted.Emit(folder, 0, count);
    }
    return true;
}

const RetroBrowserNode* RetroBrowserTreeModel::Find(GDETreeNodeId node) const
{
    const auto it = m_nodes.find(node);
    return it == m_nodes.end() ? nullptr : &it->second;
}

GDETreeNodeId RetroBrowserTreeModel::FindChild(GDETreeNodeId folder, const std::string& name) const
{
    const RetroBrowserNode* node = Find(folder);
    if (node == nullptr)
        return 0;
    for (const GDETreeNodeId child : node->children)
    {
        const RetroBrowserNode* candidate = Find(child);
        if (candidate != nullptr && candidate->entry.name == name)
            return child;
    }
    return 0;
}

void RetroBrowserTreeModel::DropSearchNodes()
{
    for (const GDETreeNodeId id : m_searchNodes)
        m_nodes.erase(id);
    m_searchNodes.clear();
}

void RetroBrowserTreeModel::SetSearchResults(const std::vector<BrowserSearchHit>& hits, std::size_t totalMatches)
{
    DropSearchNodes();
    m_searching = true;
    for (const BrowserSearchHit& hit : hits)
    {
        RetroBrowserNode node;
        node.path = hit.path;
        node.entry = hit.entry;
        node.state = RetroBrowserNode::State::Loaded;
        m_searchNodes.push_back(AddNode(std::move(node)).id);
    }
    if (totalMatches > hits.size())
    {
        RetroBrowserNode more;
        more.isPlaceholder = true;
        more.error = std::to_string(totalMatches - hits.size()) + " more matches not shown: type more of the name";
        m_searchNodes.push_back(AddNode(std::move(more)).id);
    }
    else if (hits.empty())
    {
        RetroBrowserNode none;
        none.isPlaceholder = true;
        none.error = "No matches";
        m_searchNodes.push_back(AddNode(std::move(none)).id);
    }
    Reset.Emit();
}

void RetroBrowserTreeModel::SetSearchMessage(const std::string& text)
{
    DropSearchNodes();
    m_searching = true;
    RetroBrowserNode message;
    message.isPlaceholder = true;
    message.error = text;
    m_searchNodes.push_back(AddNode(std::move(message)).id);
    Reset.Emit();
}

void RetroBrowserTreeModel::ClearSearch()
{
    if (!m_searching)
        return;
    DropSearchNodes();
    m_searching = false;
    Reset.Emit();
}

int RetroBrowserTreeModel::ChildCount(GDETreeNodeId parent) const
{
    if (m_searching)
        return parent == 0 ? static_cast<int>(m_searchNodes.size()) : 0;
    const RetroBrowserNode* node = Find(parent);
    if (node == nullptr || !node->expandable)
        return 0;
    return node->state == RetroBrowserNode::State::Loaded ? static_cast<int>(node->children.size()) : 1;
}

GDETreeNodeId RetroBrowserTreeModel::ChildAt(GDETreeNodeId parent, int index) const
{
    if (index < 0)
        return 0;
    if (m_searching)
        return parent == 0 && static_cast<std::size_t>(index) < m_searchNodes.size() ? m_searchNodes[static_cast<std::size_t>(index)] : 0;
    const RetroBrowserNode* node = Find(parent);
    if (node == nullptr)
        return 0;
    if (node->state != RetroBrowserNode::State::Loaded)
        return index == 0 ? node->placeholder : 0;
    return static_cast<std::size_t>(index) < node->children.size() ? node->children[static_cast<std::size_t>(index)] : 0;
}

GDETreeNodeId RetroBrowserTreeModel::ParentOf(GDETreeNodeId node) const
{
    const RetroBrowserNode* found = Find(node);
    return found != nullptr && !m_searching ? found->parent : 0;
}

std::string RetroBrowserTreeModel::NodeText(GDETreeNodeId node) const
{
    const RetroBrowserNode* found = Find(node);
    if (found == nullptr)
        return {};
    if (found->isPlaceholder)
    {
        const RetroBrowserNode* owner = found->owner != 0 || !m_searching ? Find(found->owner) : nullptr;
        if (owner == nullptr)
            return found->error;
        return owner->state == RetroBrowserNode::State::Failed ? "Cannot list this folder: " + owner->error : "Loading...";
    }
    return found->entry.name;
}

std::string RetroBrowserTreeModel::NodeToolTip(GDETreeNodeId node) const
{
    const RetroBrowserNode* found = Find(node);
    if (found == nullptr || found->isPlaceholder)
        return {};
    std::string text = found->path;
    if (found->entry.isSymlink && !found->entry.linkTarget.empty())
        text += "\nLink to " + found->entry.linkTarget;
    return text;
}

std::string RetroBrowserTreeModel::NodeIconName(GDETreeNodeId node) const
{
    const RetroBrowserNode* found = Find(node);
    if (found == nullptr || found->isPlaceholder)
        return {};
    if (found->entry.isSymlink && found->entry.linkState != LinkState::Resolved)
        return "link_off";
    if (found->entry.isSymlink)
        return "link";
    switch (found->entry.kind)
    {
    case FileKind::Directory: return "folder";
    case FileKind::File: return "description";
    default: return "draft";
    }
}

std::string RetroBrowserTreeModel::NodeColorToken(GDETreeNodeId node) const
{
    const RetroBrowserNode* found = Find(node);
    if (found == nullptr || !found->isPlaceholder)
        return {};
    const RetroBrowserNode* owner = m_searching ? nullptr : Find(found->owner);
    return owner != nullptr && owner->state == RetroBrowserNode::State::Failed ? "@Error" : "@TextMuted";
}

std::string RetroBrowserTreeModel::NodeSuffix(GDETreeNodeId node) const
{
    const RetroBrowserNode* found = Find(node);
    if (found == nullptr || found->isPlaceholder)
        return {};
    if (m_searching)
        return SharePath::Parent(found->path);
    if (found->entry.isSymlink)
    {
        switch (found->entry.linkState)
        {
        case LinkState::Broken: return "broken link";
        case LinkState::Loop: return "link loop";
        case LinkState::TooDeep: return "links nested too deeply";
        default: return found->entry.linkTarget.empty() ? "link" : "-> " + found->entry.linkTarget;
        }
    }
    return {};
}

GDETreeCellContent RetroBrowserTreeModel::NodeCell(GDETreeNodeId node, int column) const
{
    GDETreeCellContent cell;
    const RetroBrowserNode* found = Find(node);
    if (found == nullptr || found->isPlaceholder || column < 0 || static_cast<std::size_t>(column) >= m_columns.size())
        return cell;
    if (column == 0)
    {
        if (found->entry.kind == FileKind::File)
            cell.text = BrowserFormat::Size(found->entry.size);
    }
    else
        cell.text = BrowserFormat::Time(found->entry.modifiedTime);
    cell.colorToken = "@TextMuted";
    return cell;
}

bool RetroBrowserTreeModel::IsNodeDimmed(GDETreeNodeId node) const
{
    const RetroBrowserNode* found = Find(node);
    return found != nullptr && (found->isPlaceholder || (found->entry.isSymlink && found->entry.linkState != LinkState::Resolved));
}

} // namespace RetroManager
