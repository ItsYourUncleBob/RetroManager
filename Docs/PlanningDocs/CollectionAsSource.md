# The 1g1r collection as RetroManager's source: findings and recommendation

Status: **analysis of 2026-12-30, with the user's decisions of 2026-12-31** (section 8.1). R1, R2 and R3 are approved and have
their own task document, `Docs/CompletedTasks/2026-12-31-import-games-or-additional-files.md`. They are built: a trial import now creates
40,562 of the 40,566 listed games. The rest is planned, not built. Sections 2 and 3 describe the state before.
Task document: `Docs/Tasks/2026-12-30-1g1r-collection-design.md`. It continues decision D31 of `RetroManagerPlan.md`.

"The collection" is the user's one-game-one-ROM set, which is to feed almost every project. "The build process" is the
set of scripts, outside this repository, that makes it and writes its lists.

## 1. In short

- The collection is in good order and fits RetroManager's folder layout. Its game lists, checksum lists and files agree.
- **Import Data did not work on it** before R1. It would skip all 40,684 listed games and create 235 entries for files that
  are not games.
- **Decided:** the collection is read only for RetroManager, apart from missing checksums on an explicit command (6.1). A few
  small changes in RetroManager and a few in the build process are enough. No new file format is needed inside the
  collection: **an entry in its game list is the tag that says "this is a game"** (section 7).
- A missing description does not tell a game from an additional file, not even in disk images. MAME's own list plus the
  folder structure does: together they explain 232 of the 235 extra files.

## 2. What is there

Read-only examination. Counts are from listing every file and reading every game list, checksum list and manifest.

| Item | Found |
|---|---|
| Layout | `<root>/roms/<system>/`, with `bios`, checksum lists, manifests and set-aside copies beside `roms`. This is a layout `ShareFolder` reads |
| Systems | 35 folders, all with a matching id in `Systems.json` |
| Games listed | 40,684; every listed file exists |
| Size | 4.2 TB in the 34 systems the build process made; one more system (928 games) is older and outside it |
| Largest systems | PS2 1,580 GB, PSX 537 GB, Switch 525 GB, GameCube 511 GB |
| Arcade (`mame`, `fbneo`, `neogeo`) | 6,808 games, 135 GB, identified by set name |
| Lists against files | in the 34 systems no file is missing from the checksum lists, none is listed without existing, and no list disagrees with another |
| Hash convention | the same as RetroManager's (the entry of a one-file zip, else the file). A sample of 76 zips, hashed again, matched in all 76 |
| Duplicates | no two listed games of a system share the build process's own game key |
| Playlists | 1,000 `.m3u` files, no missing members; the discs are not listed |
| Media and manuals | none |

**The game lists** are written by the build process, not by RetroManager. They hold `path`, `name`, `crc32` and `md5`,
and nothing else. Daphne, ScummVM and the older system have no hashes. There is no description, media path, favourite
or play state, so they already follow D31.

**How well the games are identified** (listed games, playlists not counted):

| By | Games |
|---|---|
| Hash on an official list (section 7.2 finds more) | 21,166 |
| Disc: name and first track or layout | 2,775 |
| Name only | 8,358 |
| Not on any list | 6,448, mostly home computers |

**Rebuilds.** Files are updated in place. A game can be replaced by a better copy with another file name or extension,
and the lists are written again. `path` is the key; the build process's own game key can change. RetroManager's import
copes with this: it matches by path, then ids, then name, and the name in the list normally stays the same.

### Faults to repair in the collection

- Three `.txt` files are listed as games.
- One Dreamcast image has the wrong extension (`.gdi`, but its content is a `.cdi`).
- One PSX game has its third disc listed as a game beside the playlist.
- 465 entries share their name with another game of the same system: 359 in `mame`, 54 in `fbneo`, 52 elsewhere. See 3.3.
- The entry of a playlist carries the hash of the small `.m3u` text file, which identifies nothing.

## 3. What happens in RetroManager today

### 3.1 Import skips every game

`ImportPlanner` skips a listed entry without a description. The scan of the folder then adds every ROM file the list
does not mention. The skipped games count as mentioned, so they do not come back. What is left is:

| Extra file | Count |
|---|---|
| BIOS, device and parent zips in the arcade folders | 118 |
| `.chd` files that belong to a `mame` set | 80 |
| Discs of 3DO games (the system table has no `.m3u` for 3DO, so the playlist hides nothing) | 28 |
| Daphne companion zips | 6 |
| Further ScummVM start files in one game's folder | 3 |
| **Total** | **235** |

The rule has no switch in the user interface. Removing it alone gives 40,684 games plus these 235.

This was confirmed with RetroManager's own import code (the in-memory test in `RealProjectTests.cpp`, a temporary project,
all 35 systems): 235 games created, 0 updated, no problems reported. It took 32 s in a Debug build and wrote nothing to
the collection.

### 3.2 Compute Hashes would read almost everything

It hashes a game that lacks CRC-32, MD5 **or** SHA-1. The lists have no SHA-1, so it would read about 3.8 TB, roughly
23 hours at the 45 MB/s the build process measured between shares. It is not needed: MD5 is enough for DAT matching and
for a ScreenScraper request.

