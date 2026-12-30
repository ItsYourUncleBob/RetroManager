# Scraping images

[Back to the index](index.md)

Scraping fills the picture slots of the **Scraper** part of the project: box art, screenshots, logos and so on, from the scrape cache first,
then LaunchBox and ScreenScraper. The sources of the pictures are the games' own sources, LaunchBox, ScreenScraper and a Pixelcade marquee folder.

## First time

1. **Collection > Scrape > ScreenScraper Account** takes your ScreenScraper user name and password. They are kept in the Windows Credential
   Manager, never in the project.
2. Optionally **Collection > Scrape > Download LaunchBox Data** (a one-time download of the LaunchBox database) and **Collection > Scrape >
   Fill ScreenScraper Cache** (reads the answers of ScreenScraper for the games once).
3. In the **Scraper** part of the tree, **ScraperConfig** holds **RegionPriority** (first is best), **DefaultSource** and the media slots with
   their **OutputTag** (the folder and game list tag a slot is exported to) and **Priority**.
4. Run **Collection > Scrape > Scrape Project**, or **Collection > Scrape > Scrape System** or **Collection > Scrape > Scrape Game** for less.

The **Media** tab shows what each game has for each slot. The tree shows a missing-media mark: red when a High-priority slot has nothing,
yellow for Medium, green for Low.

## Maintenance

- **Collection > Scrape > Bulk Classify** sorts many pictures at once.
- **Collection > Scrape > Review Pixelcade Matches** checks marquee matches.
- **Collection > Scrape > Re-evaluate Best Matches** and **Collection > Scrape > Verify Media Cache** repair what the cache holds.
- **Collection > Scrape > Update ScreenScraper Cache** fetches new artwork for games already cached.

A scrape never replaces a picture you chose yourself. Next: [Text metadata](text-metadata.md).
