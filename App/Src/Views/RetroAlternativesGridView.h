#pragma once

#include "Foundation/GDEEvent.h"
#include "Widgets/GDEGridView.h"

namespace RetroManager
{

// The grid of the Alternatives dialog: a GDEGridView that remembers the modifier keys of the last press (a click or Return), so that the
// slot of `ItemActivated` can tell a double click from a Shift double click.
class RetroAlternativesGridView : public GenericData::GDEGridView
{
public:
    [[nodiscard]] GenericData::GDEModifiers LastModifiers() const { return m_modifiers; }
    // For tests: sets what LastModifiers answers.
    void SetLastModifiers(GenericData::GDEModifiers modifiers) { m_modifiers = modifiers; }

    bool OnPointerDown(const GenericData::GDEPointerEvent& event) override
    {
        m_modifiers = event.modifiers;
        return GDEGridView::OnPointerDown(event);
    }
    bool OnKeyDown(const GenericData::GDEKeyEvent& event) override
    {
        m_modifiers = event.modifiers;
        return GDEGridView::OnKeyDown(event);
    }

private:
    GenericData::GDEModifiers m_modifiers = GenericData::GDEModifiers::None;
};

} // namespace RetroManager
