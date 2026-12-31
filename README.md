# Explainable Source Code Plagiarism Detection System

A modular academic code-similarity review system built with:

- **Standalone C++17 detection engine** (`detection-engine/`), targeted at **GCC 16** — contains all core data structures and algorithms.
- **Node.js (v24+) + Express 5 + SQLite (`node:sqlite`) backend & web dashboard** (`server/`) — handles file uploads, database persistence, API routing, launching the C++ binary as a separate child process, and the human-review workflow.

> **Important principle:** Similarity scores are **evidence for human review**. A high score flags a submission pair (`flagged_for_human_review`) for inspection and never automatically declares plagiarism.

## Architecture

```text
Browser Dashboard (server/public/)
        │  REST API / multipart upload
        ▼
Node.js + Express 5 (server/src/)
   ├── SQLite via node:sqlite (assignments, submissions, runs, matches, clusters, reviews)
   └── child_process.spawn (shell: false, timeout guard, temp JSON files)
        │  --input request.json --output report.json
        ▼
Standalone C++17 Binary (detection-engine/build/detector[.exe])
   ├── Tokenizer (comment removal, string/char masking, identifier normalization)
   ├── Rabin-Karp rolling hash k-grams (mod 2^64)
   ├── Winnowing fingerprints (monotonic deque, rightmost tie-breaking)
   ├── Inverted index (postings list + document frequency + candidate pairs)
   ├── IDF-weighted Jaccard similarity (+ unweighted Jaccard)
   ├── Binary max-heap ranking (stable tie-breaking)
   └── Undirected adjacency-list graph (BFS connected components confirmed by DFS)
```

## Project Layout

```text
plagiarism-detection/
├── detection-engine/       # Standalone C++17 DSA module (GCC 16, CMake, Makefile, build.ps1)
│   ├── include/
│   ├── src/
│   └── tests/test_main.cpp
├── server/                 # Node.js 24 + Express 5 + node:sqlite backend + web UI
│   ├── src/
│   │   ├── app.js          # REST endpoints + static serving
│   │   ├── config.js       # Paths, limits, allowed extensions
│   │   ├── db.js           # SQLite schema & queries (node:sqlite)
│   │   ├── engineClient.js # Spawns the separate C++ binary
│   │   ├── validation.js   # Input & review-status validation
│   │   └── index.js        # Server entry point
│   ├── public/             # Human-review web dashboard (HTML/CSS/ES module JS)
│   └── test/server.test.js # Integration tests (node:test)
└── samples/                # 4 sample C++ files for immediate testing
```

## 1. Build & Test the C++17 Engine (GCC 16)

### Windows (PowerShell + MSYS2 UCRT64 GCC 16)

```powershell
powershell -ExecutionPolicy Bypass -File detection-engine\build.ps1
```

This compiles `detection-engine/build/detector.exe` and `detection-engine/build/detector_tests.exe`, then runs all C++ unit tests.

> **Note on Windows Smart App Control / Integrity Policies:** If `cc1plus.exe` exits with `0xC0E90002`, Windows is blocking the unsigned MSYS2 GCC binary. Build on Linux/WSL instead (using the `Makefile` below) or allow MSYS2 GCC in your Windows security policy.

### Linux / macOS / WSL

```bash
cd detection-engine
make test
```

### CMake (cross-platform)

```bash
cmake -S detection-engine -B detection-engine/build-cmake
cmake --build detection-engine/build-cmake
ctest --test-dir detection-engine/build-cmake --output-on-failure
```

## 2. Run the Node.js + Express Server

Requires **Node.js 22.5+** (developed against **Node.js 24.19.0**; zero native npm addons needed because SQLite uses built-in `node:sqlite`).

```bash
cd server
npm install
npm start
```

Open `http://127.0.0.1:3000`.

### Environment Variables

| Variable | Default | Description |
| --- | --- | --- |
| `PORT` | `3000` | HTTP port |
| `HOST` | `127.0.0.1` | Bind host |
| `DB_PATH` | `server/data/plagiarism.sqlite` | SQLite database path |
| `DETECTOR_PATH` | `detection-engine/build/detector[.exe]` | Path to compiled C++ engine binary |
| `ENGINE_TIMEOUT_MS` | `30000` | Max execution time per C++ engine invocation |
| `MAX_UPLOAD_BYTES` | `2000000` | Max size per uploaded source file |
| `MAX_SUBMISSIONS` | `100` | Max submissions per assignment |

## 3. REST API Summary

| Method | Path | Description |
| --- | --- | --- |
| `GET` | `/api/health` | Server, DB, and C++ engine binary status |
| `GET / POST` | `/api/assignments` | List or create assignments |
| `GET / DELETE` | `/api/assignments/:id` | Get assignment details (with submissions & runs) or delete |
| `GET / POST` | `/api/assignments/:id/submissions` | List or upload source files (`multipart/form-data` `files` or JSON `submissions`) |
| `POST` | `/api/assignments/:id/load-samples` | Load the 4 built-in C++ samples into an assignment |
| `GET / DELETE` | `/api/submissions/:id` | Fetch full source or delete a submission |
| `GET / POST` | `/api/assignments/:id/runs` | List runs or invoke the separate C++ engine and persist the report |
| `GET` | `/api/runs/:runId` | Get run summary, clusters, matches, and documents (`?fingerprints=1`) |
| `GET` | `/api/runs/:runId/matches/:matchId` | Fetch match evidence plus both full original source files |
| `PATCH` | `/api/runs/:runId/matches/:matchId/review` | Record human review decision (`pending_review`, `needs_followup`, `cleared`, `escalated`) |
| `GET` | `/api/runs/:runId/export` | Download complete explainable JSON report with disclaimer & reviews |

## 4. Verification

```bash
# Server & IPC contract tests (uses built-in node:test)
cd server
npm test
```

## 5. Manual C++ Engine CLI Usage

```bash
./detection-engine/build/detector --input request.json --output report.json
```

Exit codes: `0` completed report, `1` analysis/I/O error, `2` invalid CLI usage.
