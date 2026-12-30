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

## Writing a game list back to a source

**Collection > Write Gamelist To Source** writes a `gamelist.xml` for each system of the selected folder source (every folder source when none
is selected) into that source's roms folder, from the games of the project. It asks first. A `gamelist.xml` that is there is replaced; it is copied
to `gamelist.xml.bak` first, unless a `gamelist.xml.bak` exists already, so the very first original is never lost. A disk image is never written, and
a folder that does not exist is reported, not created. The project is not changed.

Next: [Curation](curation.md).
