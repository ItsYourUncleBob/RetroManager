# Troubleshooting

[Back to the index](index.md)

- **A command is greyed.** Most need an open project; some need a selection (a system for Import New Games, which is in the context menu of a system) or wait for a job
  that is running. **Collection > Write Gamelist To Source** is off while only a disk-image source is selected.
- **Nothing was written by an export.** The plan dialog says what would happen; if everything is "kept" nothing changed. A destination whose folder
  does not exist is refused: mount the share first.
- **The Output panel.** Every command writes its report there; problems are marked as warnings. **Help > Open Log File** opens the log file.
- **ScreenScraper says no.** Check **Collection > Scrape > ScreenScraper Account**. ScreenScraper limits requests per account; a scrape slows down
  or stops when the limit is reached and can be run again.
- **A picture does not appear in the game list.** Only slots with an **OutputTag** are published, and a tag is written only when its file is there.
- **Undo.** Imports, scrapes, curation commands and edits are undone with **Edit > Undo**. Exports and **Collection > Write Gamelist To Source**
  write files and are not part of the project: they cannot be undone, but keep a backup of the game list they replaced.
- **Licences.** **Help > About** shows the version and the third-party notices.

[Back to the index](index.md)
