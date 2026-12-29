#pragma once

// The enums of the RetroManager data model. The order of the first four is stored in the scrape cache (survey 4.2) and must
// never change: new values are appended at the END only. RetroEnumsTests pins every integer.

#include "Data/RetroDataBase.h"

namespace RetroManager
{

// What a scraped game medium shows (cache field "mediaType"). 0..47. The last three are not pictures: Video, VideoNormalized and Manual are files that are\n// copied, never decoded (MediaKinds says which is which); they were appended in stage 10 and records written before them load unchanged.
GD_ENUM(GameImageMediaType, Screenshot, TitleScreen, GameSelectScreen, GameOverScreen, HighScoreScreen, BoxFront, BoxBack, BoxSpine, Box3D,
        BoxTexture, CartFront, CartBack, Cart3D, Disc, Disc3D, MediaTexture, ClearLogo, LogoHD, WheelCarbon, WheelSteel, SteamGrid, Marquee,
        ScreenMarquee, ScreenMarqueeSmall, FanartBackground, FanartBoxFront, FanartBoxBack, FanartCartFront, FanartCartBack, FanartDisc, FlyerFront,
        FlyerBack, ArcadeCabinet, ArcadeControlPanel, ArcadeControlsInfo, ArcadeCircuitBoard, MixV1, MixV2, Bezel16x9, Bezel4x3, Map, Banner, Square,
        Poster, Icon, Video, VideoNormalized, Manual)

// What a scraped system image shows (cache field "systemMediaType"). 0..14.
GD_ENUM(SystemImageMediaType, SystemLogo, SystemLogoSvg, SystemLogoMonochromeSvg, SystemWheel, SystemPhoto, SystemController, SystemIllustration,
        System3DRender, SystemBackground, SystemBanner, SystemMarquee, SystemDefaultBox, SystemDefaultCart, SystemDefault3DBox, SystemDefault3DCart)

// Which scraper produced a cached media file (cache field "source"; old name MediaSource). Pixelcade is new and appended; a
// Pixelcade match is recorded as Local in the cache, which has no Pixelcade value (plan 5.7).
GD_ENUM(MediaSource, Unknown, ScreenScraper, LaunchBox, Local, Pixelcade)

// The region vocabulary of the scraper (cache field "region" is text; the enum is used by RegionPriority and RegionOverride).
GD_ENUM(RegionEnum, Any, World, NorthAmerica, Europe, Japan)

// Which source a media candidate may come from: a preference, not an identity (the old ImageSource). PixelcadeOnly is new.
GD_ENUM(ImageSource, Any, ScreenScraperFirst, LaunchBoxFirst, ScreenScraperOnly, LaunchBoxOnly, PixelcadeOnly)

// How a dimension search ranks candidates whose size is near PreferredDimensions.
GD_ENUM(DimensionMatch, Density, AspectRatio, PreferSmallest)

// How important a media slot is: drives the missing-media icon in the tree.
GD_ENUM(MediaPriority, Low, Medium, High)

// Which kinds of system a scraper system configuration applies to (the old SystemType; not used to filter yet).
GD_ENUM(SystemCategory, All, Console, Arcade, Handheld, Computer, Pinball, Other)

// Whether the metadata map of a source lists the kinds to take or the kinds to leave out.
GD_ENUM(MetaDataListMode, Include, Exclude)

// Where the value of a RetroGame text field came from (plan 5.3). Precedence: User, then a scraper, then Identified, then Source. Identified is a
// name taken from a DAT file by Identify Games. ScrapedScreenScraper and ScrapedLaunchBox say which scraper wrote the value (Scrape Metadata); Scraped
// is the older, general value and means the same as either. Appended (stored by name, never renumber).
GD_ENUM(MetadataOrigin, Source, Scraped, User, Identified, ScrapedScreenScraper, ScrapedLaunchBox)

// What identifying a game against the DAT files found out. NotChecked: never identified, or the game has no hashes.
GD_ENUM(DumpStatus, NotChecked, Known, Unknown)

// What a Destination is; supplies defaults and labels only (plan 5.4).
GD_ENUM(DestinationKind, LocalFolder, Batocera, Knulli, RetroBat, Recalbox)

// How a mix layer is filtered when scaled.
GD_ENUM(TextureFilterMode, Bilinear, Nearest)

// What a mix layer draws: the media it refers to, or a solid colour (plan 5.7; drawn in a later stage).
GD_ENUM(MixLayerKind, Media, SolidColor)

// How the box of a placed item is derived from its natural content size.
GD_ENUM(SizeFitMode, Natural, FitWithin, Stretch)

// Which part of the source image an ImageClip crop window is anchored to.
GD_ENUM(ClipAnchor, TopLeft, TopCenter, TopRight, CenterLeft, Center, CenterRight, BottomLeft, BottomCenter, BottomRight)

// How an ImageResize scales.
GD_ENUM(ResizeMethod, Uniform, Horizontal, Vertical)

} // namespace RetroManager
