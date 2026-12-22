#include "Data/RetroProject.h"

#include "Data/RetroApplication.h"
#include "Data/RetroCreateCompleters.h"

namespace RetroManager
{

RetroProject::RetroProject() = default;
RetroProject::~RetroProject() = default;

void RetroProject::OnCreated()
{
    GDProject::OnCreated();
    RetroCreateCompleters::AddFixedChildren(*this);
}

} // namespace RetroManager
