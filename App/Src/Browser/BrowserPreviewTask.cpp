#include "Browser/BrowserPreviewTask.h"

#include <algorithm>
#include <format>
#include <vector>

#include "Browser/BrowserFormat.h"
#include "Browser/PreviewClassifier.h"
#include "StringUtil.h"

namespace RetroManager
{

using GenericData::GDImage;

BrowserPreviewTask::BrowserPreviewTask(std::shared_ptr<const FileSource> source, std::string sharePath, std::uint64_t size, PreviewKind kind, std::uint64_t serial)
    : m_source(std::move(source)), m_sharePath(std::move(sharePath)), m_size(size), m_kind(kind), m_serial(serial)
{
    m_result.kind = kind;
}

void BrowserPreviewTask::Run()
{
    if (m_kind == PreviewKind::Image)
        PreviewImage();
    else if (m_kind == PreviewKind::Text)
        PreviewText();
}

void BrowserPreviewTask::PreviewImage()
{
    if (m_size > PreviewClassifier::MaxImageFileBytes)
    {
        m_result.error = std::format("{} is too large to preview (the limit is {})", BrowserFormat::Size(m_size), BrowserFormat::Size(PreviewClassifier::MaxImageFileBytes));
        return;
    }
    auto file = m_source->OpenFile(m_sharePath);
    if (!file)
    {
        m_result.error = file.error().ToString();
        return;
    }
    auto decoded = GDImage::DecodeSource(**file, PreviewClassifier::MaxImagePixels);
    if (!decoded)
    {
        m_result.error = decoded.error().ToString();
        return;
    }
    const std::shared_ptr<GDImage> picture = *decoded;
    m_result.imageWidth = picture->width;
    m_result.imageHeight = picture->height;
    if (IsCancelled())
        return;
    if (picture->width > PreviewClassifier::MaxPreviewSide || picture->height > PreviewClassifier::MaxPreviewSide)
        m_result.image = GDImage::ScaledToFit(*picture, PreviewClassifier::MaxPreviewSide, PreviewClassifier::MaxPreviewSide);
    else
        m_result.image = picture;
    if (!m_result.image)
        m_result.error = "the picture cannot be scaled for the preview";
}

void BrowserPreviewTask::PreviewText()
{
    auto file = m_source->OpenFile(m_sharePath);
    if (!file)
    {
        m_result.error = file.error().ToString();
        return;
    }
    const std::uint64_t wanted = std::min<std::uint64_t>((*file)->Size(), PreviewClassifier::MaxTextBytes);
    std::vector<std::byte> bytes(static_cast<std::size_t>(wanted));
    if (wanted != 0)
    {
        auto read = (*file)->Read(0, bytes);
        if (!read)
        {
            m_result.error = read.error().ToString();
            return;
        }
        bytes.resize(*read);
    }
    m_result.truncated = (*file)->Size() > bytes.size();
    std::string text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    if (text.find('\0') != std::string::npos)
    {
        m_result.binary = true;
        return;
    }
    // A cut in the middle of a character, or a file in another encoding: drop what is not valid UTF-8 instead of showing broken text.
    if (!GenericData::StringUtil::IsValidUtf8(text))
    {
        std::string cleaned;
        cleaned.reserve(text.size());
        std::size_t i = 0;
        while (i < text.size())
        {
            const unsigned char lead = static_cast<unsigned char>(text[i]);
            const std::size_t length = lead < 0x80 ? 1 : (lead >> 5) == 0x6 ? 2 : (lead >> 4) == 0xE ? 3 : (lead >> 3) == 0x1E ? 4 : 0;
            if (length != 0 && i + length <= text.size() && GenericData::StringUtil::IsValidUtf8(std::string_view(text).substr(i, length)))
            {
                cleaned.append(text, i, length);
                i += length;
            }
            else
            {
                cleaned += '?';
                ++i;
            }
        }
        text = std::move(cleaned);
    }
    m_result.text = std::move(text);
}

} // namespace RetroManager
