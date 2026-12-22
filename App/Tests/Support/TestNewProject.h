#pragma once

#include <memory>

#include "Data/RetroProject.h"
#include "GDDocument.h"

namespace RetroManagerTests
{

// Makes the root of a new project the way File > New does: through the registry, then the library completes the fixed containers
// (GD_CLASS_FIXED). `document` is the document the root is about to become the root of.
class TestNewProject
{
public:
    TestNewProject() = delete;

    static std::unique_ptr<RetroManager::RetroProject> Create(GenericData::GDDocument& document);
};

} // namespace RetroManagerTests
