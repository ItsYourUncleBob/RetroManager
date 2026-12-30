# Destinations: what each kind means today, and the RetroBat check

Code: `App/Src/Data/Destinations/Destination.h` (the data class, the `DestinationKind` enum is in `App/Src/Data/RetroEnums.h`), `App/Src/Export/` (the
export that reads it). Plan: decisions D19, D25, D26 and section 6. The export itself is in `Docs/Design/Export.md`; this document is about what differs
(and what does not) between the five kinds, and about what must still be checked on a real RetroBat folder.

Every statement below is marked where it comes from:

- **from the code**: read from the source file named, true today;
- **expected, not checked on a RetroBat install**: what RetroBat is expected to do from what is known of it; no RetroBat install was available and the
  network was not used, so none of these was confirmed.

## One layout for every kind (from the code)

`DestinationKind` is `LocalFolder`, `Batocera`, `Knulli`, `RetroBat`, `Recalbox`. **The value is stored in the project and copied into the export's
snapshot (`ExportSnapshotBuilder.cpp`, `ExportDestinationSettings::kind`) and nothing else reads it**: no planner, copier, game list writer, BIOS
planner or dialog branches on it. The tooltip of the property says the same ("supplies defaults and labels only, the output layout is the same for all
kinds"), and `Destination.h` says "Kind only supplies defaults and labels"; today it supplies neither (there are no defaults or labels that depend on
it). So the five kinds behave identically:

| Rule | Behaviour for every kind | Implemented in |
|---|---|---|
| Root | `RootPath` is the folder that holds `roms` and `bios`; it must exist and is never created; not the project folder, not inside or around a folder source | `ExportDestinationCheck`, `ExportSnapshotBuilder` |
| ROMs | `<root>/roms/<system folder>/<ROM files, ROM sets>`; the system folder is the item name of the `RetroSystem` (the same name the sources use, normally the system-table id such as `snes`) | `ExportPlanner`, `RomArtifacts`, `ExportGatherer` |
| Game list | `<root>/roms/<system folder>/gamelist.xml`, merged into the one that is there (never regenerated); the old one copied to `gamelist.xml.retromanager.bak` first; one dialect (the tags of `GameListMerger`: `path`, `name`, `desc`, `rating`, `releasedate`, `developer`, `publisher`, `genre`, `players`, ..., and the 15 media tags) | `GameListMerger`, `ExportPlanner::PlanGameList` |
| Media | published files at `roms/<system>/media/<tag>/<media name>.<ext>`, named `./media/<tag>/...` in the list; media a source carries keep the source's own path below the system folder; videos and manuals use the tags `video` and `manual` | `ExportGatherer`, `ExportPublishList`, `MediaKinds` |
| BIOS | `<root>/bios/...` from the `bios/readme.txt` list of a `UseForBios` source; arcade dependency sets to `<root>/bios/mame` or `<root>/bios/fbneo` | `BiosPlanner` (`Bios/BiosPlanner.cpp`) |
| Device state | `KeepDeviceState` (default on) keeps play count, last played, game time, hidden, favourite and kid-game of entries that exist | `GameListMerger`, `ExportPlanner` |
| Switches | `ExportRoms` (ROMs and game lists), `ExportBios`, `ExportMedia` | `ExportPlanner` (`m_wantRoms`, `m_wantBios`, `m_wantMedia`, `m_wantGameLists`) |
| The device's own files | only files in `<root>/.retromanager/Manifest.json` are ever replaced or removed | `ExportManifest`, `ExportPlanner` |
| Write to a disk image | never; a destination is a folder (D25) | the whole export |

What the data class says about one kind: the `RootPath` tooltip reads "for RetroBat its install folder". That is documentation only: the code takes the
folder as typed and puts `roms` and `bios` below it, for RetroBat as for the others. For a RetroBat install folder this gives
`<RetroBat>/roms/<system>/` and `<RetroBat>/bios/` (from the code).

## Per kind

- **LocalFolder** (from the code): a staging folder or any folder with the layout above. Nothing else.
- **Batocera** (from the code): the layout above, which is the layout the old BatoceraManager wrote. A Batocera `share` (mapped drive or network share)
  is the root: it holds `roms` and `bios`. Checked on the development machine in earlier stages (trial export, `Docs/Design/Export.md`).
