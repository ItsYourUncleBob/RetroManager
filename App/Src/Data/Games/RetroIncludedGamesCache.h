#pragma once

#include <cstdint>

#include "Signals.h"

namespace GenericData
{
class GDDocument;
class GDObject;
class DDProperty;
} // namespace GenericData

namespace RetroManager
{

class GamesData;

// The number of included games over the included systems, kept for GamesData so that painting the tree does not walk every game.
//
// Correctness. The number is a function of: each RetroGame's and RetroSystem's IsIncluded, which games exist and which system each
// is under. A GDDocument announces every one of those changes (GDDocument::PropertyChanged for a property written by SetProperty,
// a command, undo or redo; ObjectAdded and ObjectRemoving for an item added, removed, moved to another parent, re-created by undo
// or redo, or loaded), and this object, connected to those signals, forgets the number on each of them that concerns a RetroGame or
// a RetroSystem. The number is computed again on the next ask. An item that is not in a document has no signals, so nothing is kept
// for it: it is counted afresh on every ask. The one change the model cannot announce is the generated typed setter (SetIsIncluded)
// on an object that is already in a document; it does not raise PropertyChanged for anything (no repaint, no dirty flag), so such a
// write is not allowed on a live project (CLAUDE.md: use the document's commands or a transaction). Code that must do it calls
// Invalidate().
class RetroIncludedGamesCache : public GenericData::SignalReceiver
{
public:
    // The total for `owner`: the games of its systems that are effectively included.
    std::int32_t Total(const GamesData& owner);
    // Forgets the number.
    void Invalidate() { m_valid = false; }

private:
    void Connect(GenericData::GDDocument& document);
    void OnPropertyChanged(GenericData::GDObject& object, const GenericData::DDProperty& property);
    void OnObjectChanged(GenericData::GDObject& object);

    bool m_valid = false;
    std::int32_t m_total = 0;
    const GenericData::GDDocument* m_document = nullptr;
    GenericData::Connection m_propertyConnection;
    GenericData::Connection m_addedConnection;
    GenericData::Connection m_removingConnection;
};

} // namespace RetroManager
