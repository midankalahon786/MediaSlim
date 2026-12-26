# MediaSlim

A lightweight Windows desktop utility for compressing and merging PDFs, images, video, and audio. Built with C++20, FLTK, and SQLite3, and packaged with its required CLI tools so everything works offline out of the box.

## Features

- **Compress & Merge:** Compress PDFs (Ghostscript + QPDF), images, video, and audio (FFmpeg); merge multiple PDFs, video, or audio files.
- **Target Size Reducer:** Binary-search reduction for PDFs and images to hit an exact target size (KB or MB).
- **Drag & Drop:** Drop supported files directly into the **Process** tab or pick them via the file chooser.
- **Recent Files History:** Searchable and filterable SQLite log (`Documents\MediaSlim\history.db`) showing size savings, with one-click open, reveal in Explorer, delete, and clean-missing actions.
- **Clean Output Layout:** Processed files are organized automatically under `Downloads\MediaSlim\YYYY-MM\{pdfs,images,media}\`.
- **Single-Instance Guard:** Launching the app again brings the existing window to focus instead of opening a duplicate.

## Installation

1. Download **`MediaSlim-Setup-1.0.0.exe`** from the [Releases](https://github.com/midankalahon786/MediaSlim/releases) page.
2. Run the installer. All runtime dependencies are bundled into the install directory—no separate setup or `PATH` changes required.
3. Launch **MediaSlim** from the Start Menu or desktop shortcut.

> **Note:** Windows Defender SmartScreen may display an *Unknown publisher* prompt on first run because the installer is unsigned. Click **More info → Run anyway**.

## Bundled Dependencies

The Windows installer bundles the following portable tools under `tools\` (resolved at runtime via `ToolPaths.hpp`, with `PATH` fallback for local dev builds):

| Tool | Purpose |
| --- | --- |
| **FFmpeg** (`ffmpeg.exe`) | Image, video, and audio compression/merging |
| **Ghostscript** (`gswin64c.exe`, `gsdll64.dll`, `lib\`) | PDF compression and image downsampling |
| **QPDF** (`qpdf.exe` + runtime DLLs) | PDF merging and lossless optimization pass |

If you redistribute modified installers, please include the corresponding license notices for FFmpeg (GPL) and Ghostscript (AGPL).

## Building from Source

### Prerequisites
- Windows (x64)
- CMake 3.20+
- Visual Studio with MSVC C++20 support
- Optional for packaging: [Inno Setup 6](https://jrsoftware.org/isinfo.php)

### Build Steps

```powershell
git clone [https://github.com/midankalahon786/MediaSlim.git](https://github.com/midankalahon786/MediaSlim.git)
cd MediaSlim
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release

The compiled executable will be located in `build\Release\MediaSlim.exe`. 
You can run it directly or package it with Inno Setup using the provided `MediaSlim.iss` script.
