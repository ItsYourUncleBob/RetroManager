# How the 1g1r collection should work with RetroManager

Findings and recommendation: `Docs/PlanningDocs/CollectionAsSource.md`. Continues decision D31 of
`Docs/PlanningDocs/RetroManagerPlan.md`.

## Goal

The user's 1g1r collection is to be the source of games for almost every project. Find out what is in it, and recommend
what should change in RetroManager and in the process that builds the collection. Analysis only: no feature is built
until the user has decided.

## Plan

1. Check the set-up of this machine.
2. Read the plan, the design documents and the code that reads sources.
3. Examine the collection, read only, and count what is there.
4. Compare it with what import, hashing, identification, scraping and export expect.
5. Write the findings, the options and one recommendation.
6. After the user's decision: update the plan and the design documents, and open a task for the approved work.

## Status

- [x] Set-up check (see Notes)
- [x] Documents and code read
- [x] Collection examined: folders, game lists, checksum lists, manifests, playlists, arcade dependencies
- [x] Import run in memory against the collection, to confirm the main finding
- [x] Disk images: their game lists read, to test the description rule
- [x] Findings and recommendation written
- [x] Ways to identify every game compared and measured offline (section 7 of the findings)
- [x] Goals of 2026-12-31 recorded; list sources, 1G1R tools, names, image merging and non-games examined (section 8)
- [x] The user's confirmation of the removal list (group A)
- [x] Group A deleted by the user with the prepared script, and checked (118 files; the user keeps the other 2)
- [ ] The user's answers to the questions left in section 9 of the findings
- [x] Plan and design documents updated with the decisions
- [x] Task document for the approved work (R1 to R3): `2026-12-31-import-games-or-additional-files.md`
- [x] Task documents for the later approvals: `2026-12-31-write-missing-checksums.md`, `2026-12-31-merge-image-into-collection.md`
- [x] Console lists made with Retool and compared with the collection (8.3 of the findings)
- [x] The user has gone through the entries those rules would leave out
- [x] Group B removed by the user, and checked
- [x] The last two group B files removed by the user, and checked
- [x] Proposal per console game (keep, choice, leave out, homebrew, hacks) confirmed by the user
- [x] Console games removed and moved by the user, and checked
- [x] The 8 held-back games stay (user, 2027-01-01)
- [x] Setting for sources of extra games (own task document, 2027-01-01)
- [x] 21 arcade sets moved, three Donkey Kong hacks added, by the user's run of a script; checked
- [x] Betting list for the systems not covered yet, arcade first: prepared and confirmed (1,372 games)
- [x] These betting games removed by the user, and checked

## Notes / Open questions

**Set-up of this machine**

- Both repositories are siblings on `main` at the expected commits, with the user's git identity.
- The library's pinned dependencies were fetched. The Debug build works and all four test entries pass. The Release build works too.
- Not done: ScreenScraper developer credentials and login, scrape cache, marquee folder. The analysis did
  not need them.

**Said by the user (2026-12-30)**

- Skipping games without a description is a holdover from an earlier tool and is not needed for the collection.
- It may still apply to disk images. What is really needed is a reliable way to tell a game from an additional file.
  Section 4 of the findings answers this. It also shows that one of three images has no description for half its entries.

- What matters is that RetroManager can know something is a game. How it is tagged is open; the description was only an
  earlier attempt. Every game should be identified reliably, by whatever approach is best.
- LaunchBox's database is liked because it is downloaded once and needs no request per game.
- Asked, not approved: looking up every game at ScreenScraper by hash. Section 7 recommends local data first and
  ScreenScraper only for what stays unproven.

**Decided by the user (2026-12-31)**, details in section 8.1 of the findings

- Consoles and ScummVM: identify every title. Home computers: list only what is certain.
- Remove and delete the non-games. The exact list still has to be confirmed.
- The layered order is right, and about 200 games may go to ScreenScraper once the needed changes are made.
- R1 to R3 may be built. The collection is read only, apart from missing checksums.
- Merging is to be done by `RetroImageTool`: a plan first, then copying. Approved to be built.
- Group B is to go as well. The `ar_sprg.zip` rule goes, and a command writes missing checksums.
- No unlicensed games and prototypes. Hacks and homebrew in separate lists, as a second source, not included as a rule (8.8 of the
  findings). Translations stay with the normal games. No betting, mahjong, pachinko or card games.
- Existing files of these kinds are not deleted without a list the user confirms.
- Future feature, in the plan as stage 12: find games on a device that the project does not have.

**Open:** the questions in section 9 of the findings.

**Rules kept:** nothing was written to the collection, an image or a device, and nothing was sent to an outside service
except the download of the library's pinned dependencies, a read of ScreenScraper's public API page, and
the public downloads of Retool and the No-Intro and Redump lists.
