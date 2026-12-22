// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <set>
#include <string>

#include "DDClass.h"
#include "GDDescription.h"
#include "GDDocument.h"
#include "GDLoader.h"
#include "Support/TestFolder.h"
#include "Support/TestObjectCompare.h"
#include "Support/TestProjectBuilder.h"

using namespace GenericData;
using namespace RetroManagerTests;

namespace
{

// The concrete (creatable) classes of RetroManager: every class below GDItem or GDComponent that the library does not define.
std::set<std::string> ConcreteClasses()
{
    std::set<std::string> names;
    for (const DDClass* cls : GDDescription::Instance().Classes())
    {
        const bool ours = cls->InheritsFrom("GDItem") || cls->InheritsFrom("GDComponent");
        if (ours && !cls->IsAbstract() && !cls->Name().starts_with("GD"))
            names.insert(cls->Name());
    }
    return names;
}

void CheckRoundTrip(TestProjectMode mode, const std::string& folderName)
{
    const TestFolder folder(folderName);
    TestProjectBuilder built(mode);
    built.Save(folder.Path(), "Round");

    GDDocument loaded("Loaded");
    GDLoader loader(GDDescription::Instance());
    REQUIRE(loader.LoadProject(loaded, folder.Path()).has_value());
    CHECK(loader.Problems().empty());
    REQUIRE(loaded.Root() != nullptr);

    const CompareReport report = TestObjectCompare::Compare(*built.Document().Root(), *loaded.Root());
    CHECK_MESSAGE(report.firstDifference.empty(), report.firstDifference);
    CHECK(report.propertiesCompared > 400);
    // Every concrete class took part in the comparison.
    for (const std::string& name : ConcreteClasses())
        CHECK_MESSAGE(report.classes.contains(name), name << " is not in the round-trip project");
}

} // namespace

TEST_CASE("Every property of every class survives save and load")
{
    CheckRoundTrip(TestProjectMode::EveryProperty, "RoundTripAll");
}

TEST_CASE("The small project survives save and load")
{
    CheckRoundTrip(TestProjectMode::Small, "RoundTripSmall");
}

TEST_CASE("The every-property project really sets every property away from its default")
{
    TestProjectBuilder built(TestProjectMode::EveryProperty);
    std::set<std::string> referencesSet;
    std::set<std::string> referencesAll;
    for (GDObject* object : built.Items().project->Subtree())
    {
        for (const DDProperty* property : object->Class().AllProperties())
        {
            if (property->IsOwnedObject() || property->Handler() == nullptr)
                continue;
            const std::string label = std::string(object->Class().Name()) + "." + property->Name();
            const Value value = object->GetProperty(*property);
            if (property->Reference() != DDReferenceKind::None)
            {
                referencesAll.insert(std::string(property->OwningClass().Name()) + "." + property->Name());
                if (!(value == property->Default()))
                    referencesSet.insert(std::string(property->OwningClass().Name()) + "." + property->Name());
                continue;
            }
            if (property->Name() == "Name" || property->Name() == "ChildOrderVal")
                continue;
            CHECK_MESSAGE(!(value == property->Default()), label << " is still at its default");
        }
    }
    CHECK(referencesAll == referencesSet);
    CHECK(referencesAll.size() == 21);
}
