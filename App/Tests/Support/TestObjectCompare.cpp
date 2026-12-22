#include "Support/TestObjectCompare.h"

#include "GDComponent.h"
#include "GDItem.h"

namespace RetroManagerTests
{

using namespace GenericData;

CompareReport TestObjectCompare::Compare(const GDObject& expected, const GDObject& actual)
{
    CompareReport report;
    CompareObject(expected, actual, report);
    return report;
}

void TestObjectCompare::CompareProperties(const GDObject& expected, const GDObject& actual, CompareReport& report)
{
    for (const DDProperty* property : expected.Class().AllProperties())
    {
        if (!report.firstDifference.empty())
            return;
        if (property->IsOwnedObject() || property->Handler() == nullptr)
            continue;
        ++report.propertiesCompared;
        const Value a = expected.GetProperty(*property);
        const Value b = actual.GetProperty(*property);
        if (!(a == b))
            report.firstDifference = expected.Path() + "." + property->Name() + ": '" + a.ToString() + "' != '" + b.ToString() + "'";
    }
}

void TestObjectCompare::CompareObject(const GDObject& expected, const GDObject& actual, CompareReport& report)
{
    if (!report.firstDifference.empty())
        return;
    ++report.objects;
    report.classes.insert(std::string(expected.Class().Name()));
    if (expected.Class().Name() != actual.Class().Name())
    {
        report.firstDifference = expected.Path() + ": class " + std::string(expected.Class().Name()) + " != " + std::string(actual.Class().Name());
        return;
    }
    // A component's id is not stored in the file.
    if (expected.Class().Kind() != DDClassKind::Component && expected.Id() != actual.Id())
    {
        report.firstDifference = expected.Path() + ": id differs";
        return;
    }
    CompareProperties(expected, actual, report);
    if (expected.Components().size() != actual.Components().size())
    {
        report.firstDifference = expected.Path() + ": component count differs";
        return;
    }
    for (std::size_t i = 0; i < expected.Components().size(); ++i)
        CompareObject(*expected.Components()[i], *actual.Components()[i], report);

    const auto* expectedItem = dynamic_cast<const GDItem*>(&expected);
    const auto* actualItem = dynamic_cast<const GDItem*>(&actual);
    if (expectedItem == nullptr || actualItem == nullptr)
        return;
    if (expectedItem->Children().size() != actualItem->Children().size())
    {
        report.firstDifference = expected.Path() + ": child count " + std::to_string(expectedItem->Children().size()) + " != " +
                                 std::to_string(actualItem->Children().size());
        return;
    }
    for (std::size_t i = 0; i < expectedItem->Children().size(); ++i)
        CompareObject(*expectedItem->Children()[i], *actualItem->Children()[i], report);
}

} // namespace RetroManagerTests
