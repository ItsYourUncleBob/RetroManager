# Project data

The data model description is added in the documentation step.

## Load and save performance

Plan 5.5 asks whether a project can be held as one object per scraped media record (`ScraperGameMedia` as a child of `ScraperGame`),
or whether those records must become a compact struct list on `ScraperGame`. This section records the measurement that answers it.

### How it was measured

`RetroManagerPerf` (`App/Tests/Perf`, built by CMake, not run by ctest) generates a project with `LargeProjectBuilder`
(`App/Tests/Support`), saves it to a scratch folder in the system temp folder (deleted afterwards unless `--keep`), loads it back in a child
process (so that the peak memory of the load is its own), changes one property of one game through `GDSetPropertyCommand` and the command
stack, saves again, and undoes the change. Output is plain lines `name: value unit`.

```
Build\Win64-Release\Bin\RetroManagerPerf.exe [--systems N] [--games N] [--media N] [--keep] [--breakdown]
```

The default size is the full one. `--breakdown` adds a timer breakdown of the load (see below) and takes much longer in Debug.

### The generated project

| | Count |
|---|---|
| Systems (`RetroSystem` and `ScraperSystem`, ids from the system table) | 40 each |
| `RetroGame` | 50,000 (1,250 per system; ~75 properties, 400-character description, 16 media/source paths, hashes, 2 source references) |
| `ScraperGame` | 50,000 (one per game, `Game` reference to its `RetroGame`) |
| `ScraperGameMedia` | 300,000 (6 per scraped game: URL, CRC, region, storage location, size, `ConfigRef` to a media slot) |
| Objects after load (incl. project, containers, configuration) | 400,099 |
| References (`Game`, `System`, `SourceFor...`, `ConfigRef`) | about 450,000 |

All names and texts are made up ("Game 01234").

| Fact | Value |
|---|---|
| Files on disk | 81 (the project file, 40 `Systems/*.retrosystem.json`, 40 `Scraped/*.scrapersystem.json`) |
| Total size on disk | 378,707,069 bytes (361 MiB) |
| Largest file | 5,654,141 bytes (a scraper system file, 1,250 games and 7,500 media records) |
| Files rewritten when one game's description changes | 1 of 81 (saver outcome and file modification times agree) |
| Files rewritten by a save with no change | 0 |

### Timings

Development machine: AMD Ryzen Threadripper 3970X 32-Core Processor, Windows 11, MSVC. Release is the median of three runs; Debug is
**one** run, because a full-size Debug run takes about 20 minutes with the breakdown (about 10 minutes without it), too long to repeat.

| Step | Release (median of 3) | Debug (1 run) |
|---|---|---|
| Build the project in code | 3.2 s | 42.3 s |
| Full save: plan (serialize every file, compare) | 4.4 s | 148.2 s |
| Full save: write 81 files | 3.5 s | 40.0 s |
| Full save, total | 8.0 s | 188.2 s |
| **Load** | **6.5 s** | 298.4 s |
| Peak process memory during the load | **4,308 MB** | 10,195 MB |
| Process memory after the load | 3,043 MB | 5,106 MB |
| Save plan, nothing changed | 1.4 s | 14.7 s |
| **Save after changing one property of one game** (plan + write) | **3.0 s** (1.4 + 1.6) | 33.8 s (15.9 + 17.9) |
| The change through the command stack / its undo | under 1 ms / under 1 ms | under 1 ms / under 1 ms |
| Peak memory of build + full save | 2,902 MB | 4,998 MB |

The three Release runs agree within 5 % on every line (load 6.32 - 6.61 s, one-change save 3.02 - 3.07 s, peak memory within 1.3 MB).
Undo restores the value; the document then plans one file for rewriting.

### Assessment against the targets

| Target (Release) | Result | |
|---|---|---|
| Load <= 10 s | 6.5 s | met |
| Save after one-game change <= 2 s | 3.0 s | **missed** |
| Peak memory <= 2 GB | 4.3 GB (3.0 GB once loaded) | **missed** |

The condition that plan 5.5 gives for the fallback ("the load-everything loader is too slow") is not met: loading is fast enough. The two missed
targets are about cost per object, not about the child-item layout of the files themselves.

### Where the time goes

**Load, 6.3 s in the run that was broken down** (`--breakdown`, built from the loader's public pieces, so the figures are close but not exact):

| Part | Time |
|---|---|
| Read and parse 81 files on 16 threads (one thread: 2.8 s reading + 2.3 s parsing) | 0.64 s |
| Create the objects from the parsed records (one file after the other; references to objects in other files are resolved while this runs) | 2.7 s |
| Register the tree in the document's indexes and index every reference | 0.50 s |
| Mark the whole tree saved (every property's original value is kept for dirty tracking) | 1.5 s |
| Everything else (attaching, ordering children, post-load, announcing the objects) | about 1.0 s |

**One-game-change save, 3.0 s.** Only one file is written, and writing it is cheap. The cost is two walks over all 400,000 objects: the
plan checks every object for a dirty property (1.4 s, the same as a plan with nothing changed), and executing the plan marks the whole
document saved (1.5 s, the same as the MarkSaved figure above), which together account for 2.9 of the 3.0 s. Serializing and writing the one
file is about 0.15 s.

**Memory.** 3.0 GB resident after the load is about 7.6 KB per object. Part of it is the last-known text of all 81 files that the document keeps
(361 MB); the rest is the objects, each holding its property values plus the original value of every property for dirty tracking
(a `RetroGame` has about 75 properties). The 1.3 GB between the resting size and the 4.3 GB peak is the loader holding the text and the parsed JSON
of all 81 files at once before creating any object.

### What the compact fallback would change

The same program with `--media 0` (50,000 games and 50,000 scraped games, no media records; one Release run) gives the lower bound for the
fallback of plan 5.5, because the media would still have to be read, held and written:

| Release | 300,000 media items (measured) | no media records (measured) | difference |
|---|---|---|---|
| Size on disk | 361 MiB | 164 MiB | 197 MiB |
| Load | 6.5 s | 2.7 s | 3.8 s |
| Memory after load / peak | 3,043 / 4,308 MB | 1,498 / 2,102 MB | 1,545 / 2,206 MB |
| Save after one-game change | 3.0 s | 1.4 s | 1.7 s |

A compact struct list would keep some of that difference (the media text still has to be parsed and stored, about 100 MB as structs, and the
files stay the same size). My estimate, not a measurement: load about 3.3 - 4 s, resting memory about 1.6 GB, peak about 2.3 - 2.5 GB, one-game-change save
about 1.5 s. That would meet the save target, but **not** the memory target on its own, because even with no media at all the peak is 2.1 GB: the
50,000 games and their scraper games account for 1.5 GB resting.

Where the larger savings would come from is the library (`GenericDataEditor`, not changed here):

- the plan's per-object dirty scan and the whole-document `MarkSaved` after a save could be per file (the document already tracks changed files),
  which would take the one-game-change save to about 0.2 s without changing the data layout;
- the loader could release each file's text and parsed JSON once its objects are created, which would remove most of the 1.3 GB above the
  resting size.

### Decision

Left to the user. The measurements say: keep child items for media (load is fast enough and the model stays uniform); the save time and the memory are
within reach through library changes, with the compact fallback as the second lever, which alone would not reach the 2 GB target.
