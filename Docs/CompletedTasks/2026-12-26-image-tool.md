# RetroImageTool: read a disk image from the command line

## Goal

A single console program, `RetroImageTool.exe`, that reads a Batocera disk image in place and read-only: lists its
contents, hashes files inside it, and extracts only named files. It is for scripts and agents that gather ROMs from
images that are hundreds of gigabytes in size, mostly media that is not wanted, where copying an image or exporting by
hand in the image browser is not acceptable. It is a side task, not a stage of the plan. Approved by the user on
2026-12-26: a separate console program (not a headless mode of the application), static runtime so the one file needs
nothing installed, JSON lines on standard output.

## Plan

### Step 1 - the program

- Target `RetroImageTool` (console), sources in `App/Src/ImageTool/`, linked against `RetroManagerCore` only (no UI,
  no SDL window). Logic in classes with tests; `Main.cpp` only parses and dispatches.
- Static C++ runtime for this exe, with the code it links compiled the same way, without changing the existing presets
  or targets. `dumpbin /dependents` shows no CRT DLL.
- Commands:
  - `partitions <image>`
  - `list <image> <path> [--recursive] [--include <pattern>]... [--exclude <pattern>]...`
  - `hash <image> (<path>... | --from-list <file> | -)`
  - `cat <image> <path>`
  - `extract <image> --to <folder> [--flat] (<path>... | --from-list <file> | -)`
  - `extract-tree <image> <path> --to <folder> [--include <pattern>]... [--exclude <pattern>]...`
  - `help`, `--version`
- Output: one JSON object per line on standard output (UTF-8); progress and warnings on standard error; exit codes
  0 (all done), 1 (some items failed), 2 (usage), 3 (the image cannot be read).
- Extraction: write to a temporary name beside the target, verify by hash against the bytes read from the image,
  rename. A target that exists with the same content is skipped (resume); one that exists with different content is
  never overwritten and is reported as a failure. Ctrl+C stops cleanly and leaves no partial file.
- The image is opened read-only with shared read access; nothing is mounted, no administrator rights.

### Step 2 - tests

With the made-up ext4 images of `App/Tests/Support`: listing (recursive, patterns, a sparse file, a file with many
extents, symbolic links), hashes equal to hashing the same bytes directly (and the one-file-zip rule), extracted files
byte-identical, list-file and standard-input input, resume (a second run copies nothing), a different existing file is
not overwritten, a cancelled run leaves no partial file, exit codes, a damaged image, JSON escaping of odd names.

### Step 3 - real image (read only)

Listing and hashing on a real image, and extraction of one small ROM into a scratch folder to measure throughput.
Nothing is written to a real collection.

### Step 4 - documentation

`Docs/Design/ImageTool.md`, `README.md` (Layout, Run).

## Status

- [x] Step 1 - the program (`App/Src/ImageTool`, static preset `Win64-Release-Static`; static exe depends only on KERNEL32.dll)
- [x] Step 2 - tests (`ImageToolTests.cpp`, `ImageToolProcessTests.cpp`; 27 test cases, Debug and Release pass)
- [x] Step 3 - real image (read only; counts and timings in `Docs/Design/ImageTool.md`)
- [x] Step 4 - documentation (`Docs/Design/ImageTool.md`, `README.md`)

## Notes / Open questions

- Limits inherited from the reader (`Docs/Design/Sources.md`): GPT disks, an ext4 share partition, 512-byte sectors.
- Decisions:
  - The logic is in `RetroManagerCore` (the glob takes `App/Src/ImageTool` except `Main.cpp`), so the tests call it in process; the
    program is the target `RetroImageTool`, built by every preset (dynamic runtime in the normal ones).
  - Static runtime: the preset `Win64-Release-Static` sets `CMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded` for the whole tree and
    `RETRO_IMAGE_TOOL_ONLY=ON`, which skips SDL and the UI and returns from `CMakeLists.txt` after the tool target. Existing presets and
    targets are unchanged. `Tools\Build.ps1` takes the preset name; the library's `Tools\Build.ps1` lost its fixed list of preset names
    (any preset of the source's `CMakePresets.json`), a one-line change in GenericDataEditor.
  - Output: JSON lines on standard output; usage and image errors are a JSON line on standard output as well as a sentence on standard
    error (`cat` writes its failures to standard error only, standard output being the file); `help` is text.
  - A destination that exists with the same size is compared by hash against the image (the image is read once for it); a mismatch is
    `conflict`. `hash` of a zip uses the one-file-zip rule, `extract` always hashes the file itself.
  - Progress comes from a thread that reads atomic counters, once a second; nothing for a run shorter than a second.
  - Not done / not verified: Ctrl+C in a real console (the cancel path is tested with the flag set in process and in the middle of a file);
    the long-path `\\?\` prefix is tested in process only; images on a UNC share were not tried (the real image was on a mapped drive).

## Outcome

Closed 2026-12-26; the user accepted the tool for use on another machine.

- `RetroImageTool.exe` (`App/Src/ImageTool`, design `Docs/Design/ImageTool.md`): `partitions`, `list`, `hash`, `cat`, `extract`,
  `extract-tree`, `help`, `--version`; JSON lines on standard output; exit codes 0 to 3. The preset `Win64-Release-Static` builds it
  alone with the static runtime; the result is one file of about 0.8 MB that imports only `KERNEL32.dll`.
- Verified: Debug tests 4 of 4 and the headless check after the last code change; the static exe run alone in an empty folder
  (`--version`, `help`, exit codes 2 and 3); the import table read directly. The Release test run and the timings on a real image
  (read only, one small file written to a scratch folder) are in the design document.
- Not verified: Ctrl+C in a real console (cancelling is tested in process), an image on a UNC path (a mapped drive was used), long
  destination paths in a real run, any image other than the one tried.
- Limits: GPT disks with 512-byte sectors and an ext4 SHARE partition; names that are not valid UTF-8 cannot be addressed;
  `extract` does not rename.
