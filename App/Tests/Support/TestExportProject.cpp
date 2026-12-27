#include "Support/TestExportProject.h"

#include <doctest/doctest.h>

#include <fstream>
#include <sstream>

#include "Data/Destinations/Destinations.h"
#include "Export/ExportFileTimes.h"
#include "Export/ExportService.h"
#include "GDRegistry.h"

namespace RetroManagerTests
{

using namespace GenericData;
using namespace RetroManager;

TestExportProject::TestExportProject(const std::string& name) : m_project(name) {}

void TestExportProject::WriteSourceFile(const std::string& source, const std::string& system, const std::string& relative, const std::string& text, std::int64_t time)
{
    const std::filesystem::path file = SourcePath(source, system, relative);
    TestImportProject::WriteFile(file, text);
    if (time != 0)
        REQUIRE(ExportFileTimes::Set(file, time));
}

std::filesystem::path TestExportProject::SourcePath(const std::string& source, const std::string& system, const std::string& relative)
{
    return m_project.FilesRoot() / source / "roms" / system / relative;
}

void TestExportProject::AddFolderSource(const std::string& name)
{
    m_project.AddFolder(name, "files/" + name, true, true);
}

std::filesystem::path TestExportProject::DestinationRoot(const std::string& name) const
{
    return m_project.Root() / ("dest_" + name);
}

Destination* TestExportProject::AddDestination(const std::string& name)
{
    GDItem* destinations = nullptr;
    for (const auto& child : m_project.Document().Root()->Children())
    {
        if (dynamic_cast<Destinations*>(child.get()) != nullptr)
            destinations = child.get();
    }
    REQUIRE(destinations != nullptr);
    auto destination = GDRegistry::Instance().Create<Destination>(CreateMode::New);
    destination->SetName(name);
    const std::filesystem::path root = DestinationRoot(name);
    std::filesystem::create_directories(root);
    destination->SetRootPath(root.generic_string());
    Destination* raw = destination.get();
    REQUIRE(destinations->AddChild(std::move(destination)).has_value());
    return raw;
}

void TestExportProject::ImportAll()
{
    m_project.Run(m_project.Request(ImportCommandKind::ImportData));
}

ExportRequest TestExportProject::Request(Destination* destination, ExportMode mode)
{
    ExportRequest request;
    request.destination = destination->Id();
    request.mode = mode;
    return request;
}

ExportRunPlan TestExportProject::Plan(Destination* destination, ExportMode mode)
{
    std::expected<ExportRunPlan, Error> plan = ExportService::Plan(m_project.Document(), Request(destination, mode), m_project.Table());
    REQUIRE_MESSAGE(plan.has_value(), (plan ? "" : plan.error().ToString()));
    return std::move(*plan);
}

ExportRunResult TestExportProject::Export(Destination* destination, ExportMode mode, const ExportOptions& options)
{
    ExportRunPlan plan = Plan(destination, mode);
    return ExportService::Execute(std::move(plan), options);
}

std::string TestExportProject::ReadText(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return "<missing>";
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

bool TestExportProject::Exists(const std::filesystem::path& file)
{
    std::error_code ec;
    return std::filesystem::exists(file, ec);
}

} // namespace RetroManagerTests
