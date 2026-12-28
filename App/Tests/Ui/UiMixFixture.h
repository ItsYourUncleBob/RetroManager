#pragma once

// A real editor (UiFixture) on the made-up mix project of TestMixFixture: two snes games (Mystic Quest has a logo, Zeta Quest has none), a mix "Marquee
// Mix" of 200 x 100 with a solid "Back" layer and a "Logo" layer (FitWithin 100 x 50, centred), a fallback "Plain" (one green layer) and a
// ScraperGameMixConfig "Marquee" with the output tag "marquee". Nothing reaches the network. Include after <doctest/doctest.h>.

#include <chrono>
#include <thread>

#include "Application/GDEApplication.h"
#include "Data/Mix/MixImage.h"
#include "Data/Mix/MixImageFallback.h"
#include "Data/Mix/MixLayer.h"
#include "Data/Scraper/ScraperGameMixConfig.h"
#include "Foundation/GDEInput.h"
#include "Support/TestMixFixture.h"
#include "Support/TestValues.h"
#include "UiTestSupport.h"
#include "Application/GDEJobRunner.h"
#include "Views/RetroEditorExtensions.h"
#include "Views/RetroMediaPanel.h"
#include "Views/RetroMixCommands.h"
#include "Views/RetroMixEditorPanel.h"
#include "Views/RetroScrapeCommands.h"

namespace RetroManagerTests
{

struct UiMixFixture
{
    static constexpr std::chrono::seconds Timeout{60};

    TestMixFixture mix;
    UiFixture ui{true, false};
    RetroManager::RetroEditorExtensions* extensions = nullptr;

    // The ids of what the made-up project holds (the objects of `mix` belong to the project that was saved; the editor opens a copy loaded from disk).
    GenericData::UniqueId mystic;
    GenericData::UniqueId zeta;
    GenericData::UniqueId marquee;
    GenericData::UniqueId plain;
    GenericData::UniqueId back;
    GenericData::UniqueId logo;
    GenericData::UniqueId logoSource;
    GenericData::UniqueId config;

    explicit UiMixFixture(const std::string& name, bool open = true) : mix(name)
    {
        using namespace RetroManager;
        RetroGame* mysticGame = mix.AddGame("Mystic Quest");
        RetroGame* zetaGame = mix.AddGame("Zeta Quest");
        MixGameMediaSource* source = mix.AddSharedGameSource("Logo Source", GameImageMediaType::ClearLogo);
        MixImage* mixImage = mix.AddMix("Marquee Mix", 200, 100);
        MixLayer* backLayer = mix.AddLayer(*mixImage, "Back");
        TestValues::SetEnum(*backLayer, "Kind", "SolidColor");
        TestValues::SetColor(*backLayer, "FillColor", 20, 20, 60);
        TestValues::SetEnum(*backLayer->Transform(), "SizeMode", "Stretch");
        TestValues::SetVector2(*backLayer->Transform(), "FitSize", 200.0f, 100.0f);
        MixLayer* logoLayer = mix.AddLayer(*mixImage, "Logo", source);
        TestValues::SetEnum(*logoLayer->Transform(), "SizeMode", "FitWithin");
        TestValues::SetVector2(*logoLayer->Transform(), "FitSize", 100.0f, 50.0f);
        TestValues::SetVector2(*logoLayer->Transform(), "Anchor", 0.5f, 0.5f);
        TestValues::SetVector2(*logoLayer->Transform(), "Origin", 0.5f, 0.5f);
        MixImageFallback* fallback = mix.AddFallback(*mixImage, "Plain", 200, 100);
        MixLayer* fill = mix.AddLayer(*fallback, "Fill");
        TestValues::SetEnum(*fill, "Kind", "SolidColor");
        TestValues::SetColor(*fill, "FillColor", 0, 200, 0);
        TestValues::SetEnum(*fill->Transform(), "SizeMode", "Stretch");
        TestValues::SetVector2(*fill->Transform(), "FitSize", 200.0f, 100.0f);
        ScraperGameMixConfig* mixConfig = mix.AddMixConfig("Marquee", "marquee", mixImage);
        mix.GiveGameImage(*mysticGame, *source, GameImageMediaType::ClearLogo, 40, 20, GenericData::Color{0, 0, 255, 255});

        mystic = mysticGame->Id();
        zeta = zetaGame->Id();
        marquee = mixImage->Id();
        plain = fallback->Id();
        back = backLayer->Id();
        logo = logoLayer->Id();
        logoSource = source->Id();
        config = mixConfig->Id();
        if (open)
            Open();
    }

    // Saves the made-up project and opens it in the editor with the made-up system table.
    void Open()
    {
        mix.project.Save();
        RetroManager::RetroSystemTableService::Set(mix.project.Table());
        extensions = &RetroManager::RetroEditorExtensions::Install(*ui.editor);
        REQUIRE(ui.editor->Documents().Open(mix.ProjectFolder() / "Test.rmproj"));
        ui.document = ui.editor->Documents().Current();
        REQUIRE(ui.document != nullptr);
        ui.Settle();
    }

    RetroManager::RetroMixEditorPanel& Panel() { return extensions->MixPanel(); }
    GenericData::GDDocument& Document() { return *ui.document; }

