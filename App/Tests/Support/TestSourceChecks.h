#pragma once

#include <string>

#include "Sources/FileSource.h"
#include "Support/TestShareTree.h"

namespace RetroManagerTests
{

// doctest checks that a FileSource shows a TestShareTree: every file and directory of the tree is there with its size, every
// directory lists exactly its children, and every file reads back byte for byte. Symbolic links of the tree are skipped.
class TestSourceChecks
{
public:
    TestSourceChecks() = delete;

    static void CheckMatchesTree(const RetroManager::FileSource& source, const TestShareTree& tree, const std::string& pathPrefix = {});
};

} // namespace RetroManagerTests
