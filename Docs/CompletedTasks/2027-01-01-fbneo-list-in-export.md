# The export also reads FBNeo's own list

Approved by the user on 2027-01-01.

## Goal

An arcade hack may hold only its changed files and then needs its parent set. The export finds parents in MAME's list (`MameListXmlPath`). FBNeo
has sets that MAME does not know, such as some hacks: for these no parent is copied and nothing is said.

## Plan

1. `GamesConfig` gets `FbneoListPath` (file, group Export, next to `MameListXmlPath`): FBNeo's arcade list, the XML DAT that comes with FBNeo
   (Logiqx form: `<game name cloneof romof isbios>` with `<rom>` children; also accept `<machine>`).
2. It is read with the streaming reader and cache of `MameDependencyReader`, extended where the two forms differ. A DAT names the parent in
   `romof`, and in some lists only in `cloneof`: use `cloneof` when `romof` is missing.
3. For the systems `fbneo` and `neogeo` a set is looked up in FBNeo's list first, then in MAME's. Each step of the walk to parents does the same.
   `mame` uses MAME's list only. Nothing changes for a project that leaves the new setting empty.
4. With only FBNeo's list set, `fbneo` and `neogeo` work and a project with `mame` games still gets today's warning for `mame` alone. An unreadable
   list is one problem, as for MAME's.
5. A set of an included game that no list knows gives one note per system: how many, and the first few names. Not serious.
6. Import uses the same lookup to tell BIOS, device and parent sets from games in `fbneo` and `neogeo`.
7. Tests with made-up lists for each point; `Docs/Design/Export.md`, `Import.md`, `ProjectData.md`, `README.md`.

## Status

- [x] Setting and reader
- [x] Export and import use it
- [x] Tests in Debug and Release, headless check
- [x] Design documents, README
- [x] Reviewed

## Notes / Open questions

- The note for sets no list knows (point 5) is given only when `FbneoListPath` is set, so that point 3's "nothing changes" holds.
- The warning for `mame` alone (point 4) says "mame games" where today's says "arcade games".
- The reader keeps the last two lists, so that MAME's is not read again at every export.
- Tried with made-up lists only, not with FBNeo's real DAT.

Checked after the review (2027-01-01): FBNeo's real arcade DAT (8,282 sets) and a full MAME list (48,166) are read together in 2.3 s in Release, and
the three Donkey Kong hacks `dkongpac`, `dkongpe` and `dkongx` all name `dkong`.

## Outcome

Done on 2027-01-01; closed by the user the same day.

- `GamesConfig::FbneoListPath`: for `fbneo` and `neogeo`, export and import look a set up in FBNeo's list first and then in MAME's
  (`ArcadeLists`). With it set, the sets no list knows get one note per system. See `Docs/Design/Export.md` and `Docs/Design/Import.md`.
- Debug and Release tests and the headless check passed. Not yet tried in a real export.
