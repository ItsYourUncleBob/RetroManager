#include "Identify/IdentifyGameKeys.h"

#include "Identify/DatHash.h"
#include "Import/RomScanner.h"
#include "StringUtil.h"

namespace RetroManager
{

IdentifyGameKeys IdentifyGameKeys::Of(const IdentifyGameInfo& game)
{
    IdentifyGameKeys keys;
    keys.crc32 = DatHash::Crc32(game.crc32);
    keys.md5 = DatHash::Md5(game.md5);
    keys.sha1 = DatHash::Sha1(game.sha1);
    keys.defaultName = RomScanner::DefaultNameOfRomPath(game.romPath);
    keys.setName = GenericData::StringUtil::ToLowerAscii(keys.defaultName);
    return keys;
}

} // namespace RetroManager
