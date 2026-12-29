# RetroManager assets

The application asset folder of RetroManager. It has the layout of the library's `Assets/` folder (any part may be missing) and is
searched before it (`GDEApplicationOptions::applicationAssetRoots`).

| File | Use |
|---|---|
| `Data/Systems.json` | the system table: the systems the application knows, with their ids, display names, categories, scraper ids and file extensions (`App/Src/Systems`) |
| `Icons/AppIcon.svg` | the window icon (`GDEApplicationOptions::windowIconFile`) |
| `Icons/20/*.svg`, `Icons/24/*.svg` | the class icons of the main classes: `retro_console` (system), `retro_dpad` (game), `retro_tray` (destination), `retro_picture` (mix image); `retro_video` (a play triangle in a frame) and `retro_manual` (a page with text lines) are the kind icons of video and manual cells on the Media tab |
| `Icons/Remap.json` | maps the logical class icon names `system`, `game`, `destination` and `mix_image` to those files; merged over the library's remap file |

All icons are original work, drawn for this repository (a game cartridge, a console, a D-pad, a tray with an arrow, a picture
frame), and are released under the repository's MIT licence like the rest of the repository; they contain nothing from another icon
set. The class icons use the same 960-unit view box and single-colour glyph style as the library's icons so that they tint with the
theme.

`Data/Systems.json` is the system table of the application (plan section 6): `Id` is the stable text id, `CacheId` the integer of
the scrape cache. It is data written for this repository from the facts the application needs (names, ids, file extensions).
