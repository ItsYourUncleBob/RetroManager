#include "Views/Jobs/RetroJobLog.h"

#include "Log.h"
#include "StringUtil.h"

namespace RetroManager
{

void RetroJobLog::WriteSummary(std::string_view text)
{
    for (const std::string_view line : GenericData::StringUtil::Split(text, '\n'))
    {
        if (line.starts_with("  problem:") || line.starts_with("  skipped:") || line.starts_with("  failed:"))
            GenericData::Log::Warning() << line;
        else
            GenericData::Log::Info() << line;
    }
}

} // namespace RetroManager
