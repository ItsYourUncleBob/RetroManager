#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "DDProperty.h"
#include "GDObject.h"
#include "Value.h"

namespace RetroManagerTests
{

// Makes values for tests: a non-default value for any property (driven by its handler), and typed setters by property name.
class TestValues
{
public:
    TestValues() = delete;

    // A value of the property's type that differs from its default. References are not made here (the builder links them).
    static GenericData::Value NonDefault(const GenericData::DDProperty& property);
    // Gives every plain property of the object and of its components a non-default value, except Name and the child order.
    static void FillAll(GenericData::GDObject& object);

    static void SetText(GenericData::GDObject& object, const std::string& property, const std::string& text);
    static void SetBool(GenericData::GDObject& object, const std::string& property, bool value);
    static void SetInt(GenericData::GDObject& object, const std::string& property, std::int32_t value);
    static void SetFloat(GenericData::GDObject& object, const std::string& property, float value);
    static void SetDouble(GenericData::GDObject& object, const std::string& property, double value);
    // An enum property by entry name.
    static void SetEnum(GenericData::GDObject& object, const std::string& property, const std::string& entry);
    static void SetVector2(GenericData::GDObject& object, const std::string& property, float x, float y);
    static void SetColor(GenericData::GDObject& object, const std::string& property, std::uint8_t r, std::uint8_t g, std::uint8_t b);
    static void SetStrings(GenericData::GDObject& object, const std::string& property, const std::vector<std::string>& items);
    // A list of enum entry names.
    static void SetEnums(GenericData::GDObject& object, const std::string& property, const std::vector<std::string>& entries);
    // A string-keyed dictionary of strings, or of enum entry names when the property's values are an enum.
    static void SetDictionary(GenericData::GDObject& object, const std::string& property,
                              const std::vector<std::pair<std::string, std::string>>& items);
    // A reference property: the target is named by id (the document resolves the pointer).
    static void SetReference(GenericData::GDObject& object, const std::string& property, const GenericData::GDObject& target);

private:
    static void FillOne(GenericData::GDObject& target);
    static GenericData::Value Make(const GenericData::TypeHandler& handler, const std::string& tag, int index);
};

} // namespace RetroManagerTests
