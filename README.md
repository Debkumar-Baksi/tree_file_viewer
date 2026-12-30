# ftree

**A tree-style file viewer for the command line, written in C++17.**

`ftree` shows a folder as a tree (like the classic `tree` command), or as a flat listing like `dir` on Windows and `ls -l` on Linux and macOS. The same command and the same flags work on every OS.

```
$ ftree -s
.
├── [  705B]  CMakeLists.txt
├── [  1.0K]  LICENSE
├── [  473B]  Makefile
├── [  8.7K]  README.md
└── [     -]  src
    └── [   26K]  ftree.cpp

1 directory, 5 files, 37K total
```

---

## Features

- **Tree view**: directories drawn with box-drawing characters, or plain ASCII with `--ascii`
- **List view** (`-l`): one folder as a flat list, like `dir` or `ls -l`, with permissions, size and date
- **Cross-platform**: Windows, Linux and macOS, built from one source file with no dependencies
- **Colors**: directories in blue, executables in green, symlinks in cyan. Colors turn off when output goes to a pipe, and `NO_COLOR` is honored
- **Sizes**: human-readable (`4.2K`, `13M`), exact bytes, or total directory sizes (`--du`)
- **Filtering**: limit the depth, show only directories, ignore paths with glob patterns (`node_modules|*.o`) and show only matching files (`*.cpp|*.h`)
- **Sorting**: by name, size or modification time, with reverse order and directories first
- **Hidden files**: dotfiles and files with the Windows *hidden* attribute are skipped unless you pass `-a`
- **Safe**: symlinks and Windows junctions are never followed, so a loop cannot cause infinite recursion. Folders that cannot be read are marked inline (`[Access is denied]`) while the remainder of the tree prints
- **Unicode file names**: works on Windows using UTF-8 console output

For a detailed overview of the code architecture, internals, configuration, and inputs/outputs, see [docs/GUIDE.md](docs/GUIDE.md).

---

## Installation

Building requires a C++17 compiler: GCC 8+, Clang 7+, or MSVC 2017 (15.7)+.

### Direct Compilation

Linux, macOS, or MinGW on Windows:

```bash
g++ -std=c++17 -O2 -o ftree src/ftree.cpp
# For GCC 8: append -lstdc++fs
```

On MinGW for Windows, add `-static` to avoid runtime DLL dependencies:

```bash
g++ -std=c++17 -O2 -static -o ftree.exe src/ftree.cpp
```

Windows with MSVC (run inside a Developer Command Prompt):

```bat
cl /std:c++17 /O2 /EHsc /utf-8 src\ftree.cpp /Fe:ftree.exe
```

### CMake

```bash
cmake -S . -B build
cmake --build build --config Release
cmake --install build
```

### Make (Linux, macOS, MSYS2)

```bash
make                 # builds build/ftree
sudo make install    # installs to /usr/local/bin
```

### Adding to PATH

**Linux / macOS**

```bash
sudo cp build/ftree /usr/local/bin/
# or local user installation:
mkdir -p ~/.local/bin && cp build/ftree ~/.local/bin/
```

**Windows (PowerShell)**

```powershell
New-Item -ItemType Directory -Force "$env:USERPROFILE\bin" | Out-Null
Copy-Item .\build\ftree.exe "$env:USERPROFILE\bin\"
[Environment]::SetEnvironmentVariable("Path", $env:Path + ";$env:USERPROFILE\bin", "User")
```

If you prefer the command name `tree`, set up an alias: `alias tree=ftree` in `~/.bashrc`, or `Set-Alias tree ftree` in your PowerShell profile.

---

## Usage

```
ftree [options] [path ...]
```

If no path is specified, `ftree` defaults to the current directory. Multiple paths may be provided.

### Display Options

| Flag | Description |
|------|-------------|
| `-l`, `--list` | Flat listing of one directory (like `dir` / `ls -l`) |
| `-L`, `--level N` | Descend at most N levels deep |
| `-a`, `--all` | Show hidden files |
| `-d`, `--dirs-only` | Show only directories |
| `-f`, `--full-path` | Print each entry's full path |
| `-s`, `--size` | Show human-readable sizes |
| `-b`, `--bytes` | Show exact sizes in bytes |
| `--du` | Show cumulative directory sizes (implies `-s`) |
| `-D`, `--date` | Show last modification time |
| `--ascii` | Draw tree with ASCII (`|--`, `` `-- ``) instead of Unicode box characters |
| `-C`, `--color` | Always use colors |
| `-n`, `--no-color` | Never use colors (`NO_COLOR` environment variable is also honored) |
| `--no-summary` | Do not print directory and file count summary |

### Filtering Options

| Flag | Description |
|------|-------------|
| `-I`, `--ignore PATTERN` | Skip entries matching PATTERN (files and directories) |
| `-P`, `--pattern PATTERN` | Only show files matching PATTERN (directories are still shown) |
| `--prune` | Hide directories left empty after filtering |

Patterns support `*` and `?`. Separate multiple alternatives with `|`. On Windows, pattern matching is case-insensitive.

### Sorting Options

| Flag | Description |
|------|-------------|
| `--sort KEY` | Sort by `name` (default), `size`, `time`, or `none` |
| `-S` | Sort by size, largest first |
| `-t` | Sort by modification time, newest first |
| `-U` | Do not sort (directory order) |
| `-r`, `--reverse` | Reverse sort order |
| `--dirs-first` | List directories before files |

Short options can be combined, for example: `ftree -asD -L2 src`.

### Examples

```bash
ftree                                   # tree of the current folder
ftree -L 2 ~/projects                   # only two levels deep
ftree -d                                # just the folder structure
ftree -I "node_modules|.git|build"      # skip specific folders
ftree -P "*.cpp|*.h" --prune            # only C++ sources, hide empty folders
ftree --du -L 1 -S                      # cumulative directory sizes, sorted by size
ftree -l                                # list view of current directory
ftree -l -s -t                          # list view with sizes, sorted by time
ftree -f -n > files.txt                 # plain full paths without color to a file
```

List view output format:

```
$ ftree -l -s
-rw-rw-rw-            705B  2026-12-19 14:41  CMakeLists.txt
-rw-rw-rw-            1.0K  2026-12-19 14:41  LICENSE
-rw-rw-rw-            473B  2026-12-19 14:41  Makefile
-rw-rw-rw-            8.7K  2026-12-19 14:41  README.md
drwxrwxrwx           <DIR>  2026-12-19 14:40  src

1 directory, 4 files, 11K total
```

### Exit Codes

| Code | Meaning |
|------|---------|
| `0` | Success |
| `1` | At least one path did not exist |
| `2` | Invalid command-line usage |

---

## Project Layout

```
.
├── src/
│   └── ftree.cpp      # application source code
├── CMakeLists.txt     # CMake build configuration
├── Makefile           # Make build configuration (Linux / macOS / MSYS2)
├── LICENSE            # MIT license file
└── README.md
```

---

## Contributing

1. Fork the repository and create a feature branch (`git checkout -b feature/my-idea`).
2. Keep changes contained to `src/ftree.cpp` without adding third-party dependencies.
3. Verify compilation without warnings using `-Wall -Wextra -pedantic`.
4. Test on Windows and Linux/macOS when possible.
5. Open a pull request.

---

## License

This project is licensed under the [MIT](LICENSE) license.
