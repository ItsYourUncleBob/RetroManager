cmake_minimum_required(VERSION 3.28)
project(RetroManager LANGUAGES C CXX)

# RetroManager is built on GenericDataEditor, a sibling repository. It is found at ../GenericDataEditor unless the
# cache variable (or environment variable) GENERIC_DATA_EDITOR_ROOT names another folder (cmake -DGENERIC_DATA_EDITOR_ROOT=<folder> ...).
if(DEFINED ENV{GENERIC_DATA_EDITOR_ROOT})
    set(GdRootDefault "$ENV{GENERIC_DATA_EDITOR_ROOT}")
else()
    set(GdRootDefault "${CMAKE_CURRENT_SOURCE_DIR}/../GenericDataEditor")
endif()
set(GENERIC_DATA_EDITOR_ROOT "${GdRootDefault}" CACHE PATH "Root of the GenericDataEditor library")
# RETRO_IMAGE_TOOL_ONLY builds only RetroManagerCore and RetroImageTool, without the UI (no SDL needed): the preset Win64-Release-Static,
# which also sets CMAKE_MSVC_RUNTIME_LIBRARY to MultiThreaded so that the tool needs no Visual C++ runtime DLLs.
option(RETRO_IMAGE_TOOL_ONLY "Build only RetroImageTool (and what it needs), without the UI" OFF)
get_filename_component(GdRoot "${GENERIC_DATA_EDITOR_ROOT}" ABSOLUTE)
if(NOT EXISTS "${GdRoot}/CMakeLists.txt")
    message(FATAL_ERROR "GenericDataEditor was not found at '${GdRoot}'. Clone it next to this repository "
        "(../GenericDataEditor) or pass -DGENERIC_DATA_EDITOR_ROOT=<folder>.")
endif()
if(NOT RETRO_IMAGE_TOOL_ONLY AND NOT (EXISTS "${GdRoot}/External/SDL3/CMakeLists.txt" AND EXISTS "${GdRoot}/External/SDL3_ttf/CMakeLists.txt"))
    message(FATAL_ERROR "SDL3 / SDL3_ttf are missing in '${GdRoot}/External'. Run '${GdRoot}/Tools/FetchDependencies.ps1' "
        "(in the GenericDataEditor repository) first.")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/Bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/Bin)

# The library without its own tests and sample application (the library's options default to OFF when embedded).
set(GD_BUILD_TESTS OFF)
set(GD_BUILD_APPS OFF)
if(RETRO_IMAGE_TOOL_ONLY)
    set(GD_BUILD_UI OFF)
else()
    set(GD_BUILD_UI ON)
endif()
add_subdirectory("${GdRoot}" "${PROJECT_BINARY_DIR}/GenericDataEditor")

enable_testing()

