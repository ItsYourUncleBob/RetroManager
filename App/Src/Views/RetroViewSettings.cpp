#include "Views/RetroViewSettings.h"

#include <string>
#include <vector>

#include "Application/GDEEditorApplication.h"
#include "Application/GDEUserSettings.h"
#include "JsonValue.h"
#include "Log.h"
#include "Views/RetroEditorExtensions.h"

namespace RetroManager
{

using namespace GenericData;

int RetroViewSettings::GetInt(GDEEditorApplication& editor, std::string_view key, int fallback)
{
    const JsonValue* section = editor.Settings().FindSection(RetroEditorExtensions::SettingsSection);
    const JsonValue* value = section != nullptr ? section->Find(key) : nullptr;
    if (value == nullptr)
        return fallback;
    const std::optional<std::int64_t> number = value->ToInt64();
    return number ? static_cast<int>(*number) : fallback;
}

void RetroViewSettings::SetInt(GDEEditorApplication& editor, std::string_view key, int value)
{
    std::vector<JsonValue::Member> members;
    if (const JsonValue* stored = editor.Settings().FindSection(RetroEditorExtensions::SettingsSection); stored != nullptr && stored->IsObject())
    {
        for (const JsonValue::Member& member : stored->Members())
            if (member.first != key)
                members.push_back(member);
    }
    members.emplace_back(std::string(key), JsonValue::Number(static_cast<std::int64_t>(value)));
    editor.Settings().SetSection(std::string(RetroEditorExtensions::SettingsSection), JsonValue::Object(std::move(members)));
    if (const std::expected<void, Error> saved = editor.Settings().Save(); !saved)
        Log::Error() << saved.error();
}

} // namespace RetroManager