It would also create `.retromanager/RomIndex.json` in the collection when the share can be written. The core has a switch
for this (`mayWriteIntoSource`), but nothing in the user interface sets it.

### 3.3 Games with the same name share scraped data

The scrape cache is keyed by system and game name. When two games have one name, the second gets the ScreenScraper answer
and the pictures of the first.

465 entries share 169 names. They are not copies of one file: the build process drops everything in brackets from the
name, so different versions end up with the same one.

| Where | Names | Entries | What they are |
|---|---|---|---|
| `mame` | 117 | 359 | sets MAME treats as separate games: program versions of poker machines (up to 20 with one name), the same game on other hardware, different makers, bootlegs |
| `fbneo` | 26 | 54 | the same kinds |
| Other systems | 26 | 52 | 12 names: Japanese and western releases kept as separate games; 5: extra discs; 3: parts or volumes; 3: an original and its remake; 2: different makers; 1: two versions of one cartridge |

Whether some of these break "one game, one ROM" is the user's decision. At least one is a fault (the stray disc in
section 2).

**Between systems** the overlap is much larger: 2,263 of the 2,380 `fbneo` sets are also in `mame`, and all 196 `neogeo`
sets are also in `fbneo`. A project with all three shows those games more than once.

### 3.4 Smaller points

- **NES and N64.** 1,693 NES files include a header that official lists leave out, and 25 N64 files are in another byte
  order. DAT files will not match them. Whether ScreenScraper does is not known; the request also carries the file name.
- **The collection's checksum lists as DAT files.** Identify Games would accept them, but it would mark every game as a
  known dump, also the 6,448 that are on no official list. Use official lists instead.
- **BIOS export.** RetroManager reads which files to copy from `bios/readme.txt`. The collection has no such file, so no
  console BIOS would be exported from it.
- **Arcade dependencies.** With a MAME 0.277 list set as `MameListXmlPath`, every BIOS, device and parent zip of `mame`
  and `neogeo` is found. Seven `fbneo` device zips are not, because devices are not followed for `fbneo`. For 44 `mame`
  sets RetroManager would report a missing BIOS although the game's own zip may already hold the files.

## 4. Telling a game from an additional file

The user (2026-12-30): the skip-without-description rule is a holdover and is not needed for the collection. It may still
suit disk images. What is really needed is a reliable way to tell a game from an additional file.

### 4.1 A missing description is not reliable

Measured on the game lists of the three disk images the collection was built from (read only):

| Image | Entries | Without description | What they are |
|---|---|---|---|
| A | 12,494 | 316 | 210 in `mame`: 86 BIOS or device sets, the other 124 are games in MAME's list |
| B | 63,987 | **33,061** | mostly whole home-computer systems that were never scraped; one system has no description at all (11,231 entries) |
| C | 8,197 | 393 | mostly the `flash` and `windows` folders |

On image A the rule works roughly as intended. On image B it would drop half of the image. Of the 106 BIOS and device
sets in the arcade lists of all three images, 103 have no description and 3 do.

A game list has no field for "this is not a game". Some lists use `hidden`, but only 194 of the 33,770 entries without a
description are hidden.

### 4.2 What does work

Each check below states a fact about the file. They are asked in this order and the first answer counts.

| # | Check | Says | Needs |
|---|---|---|---|
| 1 | The set is a BIOS, a device or not runnable in MAME's list | not a game | `MameListXmlPath`, which export already uses |
| 2 | It is named by a playlist, `.cue` or `.gdi`, also when the system table does not list `.m3u` | part of a game | nothing |
| 3 | It lies in the folder of an arcade set, or is a Daphne companion | part of a game | nothing |
| 4 | Its file type is not one the system uses (a playlist is always accepted) | not a game | nothing |
| 5 | It is an unlisted arcade set that a listed one depends on | parent, needed but not a game here | `MameListXmlPath` |
| 6 | The source is marked "the game list is complete" and the file is not listed | not a game | a setting on the source |
| 7 | It has no description | **unsure**, never decisive by itself | nothing |

Tested on the collection's arcade folders:

- Check 1 marks none of the 6,808 listed games, so it makes no false alarm. 79 of them are not in MAME's list and stay
  games.
- It marks 90 of the 118 support zips. The other 28 are real games that are here only as parents; check 5 covers those.
- Checks 1 to 5 explain 232 of the 235 extra files and also catch the three `.txt` entries. The last three are the extra
  ScummVM start files, which only check 6 settles.

Result per file: **game**, **part of a game**, **not a game** or **unsure**, always with the reason. Parts and non-games
are not imported, but the import summary counts them by reason so that nothing disappears silently. Unsure files are
imported and listed for review.

For the collection, check 6 is the simplest and strongest: the build process has already decided. For disk images, checks
1 to 5 do the work. An image the user knows to be clean can have the old rule switched on for that source.

**Not covered:** tools, demos and installers that look like ordinary ROMs. No rule recognises those; the user excludes
them.

## 5. Options

