#include "Views/RetroAddLocalMediaDialog.h"

#include <format>

#include "Application/GDEEditorApplication.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Documents/GDEDocumentManager.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "Layout/GDEBoxLayout.h"
#include "Log.h"
#include "Path.h"
#include "Scraper/Media/LocalMedia.h"
#include "Scraper/Media/MediaTypeNames.h"
#include "StringUtil.h"
#include "Systems/RetroSystemTableService.h"
#include "Widgets/GDEButton.h"
#include "Widgets/GDECheckBox.h"
#include "Widgets/GDEDropdown.h"
#include "Widgets/GDELabel.h"
#include "Widgets/GDETextField.h"

namespace RetroManager
{

using namespace GenericData;

RetroAddLocalMediaDialog::RetroAddLocalMediaDialog(GDEEditorApplication& editor, const UniqueId& ownerId, bool isSystem)
    : GDEDialog(editor.MainWindow(), "Add Local Media", {620.0f, 300.0f}),
      m_editor(editor),
      m_document(editor.Documents().Current()),
      m_ownerId(ownerId),
      m_isSystem(isSystem)
{
    std::string owner = "(gone)";
    if (m_document != nullptr)
    {
        if (isSystem)
        {
            if (const auto* system = dynamic_cast<const RetroSystem*>(m_document->Find(ownerId)))
            {
                owner = std::string(system->Name());
                m_systemTypes = LocalMedia::MissingSystemTypes(*system);
                for (const SystemImageMediaType type : m_systemTypes)
                    m_typeNames.push_back(MediaTypeNames::Display(type));
            }
        }
        else if (const auto* game = dynamic_cast<const RetroGame*>(m_document->Find(ownerId)))
        {
            owner = std::string(game->Name());
            m_gameTypes = LocalMedia::MissingGameTypes(*game);
            for (const GameImageMediaType type : m_gameTypes)
                m_typeNames.push_back(MediaTypeNames::Display(type));
        }
    }
    SetTitle("Add Local Media - " + owner);

    auto body = std::make_unique<GDEWidget>("retroAddLocalMediaBody");
    auto bodyLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Vertical);
    GDEBoxLayout* column = bodyLayout.get();
    body->SetLayout(std::move(bodyLayout));

    auto* intro = body->AddChild(std::make_unique<GDELabel>(m_typeNames.empty()
                                                                ? "There is nothing to add: this already has an image of every media type."
                                                                : "A picture from your own folders, for a media type that this has no image of yet. The file stays where it is."));
    intro->SetWordWrap(true);
    column->AddWidget(intro, 0.0f);

    auto* typeRow = body->AddChild(std::make_unique<GDEWidget>("retroAddLocalMediaType"));
    auto typeLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Horizontal);
    GDEBoxLayout* typeBox = typeLayout.get();
    typeRow->SetLayout(std::move(typeLayout));
    auto* typeCaption = typeRow->AddChild(std::make_unique<GDELabel>("Media type:"));
    m_type = typeRow->AddChild(std::make_unique<GDEDropdown>());
    m_type->SetToolTip("The types this has no image of yet");
    m_type->SetItems(m_typeNames);
    m_type->SetCurrentIndex(m_typeNames.empty() ? -1 : 0);
    typeBox->AddWidget(typeCaption, 0.0f);
    typeBox->AddWidget(m_type, 1.0f);
    column->AddWidget(typeRow, 0.0f);

    auto* fileRow = body->AddChild(std::make_unique<GDEWidget>("retroAddLocalMediaFile"));
    auto fileLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Horizontal);
    GDEBoxLayout* fileBox = fileLayout.get();
    fileRow->SetLayout(std::move(fileLayout));
    auto* fileCaption = fileRow->AddChild(std::make_unique<GDELabel>("File:"));
    m_file = fileRow->AddChild(std::make_unique<GDETextField>());
    m_file->SetPlaceholder("The image file");
    m_file->SetToolTip("The path of the image file; it is used where it is and not copied");
    m_browse = fileRow->AddChild(std::make_unique<GDEButton>("Browse..."));
    fileBox->AddWidget(fileCaption, 0.0f);
    fileBox->AddWidget(m_file, 1.0f);
    fileBox->AddWidget(m_browse, 0.0f);
    column->AddWidget(fileRow, 0.0f);

    m_preferred = body->AddChild(std::make_unique<GDECheckBox>("Make preferred"));
    m_preferred->SetToolTip("Pin this picture for its type, so that a later scrape chooses it again");
    column->AddWidget(m_preferred, 0.0f);

    m_error = body->AddChild(std::make_unique<GDELabel>());
    m_error->SetWordWrap(true);
    m_error->SetColorToken("@Error");
    column->AddWidget(m_error, 1.0f);
    SetContent(std::move(body));

    m_add = AddButton("Add", GDEDialogResult::None, true);
    m_cancel = AddButton("Cancel", GDEDialogResult::Cancel);
    m_browse->Clicked.Connect(this, &RetroAddLocalMediaDialog::OnBrowseClicked);
    m_add->Clicked.Connect(this, &RetroAddLocalMediaDialog::OnAddClicked);
    m_file->TextChanged.Connect(this, &RetroAddLocalMediaDialog::OnTextChanged);
    m_editor.Documents().DocumentClosing.Connect(this, &RetroAddLocalMediaDialog::OnDocumentClosing);
    UpdateButtons();
}

