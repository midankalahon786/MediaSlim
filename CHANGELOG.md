# Changelog

All notable changes to **MediaSlim** are documented in this file.

## [1.2.1] - 2026-12-26

### Added
- **Convert engine** (`ConvertEngine.hpp`) supporting:
  - Image-to-image conversion (`png`, `jpg`, `webp`, `bmp`, `tiff`) via bundled FFmpeg
  - Single and multi-image to PDF conversion (pure C++ PDF 1.4 writer, with FFmpeg pre-conversion for non-JPEG inputs)
  - PDF-to-image (`png`, `jpg`) and PDF-to-text (`txt`) via bundled Ghostscript
  - Document conversion (`docx`, `odt`, `rtf`, `html`, `md`, `txt`) via bundled Pandoc (`dist\tools\pandoc\pandoc.exe`), using Ghostscript text extraction for PDF inputs
- **Convert format selector** and document file filters in the **Process** tab.
- **Bundled tool path helpers** in `AppPaths.hpp` (`exeDir()`, `ffmpegPath()`, `gsPath()`, `pandocPath()`) with `PATH` fallbacks.
- **GitHub Actions bundling** for `pandoc.exe` under `dist\tools\pandoc\`.

### Changed
- Explicitly linked Windows system libraries (`winhttp`, `shell32`, `ole32`) in `CMakeLists.txt`.

### Fixed
- Properly freed the main `Fl_Window` (`delete window;`) after `Fl::run()` exits to eliminate exit-time leaks flagged by the MSVC CRT Debug Heap.

## [1.2.0] - 2026-12-26

### Added
- **Live progress tracking** with smooth animated progress bar, percentage readout, elapsed timer, and a dedicated status line below the bar.
- **Open Folder** button on the completion popup (`fl_choice`) that opens File Explorer with the output file highlighted.
- **Responsive FLTK layout** with row spacers and a `900×600` minimum window size to prevent clipping when resizing or maximizing.
- **Check for Updates** button using native WinHTTP against GitHub Releases.
- Single-instance execution guard on Windows with custom app icon (`mediaslim.ico`).

### Fixed
- Removed verbose FFmpeg/Ghostscript logs from success popups and trimmed failure logs to the last 600 characters.