#include "ImageTool/ImageToolHelp.h"

namespace RetroManager
{

std::string_view ImageToolHelp::Text()
{
    return R"(RetroImageTool - reads a Batocera disk image in place, read only. Nothing is mounted or copied as a whole.

Usage:
  RetroImageTool <command> <image> [arguments] [options]

Commands:
  partitions <image>
      The partitions of the image (GPT) and which one is the SHARE partition and its file system.
      Example: RetroImageTool partitions D:\Example\batocera.img

  list <image> [<folder>] [--recursive] [--include <pattern>]... [--exclude <pattern>]...
      The entries of a folder of the image (default "/"), with --recursive everything below it.
      Example: RetroImageTool list D:\Example\batocera.img /roms/snes --recursive --exclude "**/media" --include "**/*.zip"

  hash <image> (<path>... | --from-list <file> | -) [--raw]
      CRC-32, MD5 and SHA-1 of files, read inside the image; nothing is extracted. A .zip with exactly one file in it is hashed
      by that file's bytes ("hashed":"zip-entry"); --raw always hashes the file itself.
      Example: RetroImageTool hash D:\Example\batocera.img /roms/snes/Example.zip /roms/nes/Sample.nes

  cat <image> <path>
      The bytes of one file on standard output, and nothing else there.
      Example: RetroImageTool cat D:\Example\batocera.img /roms/snes/gamelist.xml > gamelist.xml

  extract <image> --to <folder> [--flat | --strip <n>] (<path>... | --from-list <file> | -)
      Copies the named files. The folders are kept below --to (/roms/snes/Game.sfc gives <folder>\roms\snes\Game.sfc);
      --flat puts every file directly in <folder>; --strip 1 removes the first folder (gives <folder>\snes\Game.sfc).
      Example: RetroImageTool extract D:\Example\batocera.img --to E:\Example\Collected --from-list wanted.txt

  extract-tree <image> <folder> --to <target> [--include <pattern>]... [--exclude <pattern>]...
      Copies every file below a folder, keeping the structure from the folder's own name down
      (/roms/daphne/game.daphne gives <target>\game.daphne\...). Patterns work as in list.
      Example: RetroImageTool extract-tree D:\Example\batocera.img /roms/snes --to E:\Example\Collected --exclude "**/media" --exclude "**/*.xml"

  merge-plan <image> <collection> --out <plan.csv> [--lists <folder>] [--system <id>]...
      Compares the games of the image with a collection (a folder with roms/<system>/) and writes a plan: a CSV file with one
      row per game and an action (add, present, possible duplicate, not a game, review). Nothing is written into the collection.
      --lists names the folder of the official lists (<folder>/<system>/*.dat, No-Intro or Redump). --system limits the plan.
      A parent/clone list ("cloneof") also says which titles are versions of one game: only the chosen title is added.
      Arcade systems, daphne, unknown folders and systems the collection does not have are left out.
      Example: RetroImageTool merge-plan D:\Example\batocera.img E:\Example\Collection --out E:\Example\plan.csv --lists E:\Example\Lists

  merge-apply <plan.csv> <image> <collection> [--dry-run]
      Copies the rows of the plan whose action is "add" (change "review" to "add" in a spreadsheet to accept a row) and adds them
      to the gamelist.xml of the system, keeping the old list beside it. Nothing is overwritten or deleted. What was done is also
      written to <plan.csv>.applied-<date-time>.jsonl. --dry-run does all checks and writes nothing.
      Example: RetroImageTool merge-apply E:\Example\plan.csv D:\Example\batocera.img E:\Example\Collection --dry-run

  help         This text.
  --version    The version, as a JSON line.

Paths inside the image are share paths: /roms/snes/Game.sfc. A leading slash is optional and backslashes are accepted.
A list file (--from-list) has one path per line, UTF-8; blank lines and lines starting with # are ignored. "-" reads the list from
standard input.

Patterns (--include, --exclude): matched without regard to case against the path below the folder that is listed
("snes/Game.sfc"). * is any text within one folder or file name, ? is one character, ** is any number of folders (also none):
"**/*.zip" is every zip at any depth, "**/media" is every folder named media. Give an option several times to add patterns.
Exclude wins over include. Folders are walked into unless they are excluded; to skip a folder, exclude the folder itself.

Extraction:
  A file is written as <name>.part-<random> beside its destination, hashed while it is read from the image, read back from the
  disk and compared, and only then renamed. Ctrl+C stops after the current block and removes the partial file.
  A destination that exists with the same size and hashes is left alone ("status":"present"): run the same command again to resume.
  One with other content is never overwritten ("status":"conflict", counts as a failure). Names that are not usable on Windows
  (characters like : * ? " < > |, device names such as CON, a dot or space at the end) are replaced by _ and reported ("renamed").
  Symbolic links are followed; the line gives the link's text ("link"). Nothing is ever written to the image or its folder.

Output:
  Standard output has one JSON object per line (UTF-8) and nothing else (cat: the file's bytes). Every command ends with
  {"summary":{...}}; a failure is a line {"path":...,"error":...}. Progress and warnings go to standard error, at most one line a
  second; --quiet (-q) turns progress off.

Exit codes:
  0  everything was done
  1  some items failed (missing file, read error, conflict), or the run was cancelled
  2  usage error (wrong arguments)
  3  the image cannot be read (not found, no GPT, no readable SHARE partition)

Limits: GPT disks with 512-byte sectors and an ext4 SHARE partition; the FAT32 BOOT partition is not read. Names in the image that
are not valid UTF-8 are shown with U+FFFD in their place and cannot be addressed.
)";
}

} // namespace RetroManager
