# Third-party notices

RetroManager is released under the MIT licence (`LICENSE`). Its program contains, and its package ships, the third-party components below. They come
from the sibling repository GenericDataEditor (the library RetroManager is built on), whose own notices are in `../GenericDataEditor/THIRD-PARTY-NOTICES.md`;
this file lists them again for what RetroManager builds and ships. The facts (licence, copyright line, text) were taken from the licence files named, not from
memory.

**Where the full licence texts are.** In the repository: the paths in the tables (the `../GenericDataEditor/...` ones are in the library's repository;
`External/` is fetched by `FetchDependencies.ps1`). In a package made by `Tools\Package.ps1`: the folder `Licenses/` beside the program, with one folder per
component (`Licenses/SDL3/LICENSE.txt`, `Licenses/Inter/LICENSE.txt`, ...) holding the same files, and `LICENSE` for RetroManager itself.

## RetroManager's own material

| Part | Licence | Notes |
|---|---|---|
| Code, `App/Assets/Icons` (drawn for this repository), `App/Assets/Data/Systems.json` (a table of facts written for this repository), `App/Assets/Help` | MIT, `LICENSE` | Copyright (c) 2026 ItsYourUncleBob |

## Compiled into a program

| Component | Version | Licence | Copyright line | Full licence text (in this tree) |
|---|---|---|---|---|
| SDL3 | 3.4.18 | zlib | Copyright (C) 1997-2026 Sam Lantinga | `../GenericDataEditor/External/SDL3/LICENSE.txt` |
| SDL3_ttf | 3.2.2 | zlib | Copyright (C) 1997-2025 Sam Lantinga | `../GenericDataEditor/External/SDL3_ttf/LICENSE.txt` |
| FreeType (inside SDL3_ttf) | 2.13.2 | FreeType Licence (FTL); GPLv2 is offered as an alternative and **is not taken** | Copyright 1996-2002, 2006 by David Turner, Robert Wilhelm, and Werner Lemberg | `../GenericDataEditor/External/SDL3_ttf/external/freetype/LICENSE.TXT`, `docs/FTL.TXT` below it |
| HarfBuzz (inside SDL3_ttf) | 8.5.0 | "Old MIT" | Copyright © 2010-2022 Google, Inc. and the other holders listed in the file | `../GenericDataEditor/External/SDL3_ttf/external/harfbuzz/COPYING` |
| hidapi (inside SDL3) | as in SDL3 3.4.18 | BSD (the BSD option of BSD, GPLv3 or the original licence) | Copyright (c) 2010, Alan Ott, Signal 11 Software | `../GenericDataEditor/External/SDL3/src/hidapi/LICENSE-bsd.txt` |
| yuv2rgb (inside SDL3) | as in SDL3 3.4.18 | BSD 2-clause (as the file reads) | Copyright (c) 2016, Adrien Descamps | `../GenericDataEditor/External/SDL3/src/video/yuv2rgb/LICENSE` |
| yyjson | 0.13.0 | MIT | Copyright (c) 2020 YaoYuan | `../GenericDataEditor/Src/ThirdParty/yyjson/LICENSE` |
| plutovg | 1.3.1 | MIT | Copyright (c) 2020-2025 Samuel Ugochukwu | `../GenericDataEditor/Src/ThirdParty/plutovg/LICENSE` |
| plutovg's FreeType-derived code (`plutovg-ft-*`) | with plutovg | FreeType Licence (FTL) | Copyright 1996-2002, 2006 by David Turner, Robert Wilhelm, and Werner Lemberg | `../GenericDataEditor/Src/ThirdParty/plutovg/source/FTL.TXT` |
| stb_image, stb_image_write, stb_truetype (inside plutovg) | with plutovg | MIT or public domain, at the user's choice | see the end of each header | `../GenericDataEditor/Src/ThirdParty/plutovg/source/plutovg-stb-image.h` (and the two others) |
| lunasvg | 3.5.0 | MIT | Copyright (c) 2020-2025 Samuel Ugochukwu | `../GenericDataEditor/Src/ThirdParty/lunasvg/LICENSE` |
| md4c | 0.5.2 | MIT | Copyright © 2016-2024 Martin Mitáš | `../GenericDataEditor/Src/ThirdParty/md4c/LICENSE.md` |
| pugixml | 1.16 | MIT | Copyright (c) 2006-2026 Arseny Kapoulkine | `../GenericDataEditor/Src/ThirdParty/pugixml/LICENSE.md` |
| miniz | 3.1.2 | MIT (a few parts public domain) | Copyright 2013-2014 RAD Game Tools and Valve Software; Copyright 2010-2014 Rich Geldreich and Tenacious Software LLC | `../GenericDataEditor/Src/ThirdParty/miniz/LICENSE` |

