cmake_minimum_required(VERSION 3.20)
project(MediaSlim VERSION 1.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Keep FLTK build fast and minimal
set(FLTK_BUILD_TEST OFF CACHE BOOL "" FORCE)
set(FLTK_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(FLTK_BUILD_FLUID OFF CACHE BOOL "" FORCE)
set(FLTK_BUILD_FLTK_OPTIONS OFF CACHE BOOL "" FORCE)
set(FLTK_BUILD_GL OFF CACHE BOOL "" FORCE)

include(FetchContent)

FetchContent_Declare(
    fltk
    GIT_REPOSITORY https://github.com/fltk/fltk.git
    GIT_TAG        release-1.4.5
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(fltk)

find_package(Threads REQUIRED)

add_library(sqlite3 STATIC
    third_party/sqlite3.c
)
target_include_directories(sqlite3 PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)

if(WIN32)
    add_executable(MediaSlim WIN32
        src/main.cpp
        src/engines/ProcessRunner.cpp
        src/engines/PdfEngine.cpp
        src/engines/ImageEngine.cpp
        src/engines/MediaEngine.cpp
        src/storage/HistoryDB.cpp
        src/ui/RecentFilesTable.cpp
        src/ui/FileDropList.cpp
        assets/mediaslim.rc
    )
else()
    add_executable(MediaSlim
        src/main.cpp
        src/engines/ProcessRunner.cpp
        src/engines/PdfEngine.cpp
        src/engines/ImageEngine.cpp
        src/engines/MediaEngine.cpp
        src/storage/HistoryDB.cpp
        src/ui/RecentFilesTable.cpp
        src/ui/FileDropList.cpp
    )
endif()

target_include_directories(MediaSlim PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(MediaSlim PRIVATE
    fltk::fltk
    sqlite3
    Threads::Threads
)

if(WIN32)
    target_link_libraries(MediaSlim PRIVATE
        winhttp
        shell32
        ole32
    )
endif()

set(MEDIASLIM_VERSION "1.2.0" CACHE STRING "Application version")
target_compile_definitions(MediaSlim PRIVATE MEDIASLIM_VERSION="${MEDIASLIM_VERSION}")

# Hide the console window on Windows Release builds (optional)
if(WIN32)
    set_target_properties(MediaSlim PROPERTIES
        WIN32_EXECUTABLE $<CONFIG:Release>
    )
endif()