| | Option | For | Against |
|---|---|---|---|
| A | RetroManager adapts to the collection as it is | no work on the build process | same-name games and the faults in section 2 stay |
| B | The build process writes everything, including RetroManager's own index files | RetroManager changes little | two programs must agree on RetroManager's file format; the index is not needed if 3.2 is changed |
| C | RetroManager writes into the collection (game lists or a file beside them) | results are shared at once | two writers. The build process writes its lists again and would drop the additions; a mistake reaches every project |
| **D** | **Each side does its part, and only the build process writes** | one owner per file; small changes; works with the existing formats | an identification result reaches the lists only when the build process runs |

## 6. Recommendation: option D

### Who owns what

| File | Written by | RetroManager |
|---|---|---|
| `roms`, `gamelist.xml`, checksum lists, manifests, `bios` | build process | reads the lists, ROMs and BIOS files |
| Hash index, scraped data, favourites, inclusion | RetroManager, in the project or the shared scrape cache | owns |
| Identification results | RetroManager, to a file **outside** the collection | writes on command; the build process reads it |

### Changes in RetroManager

| # | Change | Size |
|---|---|---|
| R1 | Game or additional file: the checks of section 4, with two settings per source, `GameListIsComplete` (default off) and `SkipEntriesWithoutDescription` (default off, replacing today's fixed rule) | medium |
| R2 | A setting per source, "never write into this source": the hash index then goes beside the project | small |
| R3 | Compute Hashes looks only at games without an MD5, and leaves playlists out | small |
| R4 | Command "Export Identification Results": system, path, hashes, ScreenScraper id and name of the games ScreenScraper found | small to medium; can wait |
| R5 | Send the file size with a ScreenScraper lookup, and read its `notgame` answer (7.4) | small; only before a large lookup |

**R1 is needed before the collection can be used at all.** R2 and R3 should come with it. None of them is generic, so
nothing goes into GenericDataEditor.

### Changes in the build process

| # | Change |
|---|---|
| B1 | When two games of a system have the same name, keep the part of the title that tells them apart |
| B2 | Repair the listed faults: three text files, one extension, one stray disc |
| B3 | Leave the hashes out of playlist entries |
| B4 | Read the results of R4 and write the ScreenScraper id as `<id>`. RetroManager already reads that field |
| B5 | Write `bios/readme.txt` in Batocera's format from the BIOS list it already has |
| B6 | Bring the older system in. All 928 of its games are on an official list by content |
| B7 | Keep non-games out of the lists (7.1) and identify against more lists (7.2) |

Do not add new element names to `gamelist.xml`: RetroManager's reader treats an unknown element as a media path.

### 6.1 Missing checksums

The user wants missing checksums calculated by a command in RetroManager, and wants to be able to write them into the collection.

- **Calculating exists.** Compute Hashes fills CRC-32, MD5 and SHA-1 in the project. With R3 it reads only games without an MD5.
- **Little is missing.** Only one older system (928 games) has listed ROM files without checksums. The start files of ScummVM and
  Daphne have none either, but there a checksum says nothing about the game.
- **Writing is new.** Proposed as a separate command, "Write Missing Checksums to Source", so that computing never changes a source:
  - it fills `<crc32>` and `<md5>` only where they are empty, and changes nothing else in the file;
  - it shows the number per system first, keeps a dated backup beside the list, writes a temporary file and then replaces the list;
  - it refuses a source marked `NeverWriteIntoSource`; for the collection the user would switch that off for this step;
  - a system the build process makes already has its checksums, so the two writers do not meet.

Agreed by the user on 2026-12-31. Task: `Docs/Tasks/2026-12-31-write-missing-checksums.md`.

### The open questions of D31, answered

| Question | Proposed answer |
|---|---|
| Command or automatic? | An explicit command. It writes a result file, never the collection |
| Which fields? | The ScreenScraper id. Name and hashes go along only so that the build process can check the match. Descriptive text stays in the project and the scrape cache |
| Fill or replace? Who wins? | The build process fills an empty `<id>` and reports a difference instead of replacing. In a project, what the user typed or a scraper found keeps winning, as today |
| May RetroManager create a list in a source? | No. It may only fill missing checksums in one that exists (6.1) |
| Two writers? | One, apart from missing checksums (6.1). A rebuild applies the stored results again, so they are not lost |
| How are mistakes undone? | Remove the line from the result file and build the lists again. The build process already keeps backups |
| Should the build process supply everything? | Yes for names, hashes and ids. No for anything that belongs to a project |

The benefit of R4 and B4 is modest: projects that use the same scrape cache already share a found id, because the cache
stores it. Write-back helps after a new cache, or when a name changes. That is why it can wait.

### Later, as its own task: what differs between devices

The notes of the build process, read from the source code of Batocera and not tried on a device, contradict "one layout
for all" (D19) in a few places:

- Batocera 44 has no Switch system and expects the ColecoVision BIOS under another path.
- Playlists do not start, or are not listed, for PS2 and 3DO. The 18 games concerned need their discs in the game list.
- Batocera starts `mame` games with an old core that fits fewer than half of these sets, so the core must be set.
- MAME sets fit one MAME version. A folder per version is planned but does not exist.

This is the case the plan foresaw for a small `DestinationProfiles.json`: allowed systems, playlist handling, BIOS paths,
default core and arcade set per kind and version. It does not block using the collection.

## 7. Knowing that something is a game, and which game

The user (2026-12-30): RetroManager needs some way to know that something is a game, and how that is tagged does not
matter; a description was only an earlier attempt. The user also wants every game identified reliably, and prefers data
that is downloaded once over asking ScreenScraper for each game.

These are two questions with two answers.

### 7.1 Is it a game? The game list is the tag

- **In the collection, an entry in `gamelist.xml` means "this is a game".** The build process has already decided, so no new
  tag or file is needed. R1's source setting `GameListIsComplete` tells RetroManager to trust it: listed is a game, not
  listed is an additional file.
- The build process must then keep non-games out of the lists. A search of the names found **42 entries to decide on**: 39
  Game Boy Advance Video cartridges, one SNES test cartridge, one Game Genie and one arcade diagnostic cartridge. The search
  only finds what the name gives away. 8 more are level editors and similar add-on disks of games.
- Disk images have no such list, so checks 1 to 5 of section 4 apply to them.

A description cannot be the tag. LaunchBox has one for all 39 video cartridges and for the SNES test cartridge.

### 7.2 Which game is it? Measured coverage

All of this was measured offline. Each of the 40,684 games is counted once, in the first row that applies. A playlist
counts as its weakest disc.

| Evidence | Games | Share | Strength |
|---|---|---|---|
| Content is on an official list: arcade sets, checked by the build process against MAME's and FBNeo's lists | 6,808 | 17% | proof |
| Content is on an official list: other systems, already found by the build process | 14,378 | 35% | proof |
| The same, **new**: found by comparing with every list already on the PC, 928 of them in the older system | 2,337 | 6% | proof |
| Only some of the files in the zip are on a list | 283 | 1% | good |
| Disc: name and track layout | 2,887 | 7% | good |
| Name is on an official list | 7,170 | 18% | fair: the content was not confirmed |
| ScummVM and Daphne: known by their folder or set name | 265 | 1% | fair |
| Nothing | 6,556 | 16% | none |

So 58% are proven by content. Of the 6,556 without evidence, 3,632 are `c64` and 1,994 `atari800`. The lists on the PC
include no TOSEC list for the C64. Adding one is the most promising next step; its effect was not measured.

### 7.3 What LaunchBox can and cannot establish

A copy of its database from July 2026 is on the PC. The figures use a simple title comparison made for this document, not
RetroManager's own matcher.

| Question | Finding |
|---|---|
| Does it have ROM hashes? | No. Only pictures and some DOS start files have checksums, so it matches by title, or by set name for arcade |
| How many games match? | About 35,600 (88%); about 34,600 (85%) with a description. Consoles and handhelds 97% with a description, arcade 84%, home computers 73% |
| Does it help with the 6,556? | Yes: 4,241 have a title match, 3,446 of them on `c64`. 2,315 stay without any evidence, 1,743 of them on `atari800` |
| Is a match correct? | Of 2,218 home-computer games with a year in the file name, 97% agree with LaunchBox within a year and 1% are more than three years off. For arcade, set name and title disagree in 8 of 5,342 |
| Is a match unique? | Not for about 1,870 games: several LaunchBox games have the same title there |
| Does a match prove it is a game? | No, see 7.1 |

A match shows that **a game with this title exists on this system**. It does not show that the file is that game, which
version it is, or that it works. The arcade figure is not independent evidence, because LaunchBox may take its arcade names
from MAME. To measure accuracy properly, check about 200 random matches by hand, half of them from games with no other
evidence.

### 7.4 What ScreenScraper adds

- It looks up by CRC, MD5 or SHA-1. Its API page asks for at least one, better all three, **and the file size**.
  RetroManager's user interface passes no ROM folder, so no size is sent today. The hashes exist already, except for the
  older system (minutes of work). For compressed discs the hash is that of the packed file, so there the file name must do.
- Its answer has `notgame`: whether the ROM belongs to a game or to a "non-game (demo, application, ...)". RetroManager does
  not read it. It only exists for files ScreenScraper knows, and **"not found" does not mean "not a game"**.
- The whole collection is about 40,700 requests. The account allowed 6 at a time and 100,000 a day when last read. That is
  about 19 hours at 10 seconds per answer and 2.4 days at 30. The 6,556 games alone take about 3 to 9 hours. A separate daily limit on
  lookups that find nothing exists; its value for this account is not recorded.
- The match rate is unknown until a pilot is run.

### 7.5 Which name to keep

| Name | Example (made up) | Use |
|---|---|---|
| File name, dump style | `Star Runner (USA) (Rev 1).zip` | identity; never changed by a scrape |
| Name in the list | `Star Runner` | what the user sees; from the build process |
| ScreenScraper or LaunchBox name | `Star Runner: The Lost Fleet` | a plain title, by region at ScreenScraper, without the dump tags. It does **not** follow the 1g1r format |

Keep the collection's names. RetroManager already leaves the name alone unless `ScrapeGameNames` is switched on. A scraped
name is useful as a check: a large difference marks a game for review.

### 7.6 Recommendation: layers, local data first

1. **The build process decides what is a game**, removes the non-games the user does not want, and lists the rest.
2. **Official lists by content**: all lists on the PC, and a TOSEC list for the C64.
3. **LaunchBox by title**, for descriptions and as supporting evidence for what step 2 leaves.
4. **ScreenScraper only for what is still unproven**, and only after the user agrees: first a pilot of about 200 games, then
   the rest if the pilot is good. The answers go to the shared scrape cache, never into the collection. It needs R5 first,
   and B1, because the cache is keyed by name.
5. **Review by hand** what is left, or accept it as "listed but unconfirmed".

The build process records per game how it was identified (it already has such a column in its manifests). A weak result is a
reason to review, never a reason to hide a game.

## 8. Consoles first: goals, lists and new sources

### 8.1 Decided by the user (2026-12-31)

- **Every console title is to be identified, 100%.** ScummVM counts with the consoles.
- **Home computers may stay less well identified**, but only games with a high level of certainty go into the lists.
- Apart from `mame` and `fbneo`, a system that is identified once is finished and is not revisited.
- Non-games are removed: videos, test and diagnostic cartridges, the Game Genie, level editors and similar add-on disks. The
  files are to be deleted, after the user has confirmed the exact list.
- The layers of 7.6 are right. About 200 games may go to ScreenScraper once R5 and B1 are done.
- Curated disk images are to be merged into the collection instead of being listed as sources in a project.
- Betting games, adult games and similar kinds are to be left out.
- "Betting" means all of them: casino games, betting machines, mahjong, pachinko and card games.
- Unlicensed games and prototypes are not wanted. ROM hacks and homebrew are left out as a rule, but are to be available in **separate
  lists** to pick from, as a second source (8.8).
- English translations stay with the normal games, and are preferred over the Japanese original.
- The collection is read only. The one exception: missing checksums may be written, by a command in RetroManager (6.1).
- R1, R2 and R3 are to be built.
- Retool makes the console lists, with the region order USA, World, Europe, Japan.
- Home computers: only games whose content is on an official list go into the lists. The other files stay on the disk.
- `RetroImageTool` is to take an image and the collection and add what is missing. For home computers the rule is looser there: a
  game in the image counts as a valid game (8.5).
- The files of group A (8.6) were to be deleted, and are. All of group B is to go too.
- The import's fixed rule that skips `ar_sprg.zip` is removed; it is a normal game.
- Missing checksums are written by a separate command (6.1). Adding games from an image is built into `RetroImageTool`, plan first (8.5).
- After that come the console lists made with Retool; the hacks and homebrew lists follow.

### 8.2 Where each group stands

| Group | Games | Proven by content | Other evidence | None |
|---|---|---|---|---|
| Consoles and handhelds (25 systems) | 16,983 | 10,825 (64%) | 5,718 by name, or name and tracks | 440 |
| Home computers (5 systems) | 16,628 | 5,890 (35%) | 4,622 | 6,116 |
| Arcade (`mame`, `fbneo`, `neogeo`) | 6,808 | 6,808 | | |
| ScummVM | 259 | | recognised by ScummVM 2.9.1's own detector, when the collection was built | |
| Daphne | 6 | | set name | |

**Consoles.** What is missing is of three kinds:

1. **Compressed discs and cards:** `ps2`, `gamecube`, `3ds`, `switch` and the `.chd` systems. The lists describe the original
   disc, so each file must be unpacked in a stream and hashed once. `ps2` and `gamecube` alone are 2.1 TB, about 13 hours at
   45 MB/s. There is no `switch` list on the PC.
2. **Translations and other changed files**, mostly `nes` and `snes`. They can never match an official list. Their source is
   in the manifests, and that is their identification.
3. **440 without evidence.** 57 of them are in the removal list. LaunchBox knows a title for 360 of the 440. The rest of this
   group is small enough to check by hand, which is what makes 100% possible.

**Home computers.** With "content is on an official list" as the rule for high certainty, 5,890 games stay listed. The C64 would keep
only 21 of 5,669, because its list on the PC describes other file formats. A TOSEC list for the C64 should be tried
before the rule is applied there. The other files can stay on the disk unlisted; nothing has to be deleted.

### 8.3 Sources for the console lists

A "1G1R list" is not published as one fixed thing. It is made from a full list plus choices: region order, languages, and which
kinds to leave out.

| Source | Gives | State |
|---|---|---|
| No-Intro (DAT-o-MATIC) | cartridges and cards; a variant with parent and clone data exists | its data licence of 2026-09-11 allows free use, change and redistribution for any lawful purpose |
| Redump (`redump.info`) | discs, one list per system, with a category per title | downloads are offered on the site; no licence found |
| libretro-database | copies of No-Intro, Redump and TOSEC | what the build process uses today. The `snes` and other No-Intro copies have **no** categories and no parent data. Licence CC BY-SA 4.0 |
| Retool clone lists | which titles are the same game under other names | BSD-3-Clause, still updated (last on 2026-12-28) |

Tools that make a 1G1R list:

| Tool | For | Against |
|---|---|---|
| **Retool** (BSD-3-Clause) | the best grouping; region and language order; leaves out applications, BIOS and chips, demos, videos, add-ons, bonus discs, pirate, unlicensed and more; own text filters | its README says it is **no longer maintained**, though version 2.4.9 came out on 2026-03-14; no arcade |
| Igir (GPL-3.0) | active; similar filters; can use Retool's lists | would be used only as a separate program |
| 1g1r-romset-generator, ROMSearch (both GPL-3.0) | | nothing here that the first two lack |

**The user already has Retool**, and the build process already uses its clone lists. The public "PropeR 1g1r Collection" was
made with it too, and its settings are published.

**No tool has a switch for betting or adult games.** That needs a second source, matched to the finished list:

| Kind | Local source | Found in the collection |
|---|---|---|
| Betting | LaunchBox genre "Casino" | 875 games: 455 `mame`, 106 `snes`, 80 `c64`, 41 `fbneo`, the rest spread out. It also contains mahjong and card games, so the user must see the list |
| Adult, arcade | progetto-SNAPS `Mature.ini` and category files | not on the PC for a current MAME; the site offers 0.289 |
| Adult, consoles | none is reliable. LaunchBox has no such genre, and "M - Mature" means games such as shooters (about 490 entries) | a short list made by hand; ScreenScraper has an adult genre |

**Recommendation:** fetch the current No-Intro and Redump lists for the console systems, run Retool with one saved set of
choices, then apply the LaunchBox "Casino" list and a hand-made list. Keep the results with the build process as the fixed
definition of the collection. Tools and lists stay outside this repository.

Making the list anew can choose other versions than the collection has. The result is therefore first only compared with it, and
differences are shown.

**Done on 2026-12-31**, for 24 console systems. Retool 2.4.9 ran from its Python source; the lists came from a public daily copy of
No-Intro and Redump (no account needed). Left out: applications, audio, bad dumps, BIOS and chips, cover and bonus discs, demos, add-ons,
manuals, pirate, prototypes, promotional, unlicensed (with aftermarket) and video. Findings:

- **The cartridge systems fit the lists closely.** What is missing there is mostly modern re-releases.
- **The disc systems, `nds` and `3ds` are a selection**, not the full list: about 2,600 PSX and 3,600 PS2 titles are not in the collection.
  For these the list says which titles are proper games, not what the collection should hold.
- **1,375 entries would go by the rules** (without group B): 457 unlicensed or pirate, 372 betting and cards, 353 prototypes, 142 homebrew,
  35 programs and extras, 16 adult by name. The user goes through them first.
- **About 690 files are another version** than the list prefers. Nothing is proposed for them.
- **Retool's category "application" contains real titles** (Mario Paint), and "unlicensed" contains well-known games. A short list of
  exceptions is needed.
- **The user's answers (2026-12-31):**
  - Well-known unlicensed games such as Micro Machines and Tengen Tetris stay; the other unlicensed games go. 45 are proposed by name.
  - Mario Paint and C.P.U. Bach stay.
  - Horse racing, stable management and mahjong tile matching count as betting and go.
  - The files that are another version than the list prefers stay as they are.
- **A proposal per game** now follows from these answers: keep, the user's choice, leave out, homebrew list or hacks list. It adds 56
  games that the first pass missed (tile matching, racing, cards). It covers the 24 systems only: betting games in arcade and the other
  consoles are not in it.
- **Confirmed by the user (2026-12-31).** Of the entries left to choice only NES Earth Bound stays; card battle, riding and TV quiz games
  stay. Result: 1,092 games go, 261 move to the homebrew tree, 7 to the hacks tree, both beside the collection with their own game lists.
  A second look at the official lists found 8 normal shop releases among them; they are held back until the user decides.
- **Not covered:** `switch`, for which the copy has no list.

### 8.4 ScreenScraper names and 1g1r names

| | 1g1r (No-Intro, Redump) | ScreenScraper |
|---|---|---|
| Identifies | one exact file | the game, with all its versions |
| Form (made-up title) | `Star Runner, The - Lost Fleet (USA) (Rev 1)` | `The Star Runner : Lost Fleet` |
| Article | at the end | in front |
| Subtitle | ` - ` | ` : ` |
| Region, revision | in the name | not in the name; one title per region |
| Accents | mostly plain letters | kept |

They can be correlated, best first:

1. **By hash.** ScreenScraper answers with its game id and lists the ROMs it knows for that game, each with file name and hashes. The
   id is then stored next to the 1g1r name, and the names never need to be compared again.
2. **By title**, after removing tags, articles, punctuation and accents. In the user's existing scrape cache 2,248 of 2,381
   console names (94%) match a collection title this way. That is probably better than average, because the cache holds mostly well-known
   games. Most of the misses are other regional titles, accents and `II` against `2`.

### 8.5 Merging a disk image into the collection

- **The reading half exists:** `RetroImageTool` (`Docs/Design/ImageTool.md`) lists, hashes and extracts from an image without
  mounting it. The build process used it for three images.
- **The deciding half exists only as the build scripts**: identify, compare, choose, copy, check. They cannot safely add to a finished
  system yet. Their own notes name the missing piece, an "add" mode that keeps everything already there.
- **An image proves "someone chose this game", not "this copy is good".** About 100 PSX discs from one image had content
  removed, and 32 of them still have no better copy. Every file must still be checked against the lists.

**Decided (2026-12-31):** the user points `RetroImageTool` at an image and the collection, and it adds the missing files. This replaces the
earlier recommendation, an "add" mode in the build scripts.

**Today** the tool shows partitions, lists, hashes, prints and extracts named files or whole folders, checked and resumable. It never
overwrites a file. It does not compare with a collection, identify a game or change a game list.

**Proposed design**, two commands so that nothing is copied without being seen:

1. `merge-plan <image> <collection> --out <plan>` writes nothing into the collection. Per file of the image it says `add`, `present`,
   `possible duplicate`, `not a game` or `review`, with the reason.
   - *Already there:* same content by hash, read from the collection's lists. Then the same title within the system, compared as in 8.4.
   - *Not a game:* the checks of R1.
   - *Consoles:* `add` only when the content or the name is on the list of that system; otherwise `review`.
   - *Home computers and ScummVM:* `add` when the image's game list names the file, without a check against an official list.
   - *Arcade:* left out at first. The sets must match the MAME version of the collection.
2. `merge-apply <plan>` copies the `add` rows, checks each copy by hash, never overwrites, adds the entries to the game list after a backup and
   records where each file came from.

A better copy of a game that is already there is only reported. Playlists and their discs are one unit.

**Still open:** the build process keeps a manifest and a checksum list per system and checks that they agree with the files. Either
the tool writes those too, or a step of the build process takes over the plan file. The second is recommended, because it keeps the
collection's own formats out of this repository. 
**Agreed by the user on 2026-12-31**, to be built into `RetroImageTool`. Task: `Docs/CompletedTasks/2026-12-31-merge-image-into-collection.md`.

### 8.6 Removing the non-games

A wider search looked at names, list tags, Retool's categories and every console title LaunchBox does not know. It found more
than the first 42 and 8:

| Group | Entries | Size |
|---|---|---|
| **A. Asked for** | **120** | **1.4 GB** |
| GBA videos | 39 | 1.3 GB |
| Test, diagnostic and sample programs | 9 | 1 MB |
| Game Genie | 1 | |
| Level editors and similar (the first 8) | 8 | 1 MB |
| More add-on disks that need the original game | 63 | 35 MB |
| **B. Also not games, not asked for yet** | **58** | **3.2 GB** |
| Enhancement chips, adapters, console firmware | 22 | 6 MB |
| Programs, tools, technology demos | 19 | 0.7 GB |
| Text files listed as games | 3 | |
| Borderline, such as bonus discs | 14 | 2.5 GB |

Education titles, cookbooks and language courses are not in it. Construction kits that make complete games are not either.

- **Done on 2026-12-31:** the user confirmed group A and ran the prepared script. 118 files are deleted, and lists, manifests and
  exclusions are updated and checked. The collection now lists 40,566 games. Counts elsewhere in this document are from before.
- **Two of the 120 are held back**, because the files turned out to hold a complete game under an add-on's name: one on
  `amiga1200`, one on `amiga500`. The user keeps them, so 118 files go.
- **Group B:** the user decided that all of it goes. 56 entries are deleted and checked (the collection then lists
  40,510 games); two were held back and are to go
  as well (user, 2026-12-31): a data disk, provided the full version is complete in the collection, and a blood glucose monitor program.
- **Console games (8.3), done on 2027-01-01:** the user ran the script; checked. 1,094 games are deleted (with the last two of group B), 261
  are in the homebrew tree and 7 in the hacks tree. The collection now lists 39,148 games in 35 systems.
- **A rebuild could bring them back.** The scripts skip only what is in their exclusion lists, which go by the source's file name. Each
  removed file needs a line there, and the arcade planner needs one for its set.
- **The script does it all in one run:** files, game lists, checksum lists, manifests and exclusions, with backups. The rule of the
  build process is that nothing is deleted, so this is an exception by the user.

### 8.7 Order of work

1. R1 to R3, so that RetroManager can use the collection (built).
2. Removal of group A (done).
3. Console lists and the hashing of compressed discs; then the unwanted kinds.
4. The trees for hacks and homebrew (8.8), with the new setting in RetroManager, and the move of the hacks now in the normal lists.
5. B1 and R5; then the pilot of about 200 games, consoles and ScummVM first.
6. Hand check of the console games that are left.
7. The certainty rule for home computers.
8. Merging with `RetroImageTool`, and the first image.

### 8.8 Hacks in separate lists; no unlicensed games or prototypes

**Now:** the collection has all these kinds mixed into its normal lists. A search of the names and list tags of the kept files gives
roughly, and somewhat too high because titles contain such words too:

| Kind | Files, about | Mostly in |
|---|---|---|
| Unlicensed or pirate | 1,100 | `c64`, `nes`, `atari2600` |
| Prototypes, betas, samples, demos | 600 | `mame`, `atari2600`, `fbneo` |
| Hacks and translations | 450 | `nes`, `atari800`, `snes` |
| Homebrew and public domain | 500 | `atari800`, `atarist`, `nes` |

The build process left out 409 more files as hacks. It also left out the three Donkey Kong hacks the user named, `dkongpe` (Pauline
Edition), `dkongx` (Donkey Kong II) and `dkongpac` (Pac-Man graphics), as clones of `dkong`. The user has them on two devices, in
`fbneo`. The original sources of the collection hold all three as well, so nothing has to be copied from a device.

**Translations** are done already: the build process prefers a proven English translation over the Japanese original, and an
official English release over both. 270 were put in on 2026-12-28, Mother 3 among them.

**Decided for hacks and homebrew:** a second folder tree beside the collection, with the same layout and its own game lists, added to a
project as a second source. Its games arrive in the same systems but **not included**, and the user ticks the ones they want.

- The normal lists stay clean, and no new list format is needed.
- RetroManager has a setting per source for this, `NewGamesNotIncluded`, and a "Source" column in the Games tab (built 2027-01-01).
- A hack should have its own name in the list, so that it can be told from the original. Import matches such games by ROM path only.
- Hacks and homebrew get separate trees, so that each can be used, or dropped, by itself.
- An arcade hack holds only its changed files and needs the original set beside it. The export must find that parent in the other source.
  A test with made-up sets covers this for `fbneo`.

**Telling an arcade hack from another version of the game.** Both are clones in the arcade lists, and the build process kept one set per
family without looking further. The data does tell them apart:

| Marker | `fbneo` | `mame` (0.277) |
|---|---|---|
| "hack" in the maker or the title of the list | 669 sets | 466 sets |
| The flag `BDF_HACK` in FBNeo's public source code | 651 of the sets in the list | none exists |
| Found by both | 607 (93% of the flagged ones) | |
| Hacks in the collection's sources | 233 (word or flag) | 415 by the word, 201 of them mechanical machines |
| Of these in the normal lists today | 9 | 14 |

- All three Donkey Kong hacks have the word and the flag. `dkongpac` is not in MAME 0.277.
- The word misses hacks that name only their author (44 flagged sets). It also finds 55 sets without the flag, mostly changed bootlegs.
- The build process should use both markers before it chooses one set per family, and give each hack its own entry in the hacks tree.
- The FBNeo source used was the current one, newer than the version the collection is made for.
- **Decided (2026-12-31):** the 9 and 14 hacks in the normal lists move to the hacks tree. That is 16 different games, 7 of them in both
  systems. None is a parent or BIOS that another listed set needs. One is homebrew and goes to that tree (`lhcdb`); two are poker
  machines and go on the removal list for betting games instead (`ndxron10`, `tonypok`).
- The move takes 21 sets (20 hacks, one homebrew) and adds the three Donkey Kong hacks, as complete sets that need no parent beside them.
  Done by the user on 2027-01-01 and checked.
- The export looks for the parent of an arcade set in every ROM source, so a hack that holds only its changed files works from the second
  tree too, as long as MAME's own list knows it. `dkongpac` is not in that list, so a complete set is used.

**Unlicensed and prototypes:** Retool can leave both out when the console lists are made. Arcade prototypes are recognised by the
description in MAME's list. The files already in the collection are not touched: a list comes first, and nothing is deleted without
the user's confirmation of it.

### 8.9 Later: find games on a device that the project does not have

Asked for by the user on 2026-12-31 as a future feature. A device was first filled by the old tool, and games were added by hand since.
RetroManager should look at a destination, list the games there that are not among the project's included games, and let the user
include any of them. It is stage 12 of `RetroManagerPlan.md`.

## 9. Questions for the user

Answered on 2026-12-31: see 8.1. Still open:

1. **The 8 games held back** (8.3): answered on 2027-01-01, they stay.
2. **Write-back of ScreenScraper ids (R4 and B4):** later (recommended)?
3. **Shared names and arcade overlap** (3.3): which versions should stay, and is the overlap between `mame`, `fbneo` and
   `neogeo` intended?

Each removal of betting games, unlicensed games or prototypes needs its own list, confirmed by the user.

The header test for NES and N64 and the older system (B6) can go along with steps 3 and 4 of 8.7 unless the user objects.

## 10. Not checked

- The groups of 8.3 come from tags, names and LaunchBox genres; nobody has gone through them by hand.
- The search for non-games goes by names and lists; a non-game with an ordinary name would be missed.
- One device was looked at, read only, for the three Donkey Kong hacks. Nothing here was tried on a device.
- No lookup went to ScreenScraper or LaunchBox. Only ScreenScraper's public API page was read.
- Only 76 files were hashed again; the other hashes are the collection's own.
- The three images were examined through their game lists only.

If the user agrees, the plan needs these edits: D12 and section 5.6 (the index is not always in the source), D31 (the
write-back design) and D19 (device differences), and `Docs/Design/Import.md` for the new rules.
