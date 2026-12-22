#include "Support/TestNewProject.h"

#include "GDCreateCompleters.h"
#include "GDRegistry.h"

namespace RetroManagerTests
{

std::unique_ptr<RetroManager::RetroProject> TestNewProject::Create(GenericData::GDDocument& document)
{
    using namespace GenericData;
    std::unique_ptr<RetroManager::RetroProject> project = GDRegistry::Instance().Create<RetroManager::RetroProject>(CreateMode::New);
    GDCreateCompleters::CompleteRoot(*project, document);
    return project;
}

} // namespace RetroManagerTests