- **Knulli** (not checked): same code path as Batocera; the plan records Knulli as taking Batocera's layout unchanged and as unverified by this project.
- **Recalbox** (not checked): same code path; the plan records it as unverified. Recalbox's own front end reads the game list of a system and the
  media tags of the same family; whether it shows every tag RetroManager writes has not been checked.
- **RetroBat**: same code path as Batocera. See the next section.

## RetroBat

What the code does for a RetroBat destination (from the code): exactly the layout of the table above, below the folder typed as `RootPath`.

What RetroBat is expected to want (expected, not checked on a RetroBat install):

| Item | Expected | Matches the code? |
|---|---|---|
| ROM folders | `<RetroBat>\roms\<system>` | yes, if `RootPath` is the install folder |
| BIOS folder | `<RetroBat>\bios` | yes |
| Game list | `gamelist.xml` in `roms\<system>` is read by RetroBat's EmulationStation (a copy under `<RetroBat>\emulationstation\.emulationstation\gamelists\<system>` is also read by that front end if it exists, and then may take precedence) | the code writes only the first; if a gamelists copy exists on the device it is not touched |
| Paths in the list | relative to the system folder, `./media/...` | yes |
| Media folders | the paths in the list decide; RetroBat's own scraper writes under `roms\<system>\media\...` with tags such as `images`, `videos`, `thumbnails`, `marquees` | RetroManager names the folder after the tag (`media/image/`, `media/thumbnail/`, `media/video/`, ...), which are read through the paths of the list, so the folder name should not matter |
| Tags | `image`, `thumbnail`, `marquee`, `video`, `fanart`, `titleshot`, `manual`, `wheel`, `mix`, `boxart`, `boxback`, `cartridge`, `magazine`, `map`, `bezel` | the code writes the same 15 (`ImportMediaKinds`); whether this RetroBat version shows each one is not known |
| System folder names | the same names as Batocera for the common systems (`snes`, `nes`, `megadrive`, `psx`, ...) | the code uses the project's system folder name; the system table's ids follow Batocera's folder names; differences for individual systems on RetroBat are not known |
| Hidden or device files | RetroBat may add files of its own in the system folders | untouched (not in the manifest) |

**Is the code wrong for RetroBat?** Nothing seen in the code is plainly wrong for RetroBat, and nothing could be proved wrong without a RetroBat
folder, so **no code was changed**. It is recorded as an open point: nothing in the project has ever written to a RetroBat folder.

### Checklist for a real RetroBat folder

Use a copy of a RetroBat folder, or an empty destination folder first, never the only copy of a collection.

1. Make a destination of kind `RetroBat` whose folder is the RetroBat install folder (the one with `roms`, `bios` and `emulationstation`). Run
   **Collection > Export > Export Data** and read the plan before saying yes.
2. After the export, the system folders under `roms` are the ones RetroBat already had (same spelling). Note any system whose folder RetroBat
   names differently.
3. Start RetroBat: do the games appear with their names and descriptions (the `gamelist.xml` in `roms\<system>` was read)?
4. Is there a second game list under `emulationstation\.emulationstation\gamelists\<system>` that RetroBat prefers? If so, which one does the list show?
5. Do the pictures show (`image`, `thumbnail`, `marquee`, `fanart`, `titleshot`, `boxart`, `boxback`, `wheel`, `mix`)? Which tags does the theme use?
6. Do videos play (`video`) and does a game offer its manual (`manual`)?
7. Do the BIOS files RetroManager copies to `bios` (and `bios\mame`, `bios\fbneo` for arcade) satisfy the emulators? Note any that RetroBat looks
   for in another folder.
8. Run Export Data a second time: the plan should say everything is kept and write nothing.
9. Mark a game as a favourite in RetroBat, run Export Data again: the favourite should still be there (`KeepDeviceState`).
10. Report what differs; a difference becomes a profile (below), not a code branch on the kind.

## Where a difference would go

The plan (section 6) keeps the possibility of a small `DestinationProfiles.json` for a real difference (a system folder name, a tag a front end
ignores). It was not built. If the checklist finds one, the profile is chosen by `Destination.Kind`, which today is the only thing the kind could
decide. ES-DE, which differs (media folders and list location), would be the first real profile and would be a new kind.

## Related

`Docs/Design/Export.md` (layout, manifest, plan, game list merge, BIOS), `Docs/Design/Sources.md` (the source side of the same layouts).
