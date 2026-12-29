#pragma once

#include <cstddef>
#include <memory>
#include <string_view>
#include <vector>

#include "GDCommand.h"
#include "GDCommandStack.h"
#include "GDDocument.h"

namespace RetroManager
{

class RetroGame;

// What a game keeps of "this value is the user's": the origin User of a text field in RetroGame.MetadataOrigins (plan 5.3: a value the user typed is never replaced
// by a scrape). Core logic, no window: the editor's hook (RetroUserEditCompanions) and the command Forget User Edits use it. No instances.
class MetadataUserOrigins
{
public:
    MetadataUserOrigins() = delete;

    // True when the property is one of the text fields a scrape can fill (MetadataField: the name, the description, the rating, the dates, the people, the
    // genre, the players, the family).
    [[nodiscard]] static bool IsTextField(std::string_view property);

    // True when the game's origin of the field is User.
    [[nodiscard]] static bool IsUser(const RetroGame& game, std::string_view property);
    // How many of the game's text fields are the user's.
    [[nodiscard]] static std::size_t UserFieldCount(const RetroGame& game);

    // The command that records User for the field (the origin list with the field's entry set), or null when the property is no text field or its origin is User
    // already. Not executed: it goes with the edit of the value in one undo step. Empty values count as the user's too (an empty value the user chose).
    [[nodiscard]] static std::unique_ptr<GenericData::GDCommand> MarkUserCommand(RetroGame& game, std::string_view property);

    // The command that removes the User entries of every text field of the game (the values stay), or null when it has none. Not executed.
    [[nodiscard]] static std::unique_ptr<GenericData::GDCommand> ForgetCommand(RetroGame& game);

    struct ForgetResult
    {
        std::size_t games = 0;
        std::size_t fields = 0;
    };
    // Gives the text fields of these games back to the scrape: one undo step "Forget User Edits: N field(s) of M game(s)", none when no game has a field of the user's.
    [[nodiscard]] static ForgetResult Forget(GenericData::GDCommandStack& stack, const std::vector<RetroGame*>& games);
};

} // namespace RetroManager
