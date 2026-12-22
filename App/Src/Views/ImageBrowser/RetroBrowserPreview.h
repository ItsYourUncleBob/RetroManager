#pragma once

#include <string>

#include "GDImage.h"
#include "Widgets/GDEWidget.h"

namespace GenericData
{
class GDEImageView;
class GDETextArea;
} // namespace GenericData

namespace RetroManager
{

// The preview area of the image browser: the details of the selected entry (name, path, size, date, link) above, and below them either
// a picture, the start of a text file, or a short message ("Loading preview...", why there is none).
class RetroBrowserPreview : public GenericData::GDEWidget
{
public:
    RetroBrowserPreview();

    void SetDetails(const std::string& text);
    // A message in the place of the preview (no picture is shown).
    void ShowMessage(const std::string& text);
    void ShowImage(GenericData::GDImageHandle image);
    void ShowText(const std::string& text);

    GenericData::GDEImageView* ImageView() const { return m_image; }
    GenericData::GDETextArea* TextView() const { return m_text; }
    GenericData::GDETextArea* DetailsView() const { return m_details; }
    bool IsShowingImage() const;
    bool IsShowingText() const;

private:
    GenericData::GDETextArea* m_details = nullptr;
    GenericData::GDEImageView* m_image = nullptr;
    GenericData::GDETextArea* m_text = nullptr;
};

} // namespace RetroManager
