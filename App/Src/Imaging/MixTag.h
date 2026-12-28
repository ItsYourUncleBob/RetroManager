#pragma once

#include <string>

#include "Imaging/MixPlan.h"

namespace RetroManager
{

// The tag of a mix picture: a SHA-1 (hex) over everything that changes the picture. It is the key of the picture in the thumbnail cache, and the export
// records it for a picture it composed (a picture is unchanged when its tag is).
//
// What goes in, for the active level of the plan only (so an unrelated game, or a layout that is not used, never changes it):
//   - the format version below (raised when the compositor changes what it draws, which makes every picture stale),
//   - the index of the active level and its canvas size,
//   - for every layer in tree order, nested layers included: its placement and display values, its kind, its fill colour (solid-colour layers),
//     its texture filter, its image operations with all their values, and, when it has a source, the identity of the file: the absolute path,
//     the size and the modification time. A hidden layer contributes only the fact that it is hidden (nothing it holds changes the picture).
// Names and ids are not in it: renaming a layer does not make a picture stale. The same plan gives the same tag on every run and machine
// (numbers are written with 9 significant digits); only the path, size and time of the source files differ between machines.
class MixTag
{
public:
    MixTag() = delete;

    // Raised when the compositor (or this scheme) changes in a way that changes the pictures.
    static constexpr int FormatVersion = 1;

    // The tag; empty when the plan has no active level.
    [[nodiscard]] static std::string Compute(const MixPlan& plan);
    // The text the tag is the SHA-1 of (for tests and for finding out what changed); empty when the plan has no active level.
    [[nodiscard]] static std::string Describe(const MixPlan& plan);
};

} // namespace RetroManager
