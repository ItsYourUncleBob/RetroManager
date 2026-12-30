# Export and destinations

[Back to the index](index.md)

A destination is a folder. Add one under **Destinations** in the tree (right-click, Add Child) and set:

- **Kind**: LocalFolder, Batocera, Knulli, RetroBat or Recalbox. Today all five write the same layout.
- **RootPath**: the folder that holds `roms` and `bios` (for a RetroBat folder, its install folder). It must exist; RetroManager never creates it.
- **ExportRoms**, **ExportBios**, **ExportMedia** and **KeepDeviceState** (keeps play counts, favourites and the like found on the device).

## Commands

- **Collection > Export > Export Data**: everything. It makes a plan, shows it, and writes only after you agree. Running it again changes only
  what changed.
- **Collection > Export > Export Metadata Only**: pictures and game lists, not ROMs or BIOS files.
- **Collection > Export > Export Gamelists**: only the `gamelist.xml` files, merged into the ones that are there.

## What it writes

`roms/<system>/` with the ROMs, `gamelist.xml`, and `media/<tag>/`; and `bios/`. The game list is merged, never rewritten from nothing: entries and
tags RetroManager does not own stay. The list that was there is copied to `gamelist.xml.retromanager.bak` first. A manifest in `.retromanager`
records what RetroManager wrote, and only those files are ever replaced or removed.

For what differs between kinds, see the design note *Destinations* in the repository (`Docs/Design/Destinations.md`).

Next: [Importing a project of the old tools](legacy-projects.md).