When FreeType is used, the FreeType Licence asks for this credit: *Portions of this software are copyright © The FreeType Project
(www.freetype.org). All rights reserved.*

## Shipped with a program (`../GenericDataEditor/Assets/`)

| Component | Licence | Copyright line | Full licence text |
|---|---|---|---|
| Inter 4.1 (UI font) | SIL Open Font License 1.1 | Copyright (c) 2016 The Inter Project Authors | `../GenericDataEditor/Assets/Fonts/Inter/LICENSE.txt` |
| JetBrains Mono 2.304 (monospace font) | SIL Open Font License 1.1 | Copyright 2020 The JetBrains Mono Project Authors | `../GenericDataEditor/Assets/Fonts/JetBrainsMono/OFL.txt` |
| Material Symbols Outlined (icons), pinned commit 10ecc14 | Apache License 2.0 | none in the licence file (see the open points) | `../GenericDataEditor/Assets/Icons/LICENSE` |
| Themes, keymaps, the icon remap | MIT, written for this repository | | `LICENSE` |

## Not permissive in the sense of the repository's rule, or with conditions

- **SIL OFL 1.1 fonts**: permissive for use and redistribution, with conditions (the licence text travels with the fonts; the fonts are not sold by
  themselves; a modified font may not keep the reserved name). Accepted by the repository's rules (`../GenericDataEditor/Assets/README.md`).
- **FreeType Licence**: a BSD-style licence with a credit requirement (above). Accepted by the repository's rules (`../GenericDataEditor/Src/ThirdParty/README.md`).
- **hidapi** is offered under BSD, GPLv3 or its original licence, and **FreeType** under the FTL or GPLv2: the permissive option is the one that applies; the
  GPL texts are in the fetched trees and are not applicable.
- Nothing else GPL, LGPL or MPL was found.

## Open points

- The Apache 2.0 text in `../GenericDataEditor/Assets/Icons/LICENSE` is the licence file of the upstream repository and carries no copyright line of its own; upstream's
  holder is Google, which this file does not state. No NOTICE file is in the tree.
- SDL3 contains more third-party files than its top-level licence names: the BSD-style notices of `src/libm` (Sun Microsystems, in each file), the
  public-domain dlmalloc in `src/stdlib/SDL_malloc.c`, the quick sort relicensed under zlib in `src/stdlib/SDL_qsort.c`, and the Khronos headers under
  `src/video/khronos` (the licence is in the headers; not read here). Their licence texts were not collected beyond the files they are in.
- HarfBuzz's `src/ms-use/COPYING` (MIT, Copyright (c) Microsoft Corporation) is in the tree; whether those files are part of the build was not checked.
- The licence text of components fetched into `../GenericDataEditor/External/` is in the fetched copy, which is not in git; `Tools/FetchDependencies.ps1` restores it.

## Used to build and test, not shipped

doctest 2.5.3 (MIT, Copyright (c) 2016-2023 Viktor Kirilov, `../GenericDataEditor/Src/ThirdParty/doctest/LICENSE.txt`) is in the test programs only.

## What RetroManager does not ship

No game, ROM, BIOS file, game media, LaunchBox database, ScreenScraper data or libretro database is part of the program or the package. They are read from
the user's own folders or downloaded by the user at run time from the services' own addresses, under the services' own terms. The Microsoft Visual C++
runtime that a Release program needs is the user's to install (it is not part of the package).
