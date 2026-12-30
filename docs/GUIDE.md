# ftree Technical Guide

This guide explains how `ftree` works internally, covering its architecture, modules, configuration, and I/O mechanisms based on `src/ftree.cpp`.

## Architecture Overview

`ftree` is implemented as a single compilation unit (`src/ftree.cpp`) using standard C++17 (`std::filesystem`, standard library containers, and I/O routines) along with platform-specific APIs for terminal configuration and Windows file attributes.

The application executes in five sequential phases:

1. **Argument Parsing & Initialization**: Command-line arguments are parsed into an `Options` structure. On Windows, the wide-character command line is retrieved via `CommandLineToArgvW` and transcoded to UTF-8. Standard output terminal settings (UTF-8 encoding and ANSI escape sequencing) are configured.
2. **Filesystem Traversal**: The input directory tree is traversed using `std::filesystem::directory_iterator`. Traversal rules (depth limits, ignore patterns, file extensions, hidden files, directories-only) are evaluated during scanning.
3. **Sorting**: Directory children are sorted based on user-defined criteria (`name`, `size`, `time`, `none`, `--dirs-first`, and `--reverse`).
4. **Rendering**: The in-memory tree is traversed and formatted. The output is written in buffered chunks to standard output using either tree-style indentation lines or flat directory listings.
5. **Summary Reporting**: Total file, directory, and byte counts are calculated and optionally printed.

---

## Main Structures and Functions

### 1. Configuration & Options

- `struct Options`: Stores runtime settings, including boolean flags (`showHidden`, `dirsOnly`, `fullPath`, `showSize`, `exactBytes`, `du`, `showDate`, `dirsFirst`, `reverse`, `list`, `ascii`, `summary`, `prune`), color behavior (`color`: `-1` auto, `0` off, `1` on), recursion depth (`maxDepth`), sort key (`sort`), glob pattern lists (`ignore`, `include`), and target filesystem paths (`paths`).
- `enum class SortKey`: Defines sort modes (`Name`, `Size`, `Time`, `None`).
- `getArgs(int argc, char** argv)`: On Windows, invokes `GetCommandLineW()` and `CommandLineToArgvW()` to correctly preserve Unicode paths, then converts them to UTF-8. On POSIX systems, converts `argv` directly to `std::vector<std::string>`.
- `parseInt(const std::string& s, const char* what)`: Converts string arguments into positive integers for numeric options such as `-L / --level`.

### 2. Node Model & Filesystem Traversal

- `struct Node`: Represents an entry in the tree:
  - `path`: `std::filesystem::path` of the entry.
  - `name`: UTF-8 entry filename.
  - Metadata: `isDir`, `isLink`, `isExec`, `hidden`, `size` (bytes or accumulated size with `--du`), `mtime`, `status`, `linkTarget`, `error`.
  - `children`: `std::vector<Node>` containing sub-entries.
- `makeNode(const fs::directory_entry& de)`: Extracts metadata from a directory entry using `std::error_code` overloads. Detects Windows hidden attributes and junctions via `GetFileAttributesW`. On POSIX, determines executability from permission bits (`owner_exec`, `group_exec`, `others_exec`); on Windows, checks common executable file extensions (`.exe`, `.bat`, `.cmd`, `.com`, `.ps1`, `.msi`).
- `build(Node& node, int depth, const Options& o)`: Populates a `Node` recursively using `std::filesystem::directory_iterator`. Filters hidden entries, ignore patterns, include patterns, and applies depth bounds (`maxDepth`). If `--prune` is enabled, empty directories after filtering are omitted.
- `diskUsage(const fs::path& dir, const Options& o)`: Recursively computes cumulative directory size when `--du` is enabled and directories exceed the display depth limit.

### 3. Pattern Matching and Utilities

- `globMatch(const std::string& pat, const std::string& str)`: Evaluates wildcard globs supporting `*` and `?`. Case folding (`foldCase`) is enabled on Windows.
- `matchesAny(const std::vector<std::string>& pats, const std::string& name)`: Checks if a filename matches any pattern in a list.
- `addPatterns(std::vector<std::string>& out, const std::string& arg)`: Splits pattern arguments delimited by `|`.
- `toUtf8(const fs::path& p)` / `fromUtf8(const std::string& s)`: Encodes and decodes filesystem paths to and from UTF-8 strings.
- `humanSize(std::uintmax_t bytes)`: Converts raw byte counts into units (`B`, `K`, `M`, `G`, `T`, `P`, `E`).
- `groupedBytes(std::uintmax_t bytes)`: Formats byte counts with thousands separators.
- `formatTime(fs::file_time_type ft)`: Converts filesystem time to system clock time and formats as `YYYY-MM-DD HH:MM`.
- `permString(const fs::file_status& st, bool isDir, bool isLink)`: Generates `ls`-style 10-character permission strings (`drwxr-xr-x`).

### 4. Sorting

- `lessBy(const Node& a, const Node& b, const Options& o)`: Comparator prioritizing the selected `SortKey` (`Size` largest first, `Time` newest first). In all cases, names are compared case-insensitively with a case-sensitive tie-break.
- `sortChildren(std::vector<Node>& v, const Options& o)`: Applies `std::stable_sort` to a directory's children, observing `--dirs-first` and `--reverse`.

### 5. Formatting and Output (`Printer`)

- `class Printer`: Manages buffered output rendering.
  - `tree(const Node& root, const std::string& label)`: Walks the tree recursively, prepending either Unicode box branches (`├── `, `└── `, `│   `) or ASCII branches (`|-- `, `` `-- ``, `|   `).
  - `list(const Node& root, const std::string& label, bool header)`: Produces flat tabular output displaying permissions, size, modification time, and file names.
  - `summary(std::uintmax_t duTotal)`: Prints aggregate directory count, file count, and byte total.
  - `styledName(const Node& n, const std::string& text)`: Colorizes output using ANSI escape codes based on file type (directories: blue, executables: green, symlinks: cyan, errors: red, meta/dim: dim text).
  - `flush()`: Writes internal buffer to standard output using `std::fwrite`.

---

## Configuration

`ftree` is configured through command-line flags and environment variables:

- **Environment Variables**:
  - `NO_COLOR`: When present in the environment (and `-C` is not explicitly set), color output is disabled.
- **TTY Detection**:
  - Colors default to enabled only when standard output is connected to a terminal (via `_isatty` on Windows or `isatty` on POSIX). Piped output defaults to no color.
- **Console Modes (Windows)**:
  - Console output code page is set to UTF-8 (`SetConsoleOutputCP(CP_UTF8)`).
  - Virtual terminal processing (`ENABLE_VIRTUAL_TERMINAL_PROCESSING`) is enabled on Windows console output handles to support ANSI escape sequences.

---

## Inputs and Outputs

### Inputs

- **CLI Arguments**: Zero, one, or more directory or file paths along with display, filter, and sorting flags.
- **Filesystem Entries**: Directory listings and metadata read via standard filesystem APIs and platform system calls.

### Outputs

- **Standard Output (`stdout`)**:
  - Structured tree hierarchy or tabular list representation.
  - Optional summary line containing counts of directories, files, and total bytes.
  - Inline access errors formatted as `[error message]` adjacent to affected nodes.
- **Standard Error (`stderr`)**:
  - Usage and syntax errors resulting from malformed CLI options or arguments.
- **Exit Codes**:
  - `0`: Execution succeeded without error.
  - `1`: One or more input paths were not found.
  - `2`: Invalid command-line usage or arguments.
