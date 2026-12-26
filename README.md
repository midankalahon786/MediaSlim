# MediaSlim

A lightweight, fast desktop utility written in **C++20** and **FLTK 1.4** for compressing, resizing, and merging PDFs, images, and multimedia files—with a built-in **Recent Files** organizer to track every conversion and space saved.

Built for daily use with minimal bloat: C++ handles the UI, job queue, and SQLite history, while battle-tested CLI engines (`ffmpeg`, `ghostscript`, `qpdf`) do the heavy lifting safely in background subprocesses.

---

## Features

- **Compress & Shrink:** Reduce file sizes for PDFs, images, videos, and audio using three simple presets (*Small*, *Balanced*, *High Quality*).
- **Merge:** Losslessly combine multiple PDFs via `qpdf`, or concatenate compatible video/audio files via `ffmpeg`.
- **Drag & Drop UI:** Simple two-tab FLTK interface (**Process** and **Recent Files**) that stays responsive while heavy jobs run on a background worker thread.
- **Built-in File Organizer:** Automatically saves outputs into organized folders (e.g., `output/YYYY-MM/{pdfs,images,media}/`) without overwriting originals.
- **Conversion History:** Local SQLite database (`history.db`) tracks original vs. final size, compression savings, date, and quick actions (*Open File*, *Open Folder*, *Delete Entry*, *Clean Missing*).

---

## Architecture

The codebase is split into four thin layers:

- **`src/ui/`** — FLTK 1.4 two-tab window, drag-and-drop zone, preset selectors, progress bar, and searchable `Fl_Table_Row` history view.
- **`src/core/`** — File-type routing, single background worker thread (`std::thread` + `Fl::awake()`), job states, and `std::filesystem` utilities.
- **`src/engines/`** — Thin subprocess adapters (`ProcessRunner`, `PdfEngine`, `MediaEngine`, `ImageEngine`) wrapping system CLI tools.
- **`src/storage/`** — `HistoryDB` wrapper around the SQLite3 amalgamation (`history.db`).

### Project Layout

```text
MediaSlim/
├── CMakeLists.txt
├── README.md
├── third_party/
│   ├── sqlite3.c
│   └── sqlite3.h
└── src/
    ├── main.cpp
    ├── core/
    │   ├── FileUtils.hpp / .cpp
    │   ├── JobQueue.hpp / .cpp
    │   └── TaskTypes.hpp
    ├── engines/
    │   ├── ProcessRunner.hpp / .cpp
    │   ├── PdfEngine.hpp / .cpp
    │   ├── MediaEngine.hpp / .cpp
    │   └── ImageEngine.hpp / .cpp
    ├── storage/
    │   └── HistoryDB.hpp / .cpp
    └── ui/
        ├── MainWindow.hpp / .cpp
        ├── ProcessPanel.hpp / .cpp
        └── RecentFilesPanel.hpp / .cpp