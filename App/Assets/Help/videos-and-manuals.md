# Videos and manuals

[Back to the index](index.md)

Videos and manuals are scraped from ScreenScraper into the scrape cache like pictures, and exported into `media/video` and `media/manual` with the
`video` and `manual` tags of the game list.

- **ScraperConfig.MaxVideoOrManualMegabytes** is the largest single file a scrape downloads (200 by default, 0 means no limit). A larger file is
  skipped and the report says which.
- The **Media** tab shows a video or a manual as a file. RetroManager does not play videos: use **Open in Default Program** or **Show in Folder**
  on its context menu.
- Videos are large; scrape one system first to see the size.

Next: [Mixes and marquees](mixes-and-marquees.md).
