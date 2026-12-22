#include "Views/ImageBrowser/RetroBrowserPreview.h"

#include "Layout/GDEBoxLayout.h"
#include "Widgets/GDEImageView.h"
#include "Widgets/GDETextArea.h"

namespace RetroManager
{

using namespace GenericData;

RetroBrowserPreview::RetroBrowserPreview() : GDEWidget("browserPreview")
{
    auto layout = std::make_unique<GDEBoxLayout>(GDEOrientation::Vertical);
    GDEBoxLayout* column = layout.get();
    column->SetMargins(GDEInsets{0.0f, 0.0f, 0.0f, 0.0f});
    SetLayout(std::move(layout));

    auto details = std::make_unique<GDETextArea>();
    m_details = details.get();
    m_details->SetReadOnly(true);
    m_details->SetVisibleLines(6);
    m_details->SetWordWrap(true);
    column->AddWidget(AddChild(std::move(details)), 0.0f);

    auto image = std::make_unique<GDEImageView>();
    m_image = image.get();
    m_image->SetPlaceholder("Select a file to see it here");
    column->AddWidget(AddChild(std::move(image)), 1.0f);

    auto text = std::make_unique<GDETextArea>();
    m_text = text.get();
    m_text->SetReadOnly(true);
    m_text->SetVisibleLines(12);
    m_text->SetWordWrap(false);
    m_text->SetVisible(false);
    column->AddWidget(AddChild(std::move(text)), 1.0f);
}

void RetroBrowserPreview::SetDetails(const std::string& text)
{
    m_details->SetText(text);
}

void RetroBrowserPreview::ShowMessage(const std::string& text)
{
    m_text->SetVisible(false);
    m_text->SetText({});
    m_image->SetVisible(true);
    m_image->SetImage(nullptr);
    m_image->SetPlaceholder(text);
    InvalidateLayout();
}

void RetroBrowserPreview::ShowImage(GDImageHandle image)
{
    m_text->SetVisible(false);
    m_text->SetText({});
    m_image->SetVisible(true);
    m_image->SetImage(std::move(image));
    InvalidateLayout();
}

void RetroBrowserPreview::ShowText(const std::string& text)
{
    m_image->SetVisible(false);
    m_image->SetImage(nullptr);
    m_text->SetVisible(true);
    m_text->SetText(text);
    InvalidateLayout();
}

bool RetroBrowserPreview::IsShowingImage() const
{
    return m_image->IsVisible() && m_image->Image() != nullptr;
}

bool RetroBrowserPreview::IsShowingText() const
{
    return m_text->IsVisible();
}

} // namespace RetroManager
