#include "Views/RetroLegacyImportDialog.h"

#include "Application/GDEEditorApplication.h"
#include "Import/Legacy/LegacyImportRunner.h"
#include "Layout/GDEBoxLayout.h"
#include "Log.h"
#include "Path.h"
#include "StringUtil.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDELabel.h"
#include "Widgets/GDETextField.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

// A labelled row: caption, text field, and a Browse button when `browse` is not null.
GDETextField* AddRow(GDEWidget& body, GDEBoxLayout& column, const std::string& id, const std::string& caption, const std::string& placeholder,
                     const std::string& toolTip, GDEButton** browse)
{
    auto* row = body.AddChild(std::make_unique<GDEWidget>(id));
    auto layout = std::make_unique<GDEBoxLayout>(GDEOrientation::Horizontal);
    GDEBoxLayout* box = layout.get();
    row->SetLayout(std::move(layout));
    auto* label = row->AddChild(std::make_unique<GDELabel>(caption));
    label->SetMinimumSize({130.0f, 0.0f});
    auto* field = row->AddChild(std::make_unique<GDETextField>());
    field->SetPlaceholder(placeholder);
    field->SetToolTip(toolTip);
    box->AddWidget(label, 0.0f);
    box->AddWidget(field, 1.0f);
    if (browse != nullptr)
    {
        *browse = row->AddChild(std::make_unique<GDEButton>("Browse..."));
        box->AddWidget(*browse, 0.0f);
    }
    column.AddWidget(row, 0.0f);
    return field;
}

} // namespace

RetroLegacyImportDialog::RetroLegacyImportDialog(GDEEditorApplication& editor) : GDEDialog(editor.MainWindow(), "Import Legacy Project", {680.0f, 330.0f}), m_editor(editor)
{
    auto body = std::make_unique<GDEWidget>("retroLegacyImportBody");
    auto bodyLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Vertical);
    GDEBoxLayout* column = bodyLayout.get();
    body->SetLayout(std::move(bodyLayout));

    auto* intro = body->AddChild(std::make_unique<GDELabel>("Makes a new project from the files of the old tools. The old files are only read and are not changed."));
    intro->SetWordWrap(true);
    column->AddWidget(intro, 0.0f);

    m_games = AddRow(*body, *column, "retroLegacyImportGames", "Game project:", "The .batoceraproj file", "The project file of the old BatoceraManager (required)", &m_gamesBrowse);
    m_scraper = AddRow(*body, *column, "retroLegacyImportScraper", "Scraper project:", "The .scraperproj file (optional)",
                       "The project file of the old RetroScraper: its configuration, mixes and scraped media (optional)", &m_scraperBrowse);
    m_folder = AddRow(*body, *column, "retroLegacyImportFolder", "New project folder:", "A new or empty folder",
                      "The folder the new project is written to: it must be new or empty, must not hold a project and must not be the folder of the old files", &m_folderBrowse);
    m_name = AddRow(*body, *column, "retroLegacyImportName", "Project name:", "The name of the new project",
                    "The name of the new project; the project file is named after it", nullptr);

    m_error = body->AddChild(std::make_unique<GDELabel>());
    m_error->SetWordWrap(true);
    m_error->SetColorToken("@Error");
    column->AddWidget(m_error, 1.0f);
    SetContent(std::move(body));

    m_import = AddButton("Import", GDEDialogResult::None, true);
    m_cancel = AddButton("Cancel", GDEDialogResult::Cancel);
    m_gamesBrowse->Clicked.Connect(this, &RetroLegacyImportDialog::OnBrowseGames);
    m_scraperBrowse->Clicked.Connect(this, &RetroLegacyImportDialog::OnBrowseScraper);
    m_folderBrowse->Clicked.Connect(this, &RetroLegacyImportDialog::OnBrowseFolder);
    m_import->Clicked.Connect(this, &RetroLegacyImportDialog::OnImportClicked);
    m_games->TextChanged.Connect(this, &RetroLegacyImportDialog::OnTextChanged);
    m_scraper->TextChanged.Connect(this, &RetroLegacyImportDialog::OnTextChanged);
    m_folder->TextChanged.Connect(this, &RetroLegacyImportDialog::OnTextChanged);
    m_name->TextChanged.Connect(this, &RetroLegacyImportDialog::OnTextChanged);
}

