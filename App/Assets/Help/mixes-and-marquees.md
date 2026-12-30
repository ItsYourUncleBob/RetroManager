# Mixes and marquees

[Back to the index](index.md)

A mix is a picture composed from other pictures: a marquee made of a game's logo on a background, for example. Mixes are drawn when they are
needed, from the latest scraped pieces, and exported as PNG files; no copy is kept in the project.

- **Collection > Mix > Add Marquee Mix** adds a ready-made marquee mix under **Mixes** in the **Scraper** part of the tree.
- A mix is a **MixImage** with layers (**MixLayer**). The **Mix** tab edits the layers of the selected mix; the **Media** tab shows the result for the
  selected game.
- A **ScraperGameMixConfig** with an **OutputTag** publishes the mix to that tag when you export; with no tag it only feeds other mixes.
- A game that has no complete layout for a mix publishes nothing for it.

Next: [Export and destinations](export-and-destinations.md).
