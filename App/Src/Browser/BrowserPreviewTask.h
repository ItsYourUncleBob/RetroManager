#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "Browser/BrowserPreviewResult.h"
#include "GDWorkerTask.h"
#include "Sources/FileSource.h"

namespace RetroManager
{

// Prepares the preview of one file on a worker: decodes a picture through the library's decoder (reading from the source as the decoder
// asks, with the size limits of PreviewClassifier), or reads the first few kilobytes of a text file.
class BrowserPreviewTask : public GenericData::GDWorkerTask
{
public:
    // `serial` identifies the request: the browser shows only the answer to the newest one.
    BrowserPreviewTask(std::shared_ptr<const FileSource> source, std::string sharePath, std::uint64_t size, PreviewKind kind, std::uint64_t serial);

    void Run() override;

    std::uint64_t Serial() const { return m_serial; }
    const std::string& SharePathText() const { return m_sharePath; }
    // After delivery.
    BrowserPreviewResult& Result() { return m_result; }

private:
    void PreviewImage();
    void PreviewText();

    std::shared_ptr<const FileSource> m_source;
    std::string m_sharePath;
    std::uint64_t m_size;
    PreviewKind m_kind;
    std::uint64_t m_serial;
    BrowserPreviewResult m_result;
};

} // namespace RetroManager
