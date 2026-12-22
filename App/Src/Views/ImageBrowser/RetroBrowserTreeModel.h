#pragma once

#include <expected>
#include <string>
#include <unordered_map>
#include <vector>

#include "Browser/BrowserSearchHit.h"
#include "Error.h"
#include "Models/GDETreeModel.h"
#include "Views/ImageBrowser/RetroBrowserNode.h"

namespace RetroManager
{

// The tree of the image browser: the folders and files of a share, loaded one folder at a time. A folder that has not been listed shows
// one child row ("Loading...", or the error when the listing failed), so it can be expanded at once; the owner lists the folder on a
// worker when the view says it was expanded (BeginLoad, then ApplyListing with the answer). Nothing here reads the image.
//
// While a search is shown the model is a flat list of the matches (SetSearchResults) instead; ClearSearch brings the tree back as it was.
//
// Columns: "size" and "modified". Main thread only.
class RetroBrowserTreeModel : public GenericData::GDETreeModel
{
public:
    static constexpr const char* SizeColumn = "size";
    static constexpr const char* ModifiedColumn = "modified";

    RetroBrowserTreeModel();

    // Forgets everything and makes the root: the folder "/" that has to be listed (BeginLoad(0)).
    void Start();

    // Marks the folder as being listed and returns its share path; empty when it cannot be listed now (not a folder, already loaded or
    // being loaded, unknown).
    std::string BeginLoad(GenericData::GDETreeNodeId folder);
    // Fills the folder with the listing (sorted by the caller) or the error. False when the folder is gone or was not being loaded.
    bool ApplyListing(GenericData::GDETreeNodeId folder, std::expected<std::vector<FileEntry>, GenericData::Error> listing);

    const RetroBrowserNode* Find(GenericData::GDETreeNodeId node) const;
    // The child of a loaded folder with this name, or 0.
    GenericData::GDETreeNodeId FindChild(GenericData::GDETreeNodeId folder, const std::string& name) const;

    // Shows the matches of a search as a flat list; `totalMatches` larger than the list adds a last row that says so.
    void SetSearchResults(const std::vector<BrowserSearchHit>& hits, std::size_t totalMatches);
    // A search that waits for its index: one row with the text.
    void SetSearchMessage(const std::string& text);
    void ClearSearch();
    bool IsSearching() const { return m_searching; }

    // --- GDETreeModel ---
    int ChildCount(GenericData::GDETreeNodeId parent) const override;
    GenericData::GDETreeNodeId ChildAt(GenericData::GDETreeNodeId parent, int index) const override;
    GenericData::GDETreeNodeId ParentOf(GenericData::GDETreeNodeId node) const override;
    std::string NodeText(GenericData::GDETreeNodeId node) const override;
    std::string NodeToolTip(GenericData::GDETreeNodeId node) const override;
    std::string NodeIconName(GenericData::GDETreeNodeId node) const override;
    std::string NodeColorToken(GenericData::GDETreeNodeId node) const override;
    std::string NodeSuffix(GenericData::GDETreeNodeId node) const override;
    const std::vector<GenericData::GDETreeColumn>& Columns() const override { return m_columns; }
    GenericData::GDETreeCellContent NodeCell(GenericData::GDETreeNodeId node, int column) const override;
    bool IsNodeDimmed(GenericData::GDETreeNodeId node) const override;

private:
    RetroBrowserNode& AddNode(RetroBrowserNode node);
    void AddFolderPlaceholder(RetroBrowserNode& folder);
    void RemoveBelow(GenericData::GDETreeNodeId folder);
    void DropSearchNodes();

    std::unordered_map<GenericData::GDETreeNodeId, RetroBrowserNode> m_nodes;
    GenericData::GDETreeNodeId m_nextId = 1;
    std::vector<GenericData::GDETreeColumn> m_columns;
    bool m_searching = false;
    std::vector<GenericData::GDETreeNodeId> m_searchNodes;
};

} // namespace RetroManager
