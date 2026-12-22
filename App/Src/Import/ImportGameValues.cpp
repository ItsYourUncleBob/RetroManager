#include "Import/ImportGameValues.h"

#include <algorithm>

#include "Data/Games/RetroGame.h"
#include "ReferenceTypeHandler.h"

namespace RetroManager
{

using GenericData::ObjectRef;
using GenericData::UniqueId;

namespace
{

const std::string& MediaPath(const RetroGame& game, std::size_t i)
{
    switch (i)
    {
    case 0: return game.ImagePath();
    case 1: return game.ThumbnailPath();
    case 2: return game.MarqueePath();
    case 3: return game.FanartPath();
    case 4: return game.BoxbackPath();
    case 5: return game.BezelPath();
    case 6: return game.MapPath();
    case 7: return game.MixPath();
    case 8: return game.TitleshotPath();
    case 9: return game.WheelPath();
    case 10: return game.MagazinePath();
    case 11: return game.CartridgePath();
    case 12: return game.BoxartPath();
    case 13: return game.VideoPath();
    default: return game.ManualPath();
    }
}

UniqueId MediaSourceOf(const RetroGame& game, std::size_t i)
{
    switch (i)
    {
    case 0: return game.SourceForImagePathRef().id;
    case 1: return game.SourceForThumbnailPathRef().id;
    case 2: return game.SourceForMarqueePathRef().id;
    case 3: return game.SourceForFanartPathRef().id;
    case 4: return game.SourceForBoxbackPathRef().id;
    case 5: return game.SourceForBezelPathRef().id;
    case 6: return game.SourceForMapPathRef().id;
    case 7: return game.SourceForMixPathRef().id;
    case 8: return game.SourceForTitleshotPathRef().id;
    case 9: return game.SourceForWheelPathRef().id;
    case 10: return game.SourceForMagazinePathRef().id;
    case 11: return game.SourceForCartridgePathRef().id;
    case 12: return game.SourceForBoxartPathRef().id;
    case 13: return game.SourceForVideoPathRef().id;
    default: return game.SourceForManualPathRef().id;
    }
}

void PutMedia(RetroGame& game, std::size_t i, const std::string& path, UniqueId source)
{
    const ObjectRef ref{source, nullptr};
    switch (i)
    {
    case 0: game.SetImagePath(path); game.SetSourceForImagePathRef(ref); break;
    case 1: game.SetThumbnailPath(path); game.SetSourceForThumbnailPathRef(ref); break;
    case 2: game.SetMarqueePath(path); game.SetSourceForMarqueePathRef(ref); break;
    case 3: game.SetFanartPath(path); game.SetSourceForFanartPathRef(ref); break;
    case 4: game.SetBoxbackPath(path); game.SetSourceForBoxbackPathRef(ref); break;
    case 5: game.SetBezelPath(path); game.SetSourceForBezelPathRef(ref); break;
    case 6: game.SetMapPath(path); game.SetSourceForMapPathRef(ref); break;
    case 7: game.SetMixPath(path); game.SetSourceForMixPathRef(ref); break;
    case 8: game.SetTitleshotPath(path); game.SetSourceForTitleshotPathRef(ref); break;
    case 9: game.SetWheelPath(path); game.SetSourceForWheelPathRef(ref); break;
    case 10: game.SetMagazinePath(path); game.SetSourceForMagazinePathRef(ref); break;
    case 11: game.SetCartridgePath(path); game.SetSourceForCartridgePathRef(ref); break;
    case 12: game.SetBoxartPath(path); game.SetSourceForBoxartPathRef(ref); break;
    case 13: game.SetVideoPath(path); game.SetSourceForVideoPathRef(ref); break;
    default: game.SetManualPath(path); game.SetSourceForManualPathRef(ref); break;
    }
}

} // namespace

ImportGameValues ImportGameValues::FromGame(const RetroGame& game)
{
    ImportGameValues v;
    v.name = game.Name();
    v.romPath = game.RomPath();
    v.description = game.Description();
    v.rating = game.Rating();
    v.releaseDate = game.ReleaseDate();
    v.developer = game.Developer();
    v.publisher = game.Publisher();
    v.genre = game.Genre();
    v.genreId = game.GenreId();
    v.players = game.Players();
    v.language = game.Language();
    v.region = game.Region();
    v.playMode = game.PlayMode();
    v.family = game.Family();
    v.arcadeSystemName = game.ArcadeSystemName();
    v.sortName = game.SortName();
    v.tags = game.Tags();
    v.screenScraperId = game.ScreenScraperId();
    v.gameId = game.GameId();
    v.crc32 = game.Crc32();
    v.md5 = game.Md5();
    v.sha1 = game.Sha1();
    v.cheevosHash = game.CheevosHash();
    v.cheevosId = game.CheevosId();
    v.isFavorite = game.IsFavorite();
    v.isHidden = game.IsHidden();
    v.isKidGame = game.IsKidGame();
    v.playCount = game.PlayCount();
    v.lastPlayed = game.LastPlayed();
    v.gameTime = game.GameTime();
    v.multiDisk = game.MultiDisk();
    for (std::size_t i = 0; i < ImportMediaKinds::Count; ++i)
    {
        v.media[i] = MediaPath(game, i);
        v.sourceForMedia[i] = MediaSourceOf(game, i);
    }
    for (const auto& [tag, path] : game.CustomMediaPaths())
        v.customMedia[tag] = path;
    v.sourceForRom = game.SourceForRomRef().id;
    for (const auto& [field, origin] : game.MetadataOrigins())
    {
        if (origin != MetadataOrigin::Source)
            v.protectedFields.push_back(field);
    }
    return v;
}

void ImportGameValues::ApplyTo(RetroGame& game) const
{
    game.SetName(name);
    game.SetRomPath(romPath);
    game.SetDescription(description);
    game.SetRating(rating);
    game.SetReleaseDate(releaseDate);
    game.SetDeveloper(developer);
    game.SetPublisher(publisher);
    game.SetGenre(genre);
    game.SetGenreId(genreId);
    game.SetPlayers(players);
    game.SetLanguage(language);
    game.SetRegion(region);
    game.SetPlayMode(playMode);
    game.SetFamily(family);
    game.SetArcadeSystemName(arcadeSystemName);
    game.SetSortName(sortName);
    game.SetTags(tags);
    game.SetScreenScraperId(screenScraperId);
    game.SetGameId(gameId);
    game.SetCrc32(crc32);
    game.SetMd5(md5);
    game.SetSha1(sha1);
    game.SetCheevosHash(cheevosHash);
    game.SetCheevosId(cheevosId);
    game.SetIsFavorite(isFavorite);
    game.SetIsHidden(isHidden);
    game.SetIsKidGame(isKidGame);
    game.SetPlayCount(playCount);
    game.SetLastPlayed(lastPlayed);
    game.SetGameTime(gameTime);
    game.SetMultiDisk(multiDisk);
    for (std::size_t i = 0; i < ImportMediaKinds::Count; ++i)
        PutMedia(game, i, media[i], sourceForMedia[i]);
    if (!customMedia.empty() || !game.CustomMediaPaths().empty())
    {
        auto& custom = game.CustomMediaPathsMutable();
        custom.assign(customMedia.begin(), customMedia.end());
    }
    game.SetSourceForRomRef(ObjectRef{sourceForRom, nullptr});
}

bool ImportGameValues::IsProtected(std::string_view field) const
{
    return std::find(protectedFields.begin(), protectedFields.end(), field) != protectedFields.end();
}

} // namespace RetroManager
