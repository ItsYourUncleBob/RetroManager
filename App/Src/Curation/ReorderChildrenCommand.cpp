#include "Curation/ReorderChildrenCommand.h"

#include <algorithm>
#include <unordered_set>

#include "DDClass.h"
#include "GDChildOrder.h"
#include "GDDocument.h"
#include "Value.h"

namespace RetroManager
{

using namespace GenericData;

ReorderChildrenCommand::ReorderChildrenCommand(GDItem& parent, std::vector<GDItem*> order, std::string text)
    : m_parent(&parent), m_document(parent.Document()), m_order(std::move(order)), m_text(std::move(text))
{
}

ReorderChildrenCommand::~ReorderChildrenCommand() = default;

std::expected<std::unique_ptr<ReorderChildrenCommand>, Error> ReorderChildrenCommand::Create(GDItem& parent, std::vector<GDItem*> order, std::string text)
{
    if (order.size() != parent.Children().size())
        return std::unexpected(Error("the new order does not hold every child once").WithObjectPath(parent.Path()));
    std::unordered_set<const GDItem*> seen;
    for (GDItem* item : order)
    {
        if (item == nullptr || item->Owner() != &parent || !seen.insert(item).second)
            return std::unexpected(Error("the new order does not hold every child once").WithObjectPath(parent.Path()));
    }
    return std::unique_ptr<ReorderChildrenCommand>(new ReorderChildrenCommand(parent, std::move(order), std::move(text)));
}

void ReorderChildrenCommand::Execute()
{
    m_before = GDChildOrderSnapshot::Capture(*m_parent);
    std::int64_t value = 0;
    for (GDItem* item : m_order)
    {
        value += ChildOrder::Stride;
        if (item->ChildOrderVal() != value)
            item->SetProperty(*item->Class().FindProperty("ChildOrderVal"), Value::From(value));
    }
    m_parent->SortChildrenByOrder();
    m_parent->SetChildrenChanged(true);
    Announce();
}

void ReorderChildrenCommand::Undo()
{
    m_before.Apply();
    m_parent->SortChildrenByOrder();
    Announce();
}

void ReorderChildrenCommand::Announce()
{
    if (m_document != nullptr)
        m_document->ChildrenReordered.Emit(*m_parent);
}

std::vector<GDDocument*> ReorderChildrenCommand::Documents() const
{
    return DocumentList(m_document);
}

bool ReorderChildrenCommand::IsValid() const
{
    return m_parent->Document() == m_document;
}

} // namespace RetroManager
