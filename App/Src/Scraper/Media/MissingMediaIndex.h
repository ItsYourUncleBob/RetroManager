#pragma once

#include <cstdint>
#include <optional>
#include <unordered_map>

#include "GDCommandStack.h"
#include "GDDocument.h"
#include "Scraper/Media/MediaFileCheck.h"
#include "Scraper/Media/ScrapedSlotResolver.h"
#include "Signals.h"
#include "UniqueId.h"

namespace RetroManager
{

class RetroGame;
class RetroSystem;

// Which games miss media, by priority (the project tree's badges): per game the highest Priority among its configured slots (ScraperGameMediaConfig)
// that resolve to no existing file, and per system the worst of its effectively included games.
//
// Rules (the old tool's tree customizer, with the decisions below):
//  * Mix sources (MixGameMediaSource) and generated images do not count; only the slots a ScraperGameMediaConfig defines.
//  * A slot is missing when it has no node, or its node's file does not exist, and no fallback of its own supplies a file (a system image or a
//    static file; see ScrapedSlotResolver). A game with no ScraperGame node at all misses every slot.
//  * A node whose file is gone from the disk COUNTS as missing (the old tool did the same). Looking at the files of thousands of games must not
//    block, so every file is looked at ONCE (MediaFileCheck, cached) and the answer is remembered until Rebuild(): a file that is deleted or
//    created behind the program's back is not seen until then. A change the project itself makes (a scrape, a selection, undo, a lock) goes
//    through the document and is seen at once.
//  * Games that are not effectively included (IsEffectivelyIncluded) are not counted, and do not count towards their system. The inclusion is read
//    live at every question, so toggling it needs no work here beyond the system's value.
//
// Staying current without a rescan: the index listens to the document (PropertyChanged, ObjectAdded, ObjectRemoving). A change forgets only what it
// can affect: a game's own media node, add or remove, forgets that game and its system; a system's inclusion or id, or its scraped system media,
// forgets that system's games; a change of the scraper configuration or of a mix forgets every game (the file answers are kept). The values are
// computed again at the next question, for the games asked about. Nothing is computed for a game nobody asks about.
//
// Notification: `Changed` is emitted when something was forgotten, so that the tree can repaint. It is emitted after the change is complete: when a
// command stack is given, after the stack's own Changed (so also after a transaction, an undo and a redo); without one, directly after a property
// change or an added object. A removal alone is announced only through the stack (the object is still in the tree when ObjectRemoving fires, so
// nothing may ask the index then); without a stack call NotifyIfChanged() when the removal is done. Ask for values from `Changed` handlers or later,
// never from inside a document signal.
//
// Threading: MAIN THREAD ONLY (like the document). A scrape that runs on workers does not touch the index; its result is applied on the main thread
// through a command, and that is what the index sees.
class MissingMediaIndex : public GenericData::SignalReceiver
{
public:
    // `stack` may be null. The document (and the stack) must outlive the index.
    explicit MissingMediaIndex(GenericData::GDDocument& document, GenericData::GDCommandStack* stack = nullptr);
    ~MissingMediaIndex() override;

    // The worst missing priority of the game, or no value when it misses nothing or is not effectively included.
    [[nodiscard]] std::optional<MediaPriority> Game(const RetroGame& game);
    // The worst of the effectively included games of the system.
    [[nodiscard]] std::optional<MediaPriority> System(const RetroSystem& system);

    // Forgets one game (and its system's value), or every game of a system: for a change the document cannot announce.
    void Invalidate(const RetroGame& game);
    void Invalidate(const RetroSystem& system);
    // Forgets everything, the answers about files too: the next questions look at the disk again.
    void Rebuild();
    // Emits `Changed` when something was forgotten since the last emission.
    void NotifyIfChanged();

    GenericData::Signal<> Changed;

    // What was done since the index was made (for tests and measurements).
    struct Stats
    {
        std::size_t gamesComputed = 0;
        std::size_t systemsComputed = 0;
        std::size_t filesAsked = 0;
    };
    [[nodiscard]] Stats GetStats() const;

private:
    // -1: nothing is missing; else the MediaPriority.
    using Value = std::int8_t;

    void OnPropertyChanged(GenericData::GDObject& object, const GenericData::DDProperty& property);
    void OnObjectAdded(GenericData::GDObject& object);
    void OnObjectRemoving(GenericData::GDObject& object);
    void OnStackChanged();
    void Note(GenericData::GDObject& object, bool structural, const GenericData::DDProperty* property);
    void ForgetAll();
    void ForgetSystemGames(const RetroSystem& system);
    void MarkDirty() { m_dirty = true; }
    Value RawGame(const RetroGame& game);
    void Prepare();

    GenericData::GDDocument& m_document;
    MediaFileCheck m_files{true};
    ScrapedSlotResolver m_resolver;
    bool m_resolverStale = false;
    bool m_dirty = false;
    bool m_hasStack = false;
    std::unordered_map<GenericData::UniqueId, Value> m_games;
    std::unordered_map<GenericData::UniqueId, Value> m_systems;
    Stats m_stats;
    GenericData::Connection m_propertyConnection;
    GenericData::Connection m_addedConnection;
    GenericData::Connection m_removingConnection;
    GenericData::Connection m_stackConnection;
};

} // namespace RetroManager