# RetroManagerCore: everything that is not UI (data classes now; later importing, scraping, exporting).
file(GLOB_RECURSE RetroCoreSources CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Data/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Data/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Systems/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Systems/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Sources/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Sources/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/GameLists/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/GameLists/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Import/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Import/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Hashing/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Hashing/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Identify/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Identify/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/GameNames/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/GameNames/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Curation/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Curation/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Browser/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Browser/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/ImageTool/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/ImageTool/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Export/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Export/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Bios/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Bios/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Imaging/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Imaging/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Scraper/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Scraper/*.cpp")
# The program's own file is not part of the library.
list(FILTER RetroCoreSources EXCLUDE REGEX "/App/Src/ImageTool/Main[.]cpp$")
add_library(RetroManagerCore STATIC ${RetroCoreSources})
target_include_directories(RetroManagerCore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/App/Src)

# The system table is also built into the library (Systems/EmbeddedSystemTable), for a program that is copied without its assets. The
# bytes of Systems.json are written into a generated file at configure time; a change to the table configures again.
set(RetroSystemsJson "${CMAKE_CURRENT_SOURCE_DIR}/App/Assets/Data/Systems.json")
file(READ "${RetroSystemsJson}" RetroSystemsHex HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," RetroSystemsBytes "${RetroSystemsHex}")
file(CONFIGURE OUTPUT "${PROJECT_BINARY_DIR}/Generated/EmbeddedSystems.inc" CONTENT "@RetroSystemsBytes@\n" @ONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${RetroSystemsJson}")
target_include_directories(RetroManagerCore PRIVATE "${PROJECT_BINARY_DIR}/Generated")
target_link_libraries(RetroManagerCore PUBLIC GDSerialization GDFormats GDNet PRIVATE GDWarnings)

# RetroImageTool: a console program that reads a disk image in place (App/Src/ImageTool, Docs/Design/ImageTool.md). No UI, no SDL. Built
# with the static runtime by the preset Win64-Release-Static (Tools\Build.ps1 -Preset Win64-Release-Static -Target RetroImageTool).
add_executable(RetroImageTool App/Src/ImageTool/Main.cpp)
target_link_libraries(RetroImageTool PRIVATE RetroManagerCore GDWarnings)

if(RETRO_IMAGE_TOOL_ONLY)
    return()
endif()

# CacheDump: a console program that prints a scrape cache and checks that it reads and writes back unchanged (App/Src/CacheDump, Docs/Design/ScrapeCache.md).
# No UI, no SDL; the system table of the build names the platforms of the records.
add_executable(CacheDump App/Src/CacheDump/Main.cpp)
target_link_libraries(CacheDump PRIVATE RetroManagerCore GDWarnings)
target_compile_definitions(CacheDump PRIVATE RETRO_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/App/Assets")

# RetroManagerUi: the application's own widgets, dialogs and editor extensions (App/Src/Views).
file(GLOB_RECURSE RetroUiSources CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Views/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Views/*.cpp")
add_library(RetroManagerUi STATIC ${RetroUiSources})

# The version Help > About shows: `git describe --always --dirty` of this repository at configure time ("unknown" without git).
find_package(Git QUIET)
set(RetroGitDescribe "unknown")
if(GIT_FOUND)
    execute_process(COMMAND ${GIT_EXECUTABLE} -C "${CMAKE_CURRENT_SOURCE_DIR}" describe --always --dirty
        OUTPUT_VARIABLE RetroGitDescribeOut OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE RetroGitDescribeResult)
    if(RetroGitDescribeResult EQUAL 0 AND NOT RetroGitDescribeOut STREQUAL "")
        set(RetroGitDescribe "${RetroGitDescribeOut}")
    endif()
endif()
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Views/RetroHelpCommands.cpp" PROPERTIES COMPILE_DEFINITIONS "RETRO_GIT_DESCRIBE=\"${RetroGitDescribe}\"")
target_link_libraries(RetroManagerUi PUBLIC RetroManagerCore GDEditor PRIVATE GDWarnings)

# RetroManager: the program (App/Src/RetroManager). The data classes register themselves from static initialisers, so the whole archive
# of RetroManagerCore is linked.
file(GLOB_RECURSE RetroProgramSources CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/RetroManager/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/RetroManager/*.cpp")
add_executable(RetroManager ${RetroProgramSources})
target_link_libraries(RetroManager PRIVATE RetroManagerUi GDEditor "$<LINK_LIBRARY:WHOLE_ARCHIVE,RetroManagerCore>" GDCore GDWarnings)
target_compile_definitions(RetroManager PRIVATE GD_ASSETS_ROOT="${GD_ASSETS_ROOT_DIR}"
    RETRO_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/App/Assets")
# The licence notices go beside the program (Help > About opens them from there or from the source tree).
add_custom_command(TARGET RetroManager POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/THIRD-PARTY-NOTICES.md" "$<TARGET_FILE_DIR:RetroManager>")
if(WIN32)
    # A GUI-subsystem program with the standard main() entry; the launcher attaches the parent console.
    set_target_properties(RetroManager PROPERTIES WIN32_EXECUTABLE TRUE)
    if(MSVC)
        target_link_options(RetroManager PRIVATE "/ENTRY:mainCRTStartup")
    endif()
endif()

# RetroManagerTests: doctest.
file(GLOB_RECURSE RetroTestSources CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Tests/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Tests/*.cpp")
# The measurement program and the UI tests have their own main().
list(FILTER RetroTestSources EXCLUDE REGEX "/App/Tests/Perf/")
list(FILTER RetroTestSources EXCLUDE REGEX "/App/Tests/Ui/")
add_executable(RetroManagerTests ${RetroTestSources})
target_include_directories(RetroManagerTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/App/Tests)
target_compile_definitions(RetroManagerTests PRIVATE GD_ASSETS_ROOT="${GD_ASSETS_ROOT_DIR}"
    RETRO_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/App/Tests/Data"
    RETRO_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/App/Assets")
target_link_libraries(RetroManagerTests PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,RetroManagerCore>" GDSerialization doctest GDWarnings)
if(WIN32)
    target_link_libraries(RetroManagerTests PRIVATE psapi)
endif()
# Some tests run the built program as a process.
target_compile_definitions(RetroManagerTests PRIVATE RETRO_IMAGE_TOOL_EXE="$<TARGET_FILE:RetroImageTool>")
add_dependencies(RetroManagerTests RetroImageTool)
add_test(NAME RetroManagerTests COMMAND RetroManagerTests)

# Opens the small project, runs three frames under SDL's dummy video driver with a throw-away settings file and exits 0.
add_test(NAME RetroManagerHeadless
    COMMAND RetroManager --headless 3 ${CMAKE_CURRENT_SOURCE_DIR}/App/Tests/Data/SmallProject
            --settings ${PROJECT_BINARY_DIR}/Tests/HeadlessSettings.json)

# RetroManagerUiTests: the widgets, dialogs and editor extensions of RetroManagerUi in a real editor under SDL's dummy video driver
# (no window opens).
file(GLOB_RECURSE RetroUiTestSources CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Tests/Ui/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Tests/Ui/*.cpp")
add_executable(RetroManagerUiTests ${RetroUiTestSources}
    # The program's own start-up code (what main() hands to the launcher), so that a test goes through the same path.
    App/Src/RetroManager/RetroStartup.cpp
    App/Tests/Support/TestBytes.cpp
    App/Tests/Support/TestDatFiles.cpp
    App/Tests/Support/TestDiskImage.cpp
    App/Tests/Support/TestExt4Writer.cpp
    App/Tests/Support/TestFolder.cpp
    App/Tests/Support/TestImageFixture.cpp
    App/Tests/Support/TestImportProject.cpp
    App/Tests/Support/TestNewProject.cpp
    App/Tests/Support/TestObjectCompare.cpp
    App/Tests/Support/TestLaunchBoxData.cpp
    App/Tests/Support/TestLegacyImport.cpp
    App/Tests/Support/TestMetadataData.cpp
    App/Tests/Support/TestMixFixture.cpp
    App/Tests/Support/TestPng.cpp
    App/Tests/Support/TestScrapeFixture.cpp
    App/Tests/Support/TestScrapeHttp.cpp
    App/Tests/Support/TestScreenScraperAnswers.cpp
    App/Tests/Support/TestShareTree.cpp
    App/Tests/Support/TestValues.cpp
    App/Tests/Support/TestZipWriter.cpp)
target_include_directories(RetroManagerUiTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/App/Tests)
target_compile_definitions(RetroManagerUiTests PRIVATE GD_ASSETS_ROOT="${GD_ASSETS_ROOT_DIR}"
    RETRO_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/App/Tests/Data"
    RETRO_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/App/Assets")
target_link_libraries(RetroManagerUiTests PRIVATE RetroManagerUi "$<LINK_LIBRARY:WHOLE_ARCHIVE,RetroManagerCore>" GDEditor doctest GDWarnings)
add_test(NAME RetroManagerUiTests COMMAND RetroManagerUiTests)
set_tests_properties(RetroManagerUiTests PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=dummy")

# The headless draw-list gate: opens the small project under the dummy driver in a fixed state (scale 1.0, 1280x800, default theme and
# layout, a game selected, then a mix layer) and compares the recorded draw list of every window with App/Tests/Expected/HeadlessEditor
# (Tools/HeadlessCheck.ps1 -WriteExpected records them again after an intended UI change).
add_test(NAME RetroManagerDrawListCheck
    COMMAND RetroManager --draw-list-check ${CMAKE_CURRENT_SOURCE_DIR}/App/Tests/Expected/HeadlessEditor
            --out ${PROJECT_BINARY_DIR}/Tests/DrawListCheck
            --select "Games/Systems/snes/Example Quest" --select-second "Scraper/Mixes/Marquee Mix/Logo"
            ${CMAKE_CURRENT_SOURCE_DIR}/App/Tests/Data/SmallProject)

# RetroManagerPerf: builds, saves, loads and changes a generated project of 50,000 games and 300,000 media records and prints the
# times (Docs/Design/ProjectData.md). Not run by ctest: Build\<Preset>\Bin\RetroManagerPerf.exe [--systems N] [--games N] [--media N] [--keep].
add_executable(RetroManagerPerf
    App/Tests/Perf/Main.cpp
    App/Tests/Perf/PerfOptions.cpp
    App/Tests/Perf/PerfProcess.cpp
    App/Tests/Perf/PerfReport.cpp
    App/Tests/Perf/PerfRun.cpp
    App/Tests/Support/LargeProjectBuilder.cpp
    App/Tests/Support/TestNewProject.cpp)
target_include_directories(RetroManagerPerf PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/App/Tests)
target_compile_definitions(RetroManagerPerf PRIVATE RETRO_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/App/Assets")
target_link_libraries(RetroManagerPerf PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,RetroManagerCore>" GDSerialization GDWarnings)
if(WIN32)
    target_link_libraries(RetroManagerPerf PRIVATE psapi advapi32)
endif()

# RetroManagerSourcesPerf: measures the game list reader, ROM hashing and the ROM index with generated data (Docs/Design/Sources.md). Not run by ctest:
# Build\<Preset>\Bin\RetroManagerSourcesPerf.exe --phase gamelist|throughput|batch|import.
add_executable(RetroManagerSourcesPerf
    App/Tests/Perf/SourcesPerfMain.cpp
    App/Tests/Perf/IdentifyPerf.cpp
    App/Tests/Perf/BulkPerf.cpp
    App/Tests/Perf/FilterPerf.cpp
    App/Tests/Perf/ImportPerf.cpp
    App/Tests/Perf/PerfProcess.cpp
    App/Tests/Support/TestBytes.cpp
    App/Tests/Support/TestFolder.cpp
    App/Tests/Support/TestMainThread.cpp
    App/Tests/Support/TestNewProject.cpp
    App/Tests/Support/TestZipWriter.cpp)
target_include_directories(RetroManagerSourcesPerf PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/App/Tests)
target_compile_definitions(RetroManagerSourcesPerf PRIVATE RETRO_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/App/Assets")
target_link_libraries(RetroManagerSourcesPerf PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,RetroManagerCore>" GDSerialization GDWarnings)
if(WIN32)
    target_link_libraries(RetroManagerSourcesPerf PRIVATE psapi advapi32)
endif()
