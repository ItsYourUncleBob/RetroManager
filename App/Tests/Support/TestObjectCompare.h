#pragma once

#include <cstddef>
#include <set>
#include <string>

#include "GDObject.h"

namespace RetroManagerTests
{

// What a comparison of two object trees found.
struct CompareReport
{
    std::string firstDifference;             // empty when the trees are equal
    std::set<std::string> classes;           // every class met, components included
    std::size_t objects = 0;
    std::size_t propertiesCompared = 0;
};

// Compares two trees through the class description: every property of every object and component, and the children in order.
// A reference compares equal when it names the same id.
class TestObjectCompare
{
public:
    TestObjectCompare() = delete;

    static CompareReport Compare(const GenericData::GDObject& expected, const GenericData::GDObject& actual);

private:
    static void CompareObject(const GenericData::GDObject& expected, const GenericData::GDObject& actual, CompareReport& report);
    static void CompareProperties(const GenericData::GDObject& expected, const GenericData::GDObject& actual, CompareReport& report);
};

} // namespace RetroManagerTests
