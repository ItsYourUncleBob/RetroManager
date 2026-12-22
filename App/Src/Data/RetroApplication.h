#pragma once
#include "GDClassRegistry.h"

namespace RetroManager
{

// Registers the application the RetroManager data classes belong to; it is stamped into every saved file ("$app",
// "$descriptionVersion", "$breakingVersion").
class RetroApplication
{
public:
    RetroApplication() = delete;

    static constexpr const char* Name = "RetroManager";
    static constexpr int DescriptionVersion = 1;
    static constexpr int BreakingVersion = 1;

private:
    static inline const bool s_registered = ::GenericData::GDClassRegistry::Instance().AddApplication(Name, DescriptionVersion, BreakingVersion);
};

} // namespace RetroManager
