# MediaSlim

A lightweight, offline Windows desktop utility for compressing, merging, and converting PDFs, images, audio, video, and documents—built with C++20 and FLTK 1.4.5.

![Platform](https://img.shields.io/badge/platform-Windows%20x64-blue)
![Version](https://img.shields.io/badge/version-v1.2.1-brightgreen)
![Built with](https://img.shields.io/badge/C%2B%2B-20-informational)

## Features

### Compress & Target Size
- **PDF, image, audio, and video compression** with presets (*Small (Max Savings)*, *Balanced (Daily)*, *High Quality*).
- **Target Size mode** to shrink files toward a specific KB/MB limit.

### Merge
- Combine multiple files directly from the **Process** tab with drag-and-drop support.

### Convert (`ConvertEngine.hpp`)
- **Image → Image:** Convert between `png`, `jpg`, `webp`, `bmp`, and `tiff` via bundled FFmpeg.
- **Image(s) → PDF:** Combine single or multiple images into a multi-page PDF using a built-in pure C++ PDF 1.4 writer (with FFmpeg pre-conversion for non-JPEG inputs).
- **PDF → Image / Text:** Export PDF pages to `png`/`jpg` or extract text to `txt` via bundled Ghostscript.
- **Document Conversion:** Convert between `docx`, `odt`, `rtf`, `html`, `md`, and `txt` via bundled **Pandoc** (`dist\tools\pandoc\pandoc.exe`). For PDF inputs, text is extracted first with Ghostscript (`txtwrite`) before being passed to Pandoc (text only; complex layouts and images do not carry over).

### Desktop UX
- **Live progress tracking** with an animated progress bar, percentage readout, elapsed timer, and a dedicated status line.
- **Open Folder completion popup** that opens File Explorer with the output file highlighted.
- **Recent Files history** backed by SQLite3.
- **Responsive layout** with a `900×600` minimum window size for clean resizing and maximizing.
- **Check for Updates** button using native WinHTTP against GitHub Releases.
- **Single-instance guard** on Windows with custom app icon (`mediaslim.ico`).

## Installation

1. Download the latest **`MediaSlim-Setup-1.2.1.exe`** from the [Releases](https://github.com/midankalahon786/MediaSlim/releases) page.
2. Run the installer. All required runtime tools are bundled automatically under `{app}\tools\`:
   - `ffmpeg` (`ffmpeg.exe`)
   - `qpdf` (`qpdf.exe`)
   - `gs` (`gswin64c.exe`, `gsdll64.dll`, `lib/`)
   - `pandoc` (`pandoc.exe`)

> **Windows SmartScreen note:** Because releases are currently unsigned, Windows Defender SmartScreen may display an *Unknown publisher* prompt on first launch. Click **More info → Run anyway** if you downloaded the installer directly from this repository's Releases page.

## Building from Source (Windows)

### Prerequisites
- Visual Studio 2022 / 2026 (MSVC C++20 toolset)
- CMake
- Runtime tools placed in `dist\tools\` (`ffmpeg`, `qpdf`, `gs`, `pandoc`) or available on `PATH`

### Build & Run
```powershell
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
Copy-Item "build\Release\MediaSlim.exe" "dist\MediaSlim.exe" -Force