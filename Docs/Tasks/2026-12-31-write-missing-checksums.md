# Write missing checksums into a source; drop the `ar_sprg.zip` rule

Approved by the user on 2026-12-31. Background: `Docs/PlanningDocs/CollectionAsSource.md`, section 6.1.

## Goal

1. **`ar_sprg.zip` is an ordinary game.** The import skips it by a fixed rule from the old tool; MAME lists it as a runnable game.
2. **A command fills missing checksums in the game lists of a source.** It fills only empty fields, shows first what it would do, and keeps
   a backup. It is separate from Compute Hashes, which goes on writing only into the project.

## Plan

### 1. The rule

Remove `ImportOptions::skipRomPathContaining`, its use in `ImportPlanner.cpp`, and its mention in the summary text (`ImportResult.cpp`), in
the test and in `Docs/Design/Import.md`. If `ImportOptions` is then empty, remove it. Entries without a ROM path are still skipped and counted.

### 2. "Write Missing Checksums to Source..."

- **Where:** a command on a `RetroFilesSource`, in its context menu and beside Compute Hashes in the main menu. Enabled for exactly one
  selected source.
- **Refused, with a message that says why:** a source with `NeverWriteIntoSource` (the message names the setting to switch off), and a
  source inside a disk image or otherwise not writable. Nothing is touched before this is checked.
- **Step 1, look (worker, reads only the lists):** for each system folder of the source that has a `gamelist.xml`, count the entries, the
  entries with an empty or absent `<crc32>` or `<md5>`, and those left out with the reason.
- **Left out:** arcade systems (as in Compute Hashes); ROM paths that are missing on disk, are folders, or lead outside the system folder;
  files that only name other files: `.m3u`, `.cue`, `.gdi`, `.scummvm`, `.daphne`.
- **Step 2, preview (dialog):** one row per system with something to fill: check box, system, games in the list, to fill, left out. A line
  with the totals and one saying that a backup is kept and that this cannot be undone with Undo. Nothing to fill: a message instead.
- **Step 3, compute (background job, can be cancelled):** hashes the files with `RomHasher` through the ROM index, never taking values
  from the project. The index is always the one beside the project, so that nothing but the list and its backup is written into the source.
- **Step 4, write, one system at a time, as soon as its files are hashed:**
  1. Read the list again. If its bytes are not those of step 1, report it and leave this system alone.
  2. Put the values into the bytes. Every other byte stays: BOM, line endings, indentation, order, comments, unknown elements. An empty
     element gets the value; an absent one is added after the last child of the entry, on its own line with that child's indentation and
     the file's line ending. Upper-case hex.
  3. Check the new bytes before writing: they parse, have the same entries in the same order, and differ only in the filled fields.
  4. Copy the old list to `gamelist.xml.<YYYYMMDD-HHMMSS>.bak` beside it, never over an existing file.
  5. Write a temporary file in the same folder, then replace the list. On failure the old list stays and the temporary file goes.
- **Only UTF-8 lists** (with or without BOM). Anything else, or a list that does not parse cleanly, is reported and left alone.
- **Files that fail to hash** are reported; the others are still written. Cancelling keeps the systems already written, and says so.
- **Result:** per system the entries filled and the backup's name; the problems.

UI-free classes in `App/Src/Hashing` or `App/Src/GameLists`; the byte editing is one pure class (bytes and values in, bytes out).

### Tests (made-up data, temporary folders)

- The editor: BOM and CRLF; LF; an entry on one line; `<md5/>`, `<md5></md5>`, only one of the two missing; a filled field is never
  changed; comments, CDATA and entities; `<folder>` entries; duplicate paths; a list that is already complete gives identical bytes.
- The run: backup equals the old file; the source holds no other new file; a list changed in between is left alone; a source marked
  `NeverWriteIntoSource` is refused and untouched; cancel; missing file; zip with one entry gets the content's hash; arcade left out.
- UI: enabled only for one source; the preview's rows; the refusal message.
- `ar_sprg.zip` is imported like any other set.

## Status

- [x] 1 the rule removed
- [x] 2 the command, with tests
- [x] Design docs: `Import.md`, `Sources.md` (or where Compute Hashes is described), plan reference not needed
- [x] Debug and Release tests, headless check
- [x] Reviewed, and tried on a copy of the one system without checksums: all 928 entries filled with the right values, nothing else changed
- [ ] The user has run it on the collection

## Notes / Open questions

- Never run against a real collection by an agent; the user runs it.
- A zip that cannot be read is reported and not filled, although Compute Hashes would store the hash of the file.
