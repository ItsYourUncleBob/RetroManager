# Getting started: a first project

[Back to the index](index.md)

1. Choose **File > New** to make a project. Give it a folder of its own; the project is a set of small files there, so that it can be kept in
   version control or backed up.
2. In the project tree, open **Games Config** and add a source: right-click it and choose Add Child. A **RetroFolderSource** is a folder, either
   the share of a device (it has `roms` and `bios` inside) or a plain folder of ROMs. A **RetroImageSource** is a disk image (`.img`) that is read in
   place. Set the folder or file, and tick **UseForRoms** (take ROM files from it) and **UseForMetaData** (take pictures and game lists from it).
3. Choose **Collection > Add Systems** and pick the systems your collection has. Each becomes a system in the tree.
4. Choose **Collection > Import Data**. A progress window shows the reading; when it is done the systems hold their games. One **Edit > Undo**
   takes the whole import back.
5. Look at the games in the **Games** tab and their pictures in the **Media** tab, and choose which games to keep: see [Curation](curation.md).
6. Make a destination (right-click **Destinations**, Add Child), set its folder, and choose **Collection > Export > Export Data**: see
   [Export and destinations](export-and-destinations.md).

Save with **File > Save**. The first save asks nothing more than where; later ones are quick, because only the files that changed are written.

Next: [Sources and import](sources-and-import.md).
