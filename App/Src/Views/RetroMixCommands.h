#pragma once

#include <string>
#include <string_view>

#include "Signals.h"
#include "UniqueId.h"

namespace GenericData
{
class GDDocument;
class GDEEditorApplication;
class GDEMenuModel;
class GDEMessageDialog;
enum class GDEDialogResult;
} // namespace GenericData

namespace RetroManager
{

class RetroScrapeCommands;
class RetroServiceCommands;

// The mix commands: the "Mix" submenu of the Collection menu and the context entry of the Mixes node.
//
//   Add Marquee Mix   the marquee mix of the old tool as a starting point (MarqueeMixTemplate), one undo step
//
// The pictures of mixes are composed where they are shown (the Mix and Media tabs) and by the export; there is nothing to generate here.
class RetroMixCommands : public GenericData::SignalReceiver
{
public:
    static constexpr std::string_view AddMarqueeMixId = "Retro.AddMarqueeMix";
    static constexpr std::string_view MenuTitle = "&Mix";
    static constexpr std::string_view MixesClassName = "MixData";

    RetroMixCommands(GenericData::GDEEditorApplication& editor, RetroServiceCommands& services, RetroScrapeCommands& scrape);
    ~RetroMixCommands() override;
    RetroMixCommands(const RetroMixCommands&) = delete;
    RetroMixCommands& operator=(const RetroMixCommands&) = delete;

    void BuildMenu(GenericData::GDEMenuModel& model) const;

    void AddMarqueeMix();

    [[nodiscard]] bool CanAddMarqueeMix() const;

    // The text last written to the Output panel, the status bar text, and how many commands ran to their end.
    [[nodiscard]] const std::string& LastLogText() const { return m_lastLog; }
    [[nodiscard]] const std::string& LastStatus() const { return m_lastStatus; }
    [[nodiscard]] std::size_t RunCount() const { return m_runCount; }
    [[nodiscard]] GenericData::GDEMessageDialog* MessageDialog() const { return m_message; }

private:
    void Register(GenericData::GDEEditorApplication& editor, std::string_view id, const char* label, const char* description, void (RetroMixCommands::*run)(),
                  bool (RetroMixCommands::*can)() const);
    void Fail(const std::string& command, const std::string& text);
    void OnMessageClosed(GenericData::GDEDialogResult result);
    void Report(const std::string& text, const std::string& status);

    GenericData::GDEEditorApplication& m_editor;
    RetroServiceCommands& m_services;
    RetroScrapeCommands& m_scrape;
    std::string m_lastLog;
    std::string m_lastStatus;
    std::size_t m_runCount = 0;
    GenericData::GDEMessageDialog* m_message = nullptr;
    GenericData::Connection m_messageClosed;
};

} // namespace RetroManager
