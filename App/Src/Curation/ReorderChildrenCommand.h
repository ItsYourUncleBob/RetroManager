#pragma once

#include <expected>
#include <memory>
#include <string>
#include <vector>

#include "Error.h"
#include "GDChildOrderSnapshot.h"
#include "GDCommand.h"
#include "GDItem.h"

namespace RetroManager
{

// Puts all the children of one item in a new order as ONE command. The library's move command snapshots all siblings per move, so
// ordering 5,000 games with it would take thousands of snapshots; this writes the children's ChildOrderVal once (through SetProperty, so
// the usual change signals and dirty marks fire), sorts the children by it and raises the document's ChildrenReordered once. Undo writes
// the recorded orders back. The one library hook it works around: a bulk reorder command in GenericDataEditor.
class ReorderChildrenCommand : public GenericData::GDCommand
{
public:
    // `order` holds every child of `parent` exactly once. An Error when it does not.
    static std::expected<std::unique_ptr<ReorderChildrenCommand>, GenericData::Error> Create(GenericData::GDItem& parent, std::vector<GenericData::GDItem*> order,
                                                                                         std::string text);
    ~ReorderChildrenCommand() override;

    void Execute() override;
    void Undo() override;
    std::string Text() const override { return m_text; }
    std::vector<GenericData::GDDocument*> Documents() const override;
    bool IsValid() const override;

private:
    ReorderChildrenCommand(GenericData::GDItem& parent, std::vector<GenericData::GDItem*> order, std::string text);
    void Announce();

    GenericData::GDItem* m_parent;
    GenericData::GDDocument* m_document;
    std::vector<GenericData::GDItem*> m_order;
    std::string m_text;
    GenericData::GDChildOrderSnapshot m_before;
};

} // namespace RetroManager
