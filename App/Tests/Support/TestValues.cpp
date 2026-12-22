#include "Support/TestValues.h"

#include <cstdint>
#include <stdexcept>
#include <typeinfo>
#include <utility>

#include "Color.h"
#include "GDComponent.h"
#include "DictionaryTypeHandler.h"
#include "EnumTypeHandler.h"
#include "ListTypeHandler.h"
#include "ReferenceTypeHandler.h"
#include "Vector.h"

namespace RetroManagerTests
{

using namespace GenericData;

Value TestValues::Make(const TypeHandler& handler, const std::string& tag, int index)
{
    if (const auto* enumHandler = dynamic_cast<const EnumTypeHandler*>(&handler))
    {
        const auto& entries = enumHandler->Entries();
        const std::size_t pick = (entries.size() - 1 - static_cast<std::size_t>(index)) % entries.size();
        return Value(handler, entries[pick].value);
    }
    if (const auto* listHandler = dynamic_cast<const ListTypeHandler*>(&handler))
    {
        std::vector<Value> items;
        items.push_back(Make(listHandler->Element(), tag + "_a", 0));
        items.push_back(Make(listHandler->Element(), tag + "_b", 1));
        return Value(handler, std::move(items));
    }
    if (const auto* dictionaryHandler = dynamic_cast<const DictionaryTypeHandler*>(&handler))
    {
        std::vector<std::pair<Value, Value>> items;
        items.emplace_back(Make(dictionaryHandler->Key(), tag + "_a", 0), Make(dictionaryHandler->MappedValue(), tag + "_a", 0));
        items.emplace_back(Make(dictionaryHandler->Key(), tag + "_b", 1), Make(dictionaryHandler->MappedValue(), tag + "_b", 1));
        return Value(handler, std::move(items));
    }
    const std::type_info& type = handler.StorageType();
    if (type == typeid(bool))
        return Value(handler, true);
    if (type == typeid(std::string))
        return Value(handler, std::string(tag));
    if (type == typeid(std::int32_t))
        return Value(handler, std::int32_t{11 + index});
    if (type == typeid(std::uint64_t))
        return Value(handler, std::uint64_t{12345 + static_cast<std::uint64_t>(index)});
    if (type == typeid(float))
        return Value(handler, 0.375f + static_cast<float>(index));
    if (type == typeid(double))
        return Value(handler, 2.25 + index);
    if (type == typeid(Vector2))
        return Value(handler, Vector2{3.0f + static_cast<float>(index), 4.0f});
    if (type == typeid(Color))
        return Value(handler, Color{10, 20, static_cast<std::uint8_t>(30 + index), 40});
    throw std::logic_error(std::string("TestValues cannot make a value of type ") + std::string(handler.Name()));
}

Value TestValues::NonDefault(const DDProperty& property)
{
    Value value = Make(*property.Handler(), "x" + property.Name(), 0);
    if (value == property.Default())
    {
        // A boolean whose default is true.
        if (value.TryAs<bool>() != nullptr)
            return Value(*property.Handler(), false);
        value = Make(*property.Handler(), "y" + property.Name(), 1);
    }
    return value;
}

void TestValues::FillOne(GDObject& target)
{
    for (const DDProperty* property : target.Class().AllProperties())
    {
        if (property->IsOwnedObject() || property->Reference() != DDReferenceKind::None || property->Handler() == nullptr)
            continue;
        if (property->Name() == "Name" || property->Name() == "ChildOrderVal")
            continue;
        target.SetProperty(*property, NonDefault(*property));
    }
}

void TestValues::FillAll(GDObject& object)
{
    FillOne(object);
    for (const auto& component : object.Components())
        FillOne(*component);
}

namespace
{
const DDProperty& Find(const GDObject& object, const std::string& name)
{
    const DDProperty* property = object.FindProperty(name);
    if (property == nullptr)
        throw std::logic_error("no property " + name + " on " + std::string(object.Class().Name()));
    return *property;
}
} // namespace

void TestValues::SetText(GDObject& object, const std::string& property, const std::string& text)
{
    object.SetProperty(Find(object, property), Value(*Find(object, property).Handler(), std::string(text)));
}

void TestValues::SetBool(GDObject& object, const std::string& property, bool value)
{
    object.SetProperty(Find(object, property), Value(*Find(object, property).Handler(), value));
}

void TestValues::SetInt(GDObject& object, const std::string& property, std::int32_t value)
{
    object.SetProperty(Find(object, property), Value(*Find(object, property).Handler(), value));
}

void TestValues::SetFloat(GDObject& object, const std::string& property, float value)
{
    object.SetProperty(Find(object, property), Value(*Find(object, property).Handler(), value));
}

void TestValues::SetDouble(GDObject& object, const std::string& property, double value)
{
    object.SetProperty(Find(object, property), Value(*Find(object, property).Handler(), value));
}

void TestValues::SetEnum(GDObject& object, const std::string& property, const std::string& entry)
{
    const DDProperty& found = Find(object, property);
    const auto* handler = dynamic_cast<const EnumTypeHandler*>(found.Handler());
    if (handler == nullptr || !handler->ValueOf(entry).has_value())
        throw std::logic_error("bad enum entry " + entry + " for " + property);
    object.SetProperty(found, Value(*found.Handler(), *handler->ValueOf(entry)));
}

void TestValues::SetVector2(GDObject& object, const std::string& property, float x, float y)
{
    object.SetProperty(Find(object, property), Value(*Find(object, property).Handler(), Vector2{x, y}));
}

void TestValues::SetColor(GDObject& object, const std::string& property, std::uint8_t r, std::uint8_t g, std::uint8_t b)
{
    object.SetProperty(Find(object, property), Value(*Find(object, property).Handler(), Color{r, g, b, 255}));
}

void TestValues::SetStrings(GDObject& object, const std::string& property, const std::vector<std::string>& items)
{
    const DDProperty& found = Find(object, property);
    const auto& list = static_cast<const ListTypeHandler&>(*found.Handler());
    std::vector<Value> values;
    for (const std::string& item : items)
        values.emplace_back(list.Element(), std::string(item));
    object.SetProperty(found, Value(*found.Handler(), std::move(values)));
}

void TestValues::SetEnums(GDObject& object, const std::string& property, const std::vector<std::string>& entries)
{
    const DDProperty& found = Find(object, property);
    const auto& list = static_cast<const ListTypeHandler&>(*found.Handler());
    const auto& enumHandler = static_cast<const EnumTypeHandler&>(list.Element());
    std::vector<Value> values;
    for (const std::string& entry : entries)
        values.emplace_back(list.Element(), *enumHandler.ValueOf(entry));
    object.SetProperty(found, Value(*found.Handler(), std::move(values)));
}

void TestValues::SetDictionary(GDObject& object, const std::string& property, const std::vector<std::pair<std::string, std::string>>& items)
{
    const DDProperty& found = Find(object, property);
    const auto& dictionary = static_cast<const DictionaryTypeHandler&>(*found.Handler());
    const auto* enumHandler = dynamic_cast<const EnumTypeHandler*>(&dictionary.MappedValue());
    std::vector<std::pair<Value, Value>> values;
    for (const auto& [key, text] : items)
    {
        Value mapped = enumHandler != nullptr ? Value(dictionary.MappedValue(), *enumHandler->ValueOf(text))
                                              : Value(dictionary.MappedValue(), std::string(text));
        values.emplace_back(Value(dictionary.Key(), std::string(key)), std::move(mapped));
    }
    object.SetProperty(found, Value(*found.Handler(), std::move(values)));
}

void TestValues::SetReference(GDObject& object, const std::string& property, const GDObject& target)
{
    const DDProperty& found = Find(object, property);
    object.SetProperty(found, Value(*found.Handler(), ObjectRef{target.Id(), nullptr}));
}

} // namespace RetroManagerTests
