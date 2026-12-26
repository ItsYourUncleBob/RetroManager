#pragma once

#include "ImageTool/ImageToolContext.h"
#include "ImageTool/ImageToolOptions.h"
#include "Sources/FileSource.h"

namespace RetroManager
{

// hash <image> (<path>... | --from-list <file> | -) [--raw]: CRC-32, MD5 and SHA-1 of files read inside the image, nothing extracted.
// A .zip with exactly one file in it is hashed by that file's bytes (the rule of the application's ROM hashing), unless --raw. One
// line per file {"path","size","crc32","md5","sha1","hashed":"file|zip-entry","entry"}, a failure line for a file that cannot be read,
// then the summary. Exit code 0, or 1 when any file failed.
class HashCommand
{
public:
    HashCommand() = delete;

    [[nodiscard]] static int Run(const ImageToolOptions& options, ImageToolContext& context, const FileSource& source);
};

} // namespace RetroManager