    template <class T = GenericData::GDObject>
    T* Find(const GenericData::UniqueId& id)
    {
        return dynamic_cast<T*>(ui.document->Find(id));
    }

    void Select(const GenericData::UniqueId& id)
    {
        GenericData::GDObject* object = ui.document->Find(id);
        REQUIRE(object != nullptr);
        ui.editor->Selection().Set({object});
        ui.Settle();
    }

    // Runs the loop until the panel has no recomposition waiting or running.
    bool WaitIdle()
    {
        const auto end = std::chrono::steady_clock::now() + Timeout;
        ui.editor->Application().ProcessPending();
        while (Panel().IsBusy())
        {
            if (std::chrono::steady_clock::now() > end)
                return false;
            ui.editor->Application().ProcessPending();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ui.Settle();
        return true;
    }

    // Selects, waits for the composite and settles.
    void Show(const GenericData::UniqueId& id)
    {
        Select(id);
        REQUIRE(WaitIdle());
    }

    std::size_t UndoCount() { return ui.editor->Stack().Count(); }

    RetroManager::RetroMediaPanel& Media() { return extensions->MediaPanel(); }
    RetroManager::RetroMixCommands& Commands() { return extensions->Mix(); }

    // Runs the loop until the condition holds; false when the time is up.
    template <class Condition>
    bool PumpUntil(Condition condition)
    {
        const auto end = std::chrono::steady_clock::now() + Timeout;
        while (!condition())
        {
            if (std::chrono::steady_clock::now() > end)
                return false;
            ui.editor->Application().ProcessPending();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return true;
    }

    // Runs the loop until `runs` mix commands have run to their end and nothing runs or waits.
    bool WaitForRuns(std::size_t runs)
    {
        const bool done = PumpUntil([&] {
            return Commands().RunCount() >= runs && !Commands().IsRunning() && !extensions->Scrape().IsBusy() && ui.editor->Application().Jobs().IsIdle();
        });
        ui.Settle();
        ui.Settle();
        return done;
    }

    // Shows the Mix tab in a tall window (so that the canvas has room) and lays the window out.
    void ShowPanel()
    {
        ui.editor->MainWindow().SetLogicalSize({1280.0f, 2400.0f});
        ui.editor->ShowPanel(RetroManager::RetroMixEditorPanel::PanelId, false);
        ui.editor->MainWindow().LayoutNow();
        ui.editor->Application().ProcessPending();
        ui.editor->MainWindow().LayoutNow();
    }

    // Pointer input in window coordinates (the main window).
    GenericData::GDEPointerEvent Pointer(GenericData::GDEEventType type, GenericData::GDEPoint p, GenericData::GDEMouseButton button, bool down,
                                         GenericData::GDEModifiers modifiers = GenericData::GDEModifiers::None) const
    {
        GenericData::GDEPointerEvent event;
        event.type = type;
        event.position = p;
        event.windowPosition = p;
        event.globalPosition = p;
        event.button = button;
        event.buttonsDown = down ? GenericData::WithButton(GenericData::GDEMouseButton::None, GenericData::GDEMouseButton::Left) : GenericData::GDEMouseButton::None;
        event.modifiers = modifiers;
        return event;
    }
    void Inject(const GenericData::GDEPointerEvent& event)
    {
        ui.editor->Application().InjectEvent(ui.editor->MainWindow(), event);
        ui.editor->Application().ProcessPending();
    }
    void MouseDown(GenericData::GDEPoint p, GenericData::GDEModifiers modifiers = GenericData::GDEModifiers::None)
    {
        Inject(Pointer(GenericData::GDEEventType::PointerMove, p, GenericData::GDEMouseButton::None, false));
        Inject(Pointer(GenericData::GDEEventType::PointerDown, p, GenericData::GDEMouseButton::Left, true, modifiers));
    }
    void MouseMove(GenericData::GDEPoint p)
    {
        Inject(Pointer(GenericData::GDEEventType::PointerMove, p, GenericData::GDEMouseButton::None, true));
    }
    void MouseUp(GenericData::GDEPoint p)
    {
        Inject(Pointer(GenericData::GDEEventType::PointerMove, p, GenericData::GDEMouseButton::None, true));
        Inject(Pointer(GenericData::GDEEventType::PointerUp, p, GenericData::GDEMouseButton::Left, false));
    }
    void Key(GenericData::GDEKey key, GenericData::GDEModifiers modifiers = GenericData::GDEModifiers::None)
    {
        GenericData::GDEKeyEvent down;
        down.key = key;
        down.modifiers = modifiers;
        ui.editor->Application().InjectEvent(ui.editor->MainWindow(), down);
        GenericData::GDEKeyEvent up = down;
        up.type = GenericData::GDEEventType::KeyUp;
        ui.editor->Application().InjectEvent(ui.editor->MainWindow(), up);
        ui.editor->Application().ProcessPending();
    }

    // Canvas coordinates to window coordinates.
    GenericData::GDEPoint WindowPoint(double x, double y)
    {
        GenericData::GDECanvasView* canvas = Panel().Canvas();
        const GenericData::GDEPoint local = canvas->CanvasToWidget({static_cast<float>(x), static_cast<float>(y)});
        return canvas->MapToWindow(local);
    }
};

} // namespace RetroManagerTests
