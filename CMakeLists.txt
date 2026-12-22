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
get_filename_component(GdRoot "${GENERIC_DATA_EDITOR_ROOT}" ABSOLUTE)
if(NOT EXISTS "${GdRoot}/CMakeLists.txt")
    message(FATAL_ERROR "GenericDataEditor was not found at '${GdRoot}'. Clone it next to this repository "
        "(../GenericDataEditor) or pass -DGENERIC_DATA_EDITOR_ROOT=<folder>.")
endif()
if(NOT (EXISTS "${GdRoot}/External/SDL3/CMakeLists.txt" AND EXISTS "${GdRoot}/External/SDL3_ttf/CMakeLists.txt"))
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
set(GD_BUILD_UI ON)
add_subdirectory("${GdRoot}" "${PROJECT_BINARY_DIR}/GenericDataEditor")

enable_testing()

# RetroManagerCore: everything that is not UI (data classes now; later importing, scraping, exporting).
file(GLOB_RECURSE RetroCoreSources CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Data/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Data/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Systems/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/App/Src/Systems/*.cpp")
add_library(RetroManagerCore STATIC ${RetroCoreSources})
target_include_directories(RetroManagerCore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/App/Src)
target_link_libraries(RetroManagerCore PUBLIC GDSerialization PRIVATE GDWarnings)

# RetroManager: the program. The data classes register themselves from static initialisers, so the whole archive is linked.
add_executable(RetroManager App/Src/RetroManager/Main.cpp)
target_link_libraries(RetroManager PRIVATE GDEditor "$<LINK_LIBRARY:WHOLE_ARCHIVE,RetroManagerCore>" GDCore GDWarnings)
target_compile_definitions(RetroManager PRIVATE GD_ASSETS_ROOT="${GD_ASSETS_ROOT_DIR}")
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
# The measurement program has its own main().
list(FILTER RetroTestSources EXCLUDE REGEX "/App/Tests/Perf/")
add_executable(RetroManagerTests ${RetroTestSources})
target_include_directories(RetroManagerTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/App/Tests)
target_compile_definitions(RetroManagerTests PRIVATE GD_ASSETS_ROOT="${GD_ASSETS_ROOT_DIR}"
    RETRO_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/App/Tests/Data"
    RETRO_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/App/Assets")
target_link_libraries(RetroManagerTests PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,RetroManagerCore>" GDSerialization doctest GDWarnings)
add_test(NAME RetroManagerTests COMMAND RetroManagerTests)

# Opens the small project, runs three frames under SDL's dummy video driver with a throw-away settings file and exits 0.
add_test(NAME RetroManagerHeadless
    COMMAND RetroManager --headless 3 ${CMAKE_CURRENT_SOURCE_DIR}/App/Tests/Data/SmallProject
            --settings ${PROJECT_BINARY_DIR}/Tests/HeadlessSettings.json)

# RetroManagerPerf: builds, saves, loads and changes a generated project of 50,000 games and 300,000 media records and prints the
# times (Docs/Design/ProjectData.md). Not run by ctest: Build\<Preset>\Bin\RetroManagerPerf.exe [--systems N] [--games N] [--media N] [--keep].
add_executable(RetroManagerPerf
    App/Tests/Perf/Main.cpp
    App/Tests/Perf/PerfOptions.cpp
    App/Tests/Perf/PerfProcess.cpp
    App/Tests/Perf/PerfReport.cpp
    App/Tests/Perf/PerfRun.cpp
    App/Tests/Support/LargeProjectBuilder.cpp)
target_include_directories(RetroManagerPerf PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/App/Tests)
target_compile_definitions(RetroManagerPerf PRIVATE RETRO_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/App/Assets")
target_link_libraries(RetroManagerPerf PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,RetroManagerCore>" GDSerialization GDWarnings)
if(WIN32)
    target_link_libraries(RetroManagerPerf PRIVATE psapi advapi32)
endif()
