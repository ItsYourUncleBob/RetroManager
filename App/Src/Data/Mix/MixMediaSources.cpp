#include "Data/Mix/MixMediaSources.h"

namespace RetroManager
{

MixMediaSources::MixMediaSources() = default;
MixMediaSources::~MixMediaSources() = default;

void MixMediaSources::OnCreated()
{
    SetName("Mix Media Sources");
}

} // namespace RetroManager
