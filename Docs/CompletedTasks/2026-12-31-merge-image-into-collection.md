# RetroImageTool: add the missing games of a disk image to a collection

Approved by the user on 2026-12-31. Background: `Docs/PlanningDocs/CollectionAsSource.md`, section 8.5. The tool: `Docs/Design/ImageTool.md`.

## Goal

The user points `RetroImageTool` at an image and a collection (a folder with `roms/<system>/`). The first command makes a plan and writes
nothing into the collection; the second copies only what the plan says.

```
RetroImageTool merge-plan  <image> <collection> --out <plan.csv> [--lists <folder>] [--system <id>]...
RetroImageTool merge-apply <plan.csv> <image> <collection> [--dry-run]
```

## Plan

### The plan file

CSV, UTF-8 with BOM, one row per game, made to be opened and edited in a spreadsheet: `action, system, source, target, name, size, hash,
reason, matched`. To accept a row in review the user changes its `action` to `add`; to drop one, to `skip`. `hash` is one text column with a
prefix (`md5:...`) so that a spreadsheet does not turn it into a number. `source` starts with `/roms/`. `--out` is never overwritten and
may not lie inside the collection's `roms`.

| Action | Meaning |
|---|---|
| `add` | will be copied |
| `present` | the collection has this content |
| `possible duplicate` | the collection, or an earlier row, has a game of this title in the system |
| `not a game` | by the import's checks |
| `review` | the user has to decide |

`merge-apply` reads `add` rows only.

### Deciding, per system folder of the image

1. **Left out as a whole**, one line each: arcade systems (as in Compute Hashes) and `daphne`; folders the system table does not know; systems
   the collection does not have (`review` lines are not made for these, only the count).
2. **Units.** One row is a game with everything it needs: an `.m3u`, `.cue` or `.gdi` with the files it names (nested too). For `scummvm`
   the start file with its folder: the subfolder it lies in, or the folder with its stem beside it. A named file that is missing in the
   image: `review`. Links are followed as `extract` does.
3. **Not a game:** `GameFileClassifier`, with the image's game list, as for a source that is not marked complete.
4. **Already there:** same content, from the hashes in the collection's lists (the content of a one-file zip, as everywhere). Else the same
   title in the system, compared with `App/Src/GameNames` including disc and version tags as needed. A file over 64 MB whose title is
   there already is not hashed; the reason says so. A collection file of that name that no list names also counts as there.
5. **Consoles** (everything that is not a home computer or `scummvm`): with `--lists`, `<folder>/<system>/*.dat` are the official lists.
   - Content on the list: `add`.
   - Name on the list, and the content cannot be compared (disc images, `.7z`, a title with several files): `add`, reason "name only".
   - Name on the list but other content, or not on the list, or no list for the system: `review`, each with its own reason.
6. **Home computers and `scummvm`:** `add` when the image's game list names the file; otherwise `review`. Which systems are home computers
   comes from the system table; add a property there if none exists.

A final summary per system: number per action, and the bytes to copy.

### Versions of the same game (added after the first try on a real image)

A try found four SNES games to add; three were in the collection already under another official title (a Japanese title against the
European one, a long against a short title, a translated copy). And 510 of 800 rows in review were only other versions of listed games.
The official lists can say which titles are one game: in a parent/clone DAT an entry has `cloneof="<parent>"`.

- `DatEntry` gets the `cloneof` name; both DAT readers fill it. A DAT without it works as before.
- An entry without `cloneof` is the chosen title of its game; its clones are other versions. The *game* of an entry is its parent.
- **The collection's games:** for each file of the collection, the game of the entry its content is on, else of the entry with its name
  (without translation tags such as `(Translated En)` or `[T-En ...]`).
- After `present`: the row's entry (by content, else by name) belongs to a game the collection has: `possible duplicate`, "the collection
  has another version of this game". The title search also looks for the official title and for the parent's title.
- Else the row's entry is a clone: `review`, "another version is preferred", with the parent's name in `matched`. This comes before the
  rules of point 5; only a chosen title can be `add`.
- Two rows of one game: only the first is `add`, as with equal titles.

Content identifies a game only when the game is one file, that file is not empty and it does not only name other files (`.m3u`,
`.cue`, `.gdi`, `.scummvm`, `.svm`, `.daphne`). This holds against the collection's checksums, earlier rows and the official lists.

ScummVM games have an identity of their own: the id in the start file (`engine:id` or `id`), or the name of an empty one. Equal ids
(unless the engines differ) are `possible duplicate`; where the ids do not settle it, the folder name is a title too.

### Applying

- Each row again: the image file has the size (and the hash, where the row has one) of the plan; the target does not exist. A target with
  the same content is `present`, one with other content a `conflict`. Nothing is ever overwritten or deleted.
- `target` comes from an editable file: it must stay inside `roms/<system>` of the collection, with safe names. Anything else is an error for that row.
- Enough free space is checked before the first copy.
- Copying is `FileExtractor`'s: a partial file, read back and compared, then renamed. A unit whose parts did not all arrive gets no entry.
- After a system's files: its `gamelist.xml` gets the new entries before `</gameList>`: `<path>`, `<name>`, `<crc32>`, `<md5>` in the list's own
  layout, every other byte unchanged. Entries already listed are not added again. Backup, check, temporary file and replace as in "Write
  Missing Checksums to Source" (share that code). A list that is not clean UTF-8 is left alone and reported; no list: one is made.
- `<name>` is the official title without its tags when matched, else the name in the image's list.
- What was done goes as JSON lines to standard output and to `<plan>.applied-<date-time>.jsonl` beside the plan: source, target, hashes,
  image name. The build process of a collection can take that file over.
- `--dry-run` does all checks and writes nothing. Ctrl+C: as in `extract`; running again goes on where it stopped.

A better copy of a game that is there is only named in the plan. Media is not copied.

### Tests (made-up images and folders)

Every action and reason; one-file zip against a list hash; playlist with discs; ScummVM folder; duplicate titles and other regions;
arcade left out; plan edited (review to add; a target with `..`, an absolute path, a device name); file changed since the plan; existing
target same and different; cancel and run again; game list bytes before and after, backup, BOM and CRLF; `merge-plan` and `--dry-run`
leave the collection byte for byte unchanged; quotes, commas and non-ASCII names in the CSV; usage errors and exit codes.

## Status

- [x] `merge-plan`
- [x] `merge-apply`
- [x] Tests; `Docs/Design/ImageTool.md`; the tool's help text
- [x] Debug and Release tests, headless check, static preset builds
- [x] Versions of the same game, content identity and ScummVM ids, with tests; then all test runs again
- [x] Reviewed; tried read-only (`merge-plan`) on a real image

## Notes / Open questions

- Agents never run `merge-apply` on a real collection.
- The collection's manifests and checksum lists are taken care of by its build process, from the applied file.
- How it works, and where it settles what the plan above leaves open: `Docs/Design/ImageTool.md`, "Merging into a collection".
- Playlists and other files that only name files, and folder games, get no `<crc32>` / `<md5>` in the game list.
- `size` in the plan is the total of all files of a game.

## Outcome

Done and verified on 2026-12-31; closed by the user on 2027-01-01.

- `RetroImageTool merge-plan` compares a disk image with a collection and writes a plan; `merge-apply` copies what the plan says and adds it to
  the game lists. Nothing is overwritten or deleted. See `Docs/Design/ImageTool.md`.
- Plans were made from a real image and read through. `merge-apply` has run on test folders only, never on a real collection.
