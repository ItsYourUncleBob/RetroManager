#pragma once

// Shared helpers of the UI tests: a real editor under SDL's dummy video driver on a copy of the small test project, and the property
// panel in a window of its own. Include after <doctest/doctest.h>.

#include <chrono>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "Application/GDEApplication.h"
#include "Application/GDEEditorApplication.h"
#include "Application/GDEWindow.h"
#include "Documents/GDEDocumentManager.h"
#include "Documents/GDEObjectPathResolver.h"
#include "GDCommandStack.h"
#include "GDDescription.h"
#include "GDDocument.h"
#include "GDObject.h"
#include "GDSelection.h"
#include "Properties/GDEPropertyPanel.h"
#include "Properties/GDERowWidget.h"
#include "Support/TestFolder.h"
#include "Systems/RetroSystemTableService.h"
#include "Views/RetroEditorExtensions.h"

namespace RetroManagerTests
{

// An editor with a copy of App/Tests/Data/SmallProject open (the original is never written), the system table loaded from the
// application assets, and the property panel in a tall window so that every row is on screen.
struct UiFixture
{
    TestFolder folder{"UiFixture"};
    std::unique_ptr<GenericData::GDEEditorApplication> editor;
    GenericData::GDDocument* document = nullptr;
    GenericData::GDEWindow* window = nullptr;
    GenericData::GDEPropertyPanel* panel = nullptr;

    // `loadTable` false leaves the system table empty, as when Systems.json could not be loaded.
    explicit UiFixture(bool loadTable = true, bool openProject = true)
    {
        RetroManager::RetroSystemTableService::Clear();
        if (loadTable)
        {
            const auto loaded = RetroManager::RetroSystemTableService::Load(std::filesystem::path(RETRO_ASSETS_DIR) / "Data");
            REQUIRE(loaded.has_value());
        }
        using namespace GenericData;
        GDEEditorOptions options;
        options.application.assetsRoot = GD_ASSETS_ROOT;
        options.application.applicationAssetRoots = {std::filesystem::path(RETRO_ASSETS_DIR)};
        options.application.windowIconFile = "Icons/AppIcon.svg";
        options.application.videoDriver = "dummy";
        options.settingsPath = folder.Path() / "Settings.json";
        options.rootClassName = "RetroProject";
        options.applicationName = "RetroManagerUiTests";
        options.applicationTitle = "Retro Manager";
        options.description = &GDDescription::Instance();
        std::expected<std::unique_ptr<GDEEditorApplication>, Error> created = GDEEditorApplication::Create(options);
        REQUIRE(created.has_value());
        editor = std::move(*created);
        editor->Application().ProcessPending();

        if (openProject)
        {
            const std::filesystem::path copy = folder.Path() / "Project";
            std::error_code ec;
            std::filesystem::copy(std::filesystem::path(RETRO_TEST_DATA_DIR) / "SmallProject", copy, std::filesystem::copy_options::recursive, ec);
            REQUIRE_MESSAGE(!ec, "cannot copy the small project: " << ec.message());
            REQUIRE(editor->Documents().Open(copy));
            document = editor->Documents().Current();
            REQUIRE(document != nullptr);
        }

        GDEWindowOptions windowOptions;
        windowOptions.title = "Properties test";
        windowOptions.size = {560.0f, 1200.0f};
        windowOptions.createRenderer = false;
        window = editor->Application().AddWindow(std::make_unique<GDEWindow>(windowOptions));
        auto owner = std::make_unique<GDEPropertyPanel>(editor->Settings(), editor->Documents(), editor->Selection(), editor->Stack(),
                                                       *editor->Options().description);
        panel = owner.get();
        window->SetRoot(std::move(owner));
        editor->Stack().SetMergeWindow(std::chrono::seconds(0));
        Settle();
    }

    // Closes the test window first: its panel refers to the editor's selection and stack.
    ~UiFixture()
    {
        RetroManager::RetroEditorExtensions::Uninstall();
        RetroManager::RetroSystemTableService::Clear();
        if (editor != nullptr && window != nullptr)
        {
            editor->Application().DeleteLater(window);
            editor->Application().ProcessPending();
        }
    }
    UiFixture(const UiFixture&) = delete;
    UiFixture& operator=(const UiFixture&) = delete;

    // Lays the window out and delivers what is pending.
    void Settle()
    {
        editor->Application().ProcessPending();
        window->LayoutNow();
    }

    // The object with a display path ("Games/Systems/snes"); fails the test when there is none.
    GenericData::GDObject& Find(std::string_view path) const
    {
        GenericData::GDObject* object = GenericData::GDEObjectPathResolver::Resolve(*document, path);
        REQUIRE_MESSAGE(object != nullptr, "no object " << path);
        return *object;
    }

    // Selects the object with this path and settles the panel.
    void Select(std::string_view path)
    {
        editor->Selection().Set({&Find(path)});
        Settle();
    }

    // The row of a property of the selection, of the wanted type; fails the test when there is none.
    template <class Row = GenericData::GDERowWidget>
    Row& RowOf(const std::string& name) const
    {
        auto* row = dynamic_cast<Row*>(panel->FindRow(name));
        REQUIRE_MESSAGE(row != nullptr, "no row of that type for " << name);
        return *row;
    }

    // A property of an object as text.
    std::string Text(std::string_view path, const std::string& property) const
    {
        const std::expected<GenericData::Value, GenericData::Error> value = Find(path).GetProperty(property);
        REQUIRE(value.has_value());
        return value->ToString();
    }
};

} // namespace RetroManagerTests
