# Text metadata

[Back to the index](index.md)

A game's text: description, rating, release date, developer, publisher, genre, players and family. It can come from the game lists of the sources,
from ScreenScraper and LaunchBox, or from you.

## Scraping the text

- **Collection > Scrape > Scrape Project Metadata**, **Collection > Scrape > Scrape System Metadata** and **Collection > Scrape > Scrape Game
  Metadata** fill the text. They are one undo step and write a report to the Output panel.
- **ScraperConfig** settings: **MetadataSource** (Any means ScreenScraper first, then LaunchBox for what is left), **ScrapeGameNames**
  (off by default: the names stay as they are) and **MetadataLanguages** (the language codes of the description, best first).
- A system can choose its own **MetadataSource** in its **ScraperSystemConfig**.

## What is never replaced

A value you typed stays yours: each field remembers where it came from (the game's **MetadataOrigins**). Scraping again replaces earlier scraped
values, never typed ones. **Collection > Scrape > Forget User Edits** gives the fields back to the scraper.

Next: [Videos and manuals](videos-and-manuals.md).
