#pragma once

#include <string_view>

#include "GameNames/LaunchBoxRecord.h"

namespace RetroManager
{

// What LaunchBoxRecordReader reports to.
class LaunchBoxRecordSink
{
public:
    virtual ~LaunchBoxRecordSink() = default;

    // True when the text of this child element of a record is needed (the others, the overviews above all, are skipped unread).
    virtual bool WantsField(std::string_view recordType, std::string_view field) const = 0;
    // A record has ended.
    virtual void OnRecord(const LaunchBoxRecord& record) = 0;
};

} // namespace RetroManager