RetroAddLocalMediaDialog::~RetroAddLocalMediaDialog() = default;

void RetroAddLocalMediaDialog::UpdateButtons()
{
    // Add is on whenever there is a type to add; an empty file field is answered with an error, not with a disabled button.
    m_add->SetEnabled(!m_typeNames.empty());
    m_type->SetEnabled(!m_typeNames.empty());
    m_browse->SetEnabled(!m_typeNames.empty());
}

void RetroAddLocalMediaDialog::OnTextChanged(const std::string& text)
{
    (void)text;
    m_error->SetText("");
    UpdateButtons();
}

void RetroAddLocalMediaDialog::Browse()
{
    m_fileDialog = std::make_unique<GDEFileDialog>(GDEFileDialog::Mode::OpenFile);
    m_fileDialog->SetTitle("Add Local Media");
    m_fileDialog->SetFilters({{"Images", "png;jpg;jpeg;gif;bmp;tga;webp;svg"}, {"All files", "*"}});
    m_fileDialog->Accepted.Connect(this, &RetroAddLocalMediaDialog::OnFileChosen);
    m_fileDialog->Cancelled.Connect(this, &RetroAddLocalMediaDialog::OnFileCancelled);
    m_fileDialog->Open(this);
}

void RetroAddLocalMediaDialog::OnFileChosen(const std::vector<std::filesystem::path>& files)
{
    if (files.empty())
        return;
    m_file->SetText(Path::ToUtf8(files.front()));
    m_error->SetText("");
    UpdateButtons();
}

void RetroAddLocalMediaDialog::ShowError(const std::string& text)
{
    Log::Error() << "Add Local Media: " << text;
    m_error->SetText(text);
    m_editor.ShowStatusMessage("Add Local Media: " + text);
}

bool RetroAddLocalMediaDialog::Add()
{
    if (m_document == nullptr || IsClosed())
        return false;
    const int index = m_type->CurrentIndex();
    if (index < 0 || index >= static_cast<int>(m_typeNames.size()))
    {
        ShowError("There is no media type to add");
        return false;
    }
    const std::string path(StringUtil::Trim(m_file->Text()));
    if (path.empty())
    {
        ShowError("Choose an image file first");
        return false;
    }
    const std::filesystem::path file = Path::FromUtf8(path);
    const bool preferred = m_preferred->IsChecked();
    std::expected<SelectionResult, Error> result = std::unexpected(Error("Nothing was added"));
    if (m_isSystem)
    {
        const auto* system = dynamic_cast<const RetroSystem*>(m_document->Find(m_ownerId));
        if (system == nullptr)
        {
            ShowError("The system is not in the project any more");
            return false;
        }
        result = LocalMedia::AddSystemMedia(*m_document, m_editor.Stack(), RetroSystemTableService::Table(), *system,
                                            m_systemTypes[static_cast<std::size_t>(index)], file, preferred);
    }
    else
    {
        const auto* game = dynamic_cast<const RetroGame*>(m_document->Find(m_ownerId));
        if (game == nullptr)
        {
            ShowError("The game is not in the project any more");
            return false;
        }
        result = LocalMedia::AddGameMedia(*m_document, m_editor.Stack(), RetroSystemTableService::Table(), *game, m_gameTypes[static_cast<std::size_t>(index)], file,
                                          preferred);
    }
    if (!result)
    {
        ShowError(std::string(result.error().Message()));
        return false;
    }
    m_added = *result;
    const std::string text = std::format("Add Local Media: {} added as {}", Path::ToUtf8(file.filename()), m_typeNames[static_cast<std::size_t>(index)]);
    Log::Info() << text;
    m_editor.ShowStatusMessage(text);
    GDEDialog::Close(GDEDialogResult::Ok);
    return true;
}

void RetroAddLocalMediaDialog::OnDocumentClosing(GDDocument& document)
{
    if (&document != m_document)
        return;
    m_document = nullptr;
    GDEDialog::Close(GDEDialogResult::Close);
}

} // namespace RetroManager