RetroLegacyImportDialog::~RetroLegacyImportDialog() = default;

LegacyImportRequest RetroLegacyImportDialog::CurrentRequest() const
{
    LegacyImportRequest request;
    const std::string games(StringUtil::Trim(m_games->Text()));
    const std::string scraper(StringUtil::Trim(m_scraper->Text()));
    const std::string folder(StringUtil::Trim(m_folder->Text()));
    if (!games.empty())
        request.batoceraFile = Path::FromUtf8(games);
    if (!scraper.empty())
        request.scraperFile = Path::FromUtf8(scraper);
    if (!folder.empty())
        request.projectFolder = Path::FromUtf8(folder);
    request.projectName = std::string(StringUtil::Trim(m_name->Text()));
    return request;
}

void RetroLegacyImportDialog::OnTextChanged(const std::string& text)
{
    (void)text;
    m_error->SetText("");
}

void RetroLegacyImportDialog::BrowseGames() { Browse(Target::Games); }
void RetroLegacyImportDialog::BrowseScraper() { Browse(Target::Scraper); }
void RetroLegacyImportDialog::BrowseFolder() { Browse(Target::Folder); }

void RetroLegacyImportDialog::Browse(Target target)
{
    m_target = target;
    m_fileDialog = std::make_unique<GDEFileDialog>(target == Target::Folder ? GDEFileDialog::Mode::Folder : GDEFileDialog::Mode::OpenFile);
    switch (target)
    {
    case Target::Games:
        m_fileDialog->SetTitle("Choose the game project of the old tools");
        m_fileDialog->SetFilters({{"BatoceraManager projects", "batoceraproj"}, {"All files", "*"}});
        break;
    case Target::Scraper:
        m_fileDialog->SetTitle("Choose the scraper project of the old tools");
        m_fileDialog->SetFilters({{"RetroScraper projects", "scraperproj"}, {"All files", "*"}});
        break;
    case Target::Folder:
        m_fileDialog->SetTitle("Choose the folder of the new project");
        break;
    }
    m_fileDialog->Accepted.Connect(this, &RetroLegacyImportDialog::OnFileChosen);
    m_fileDialog->Cancelled.Connect(this, &RetroLegacyImportDialog::OnFileCancelled);
    m_fileDialog->Open(this);
}

void RetroLegacyImportDialog::OnFileChosen(const std::vector<std::filesystem::path>& files)
{
    if (files.empty())
        return;
    const std::string text = Path::ToUtf8(files.front());
    switch (m_target)
    {
    case Target::Games:
        m_games->SetText(text);
        // The project is named after the file until a name is typed.
        if (StringUtil::Trim(m_name->Text()).empty())
            m_name->SetText(Path::ToUtf8(files.front().stem()));
        break;
    case Target::Scraper:
        m_scraper->SetText(text);
        break;
    case Target::Folder:
        m_folder->SetText(text);
        break;
    }
    m_error->SetText("");
}

bool RetroLegacyImportDialog::Accept()
{
    if (IsClosed())
        return false;
    const LegacyImportRequest request = CurrentRequest();
    const std::expected<void, Error> valid = LegacyImportRunner::Validate(request);
    if (!valid)
    {
        const std::string text = valid.error().ToString();
        Log::Error() << "Import Legacy Project: " << text;
        m_error->SetText(text);
        m_editor.ShowStatusMessage("Import Legacy Project: " + text);
        return false;
    }
    m_request = request;
    Close(GDEDialogResult::Ok);
    return true;
}

} // namespace RetroManager
