# Sources and import

[Back to the index](index.md)

A project has an ordered list of sources under **Games Config**. The order is the priority: for a game that two sources have, the first
source that has something wins.

## The two kinds

- **RetroFolderSource**, property **FolderPath**: a folder. Its `roms/<system>` folders hold the ROMs and a `gamelist.xml` per system when
  the device has one. A folder with no `roms` inside is read as the roms folder itself (`<folder>/<system>`).
- **RetroImageSource**, property **Filename**: a disk image, read directly and never changed.

Each source has the usage switches **UseInImport**, **UseForRoms**, **UseForMetaData** and **UseForBios**, and **MediaSearchPattern** for
collections that keep pictures under a fixed pattern such as `media/{Tag}/{GameName}.*`.

## Import commands

All are in the **Collection** menu; the system ones are also in the context menu of a system in the tree.

- **Collection > Import Data**: add new games, update the ones known, and exclude the games that no source lists any more.
- **Collection > Update Metadata**: look for pictures again in the sources, for the selected games, systems or everything.
- **Collection > Import Game IDs Only**: only take the game ids from the game lists.
- **Collection > Compute Hashes** and **Collection > Identify Games**: compute CRC-32, MD5 and SHA-1 of the ROMs, then name the games from the DAT
  files that **Games Config** names in **DatPaths** or **LibretroDatabasePath**.
- **Collection > Filter By List File**: keep the games a list of top games names, in its order.

RetroManager only reads a source: it never changes a source's `gamelist.xml` or its media. The one thing it keeps in a source folder is its own hash index, `.retromanager/RomIndex.json`; when the folder cannot be written (a read-only share, a disk image), the index is kept in the project folder instead.

Next: [Curation](curation.md).
