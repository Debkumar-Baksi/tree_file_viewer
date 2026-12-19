# ftree 🌳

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

## ✨ Features

- **Tree view**: directories drawn with box-drawing characters, or plain ASCII with `--ascii`
- **List view** (`-l`): one folder as a flat list, like `dir` or `ls -l`, with permissions, size and date
- **Cross-platform**: Windows, Linux and macOS, built from one source file with no dependencies
- **Colors**: directories in blue, executables in green, symlinks in cyan. Colors turn off when output goes to a pipe, and `NO_COLOR` is honored
- **Sizes**: human-readable (`4.2K`, `13M`), exact bytes, or total directory sizes (`--du`)
- **Filtering**: limit the depth, show only directories, ignore paths with glob patterns (`node_modules|*.o`) and show only matching files (`*.cpp|*.h`)
- **Sorting**: by name, size or modification time, with reverse order and directories first
- **Hidden files**: dotfiles and files with the Windows *hidden* attribute are skipped unless you pass `-a`
- **Safe**: symlinks and Windows junctions are never followed, so a loop can't make it run forever. Folders it can't read are marked inline (`[Access is denied]`) and the rest of the tree still prints
- **Unicode file names** work on Windows too (`日本/ファイル.txt` shows correctly)

---

## 📦 Installation

You need a C++17 compiler: GCC 8+, Clang 7+ or MSVC 2017 (15.7)+.

### Option 1: compile directly (simplest)

```bash
# Linux / macOS / MinGW on Windows
g++ -std=c++17 -O2 -o ftree src/ftree.cpp

# GCC 8 only: add -lstdc++fs at the end
```

> **MinGW on Windows:** add `-static` (`g++ -std=c++17 -O2 -static -o ftree.exe src/ftree.cpp`). Without it, the exe needs `libstdc++-6.dll` and `libgcc_s_seh-1.dll` and won't start outside the MSYS2 shell.

```bat
:: Windows with MSVC (run inside a "Developer Command Prompt")
cl /std:c++17 /O2 /EHsc /utf-8 src\ftree.cpp /Fe:ftree.exe
```

### Option 2: CMake

```bash
cmake -S . -B build
cmake --build build --config Release
# optional: install to the system (may need sudo)
cmake --install build
```

### Option 3: Make (Linux / macOS / MSYS2)

```bash
make                 # builds build/ftree
sudo make install    # copies it to /usr/local/bin
```

### Put it on your PATH

To run `ftree` from any folder like `ls` or `dir`:

**Linux / macOS**

```bash
sudo cp build/ftree /usr/local/bin/
# or, without sudo:
mkdir -p ~/.local/bin && cp build/ftree ~/.local/bin/   # make sure ~/.local/bin is on PATH
```

**Windows (PowerShell)**

```powershell
New-Item -ItemType Directory -Force "$env:USERPROFILE\bin" | Out-Null
Copy-Item .\build\ftree.exe "$env:USERPROFILE\bin\"
# Add the folder to your user PATH (once), then open a new terminal:
[Environment]::SetEnvironmentVariable("Path", $env:Path + ";$env:USERPROFILE\bin", "User")
```

> **Why `ftree` and not `tree`?** Windows already has a built-in `tree` command, and many Linux systems do too. A different name avoids clashes. If you want `tree`, add an alias, e.g. `alias tree=ftree` in `~/.bashrc`, or `Set-Alias tree ftree` in your PowerShell `$PROFILE`.

---

## 🚀 Usage

```
ftree [options] [path ...]
```

If you give no path, it uses the current directory. You can pass several paths.

### Display

| Flag | Description |
|------|-------------|
| `-l`, `--list` | Flat listing of one directory (like `dir` / `ls -l`) |
| `-L`, `--level N` | Go at most N levels deep |
| `-a`, `--all` | Show hidden files |
| `-d`, `--dirs-only` | Show only directories |
| `-f`, `--full-path` | Print each entry's full path |
| `-s`, `--size` | Show human-readable sizes |
| `-b`, `--bytes` | Show exact sizes in bytes |
| `--du` | Show total directory sizes (implies `-s`) |
| `-D`, `--date` | Show last-modified time |
| `--ascii` | Draw with ASCII (`|--`, `` `-- ``) instead of Unicode |
| `-C`, `--color` / `-n`, `--no-color` | Always / never use colors |
| `--no-summary` | Don't print the "N directories, M files" line |

### Filtering

| Flag | Description |
|------|-------------|
| `-I`, `--ignore PATTERN` | Skip entries that match (files *and* directories) |
| `-P`, `--pattern PATTERN` | Show only files that match (directories are still shown) |
| `--prune` | Hide directories left empty after filtering |

Patterns support `*` and `?`, and you can separate alternatives with `|`. On Windows, matching ignores case.

### Sorting

| Flag | Description |
|------|-------------|
| `--sort KEY` | `name` (default), `size`, `time`, `none` |
| `-S` | By size, largest first |
| `-t` | By modification time, newest first |
| `-U` | Unsorted (directory order, fastest) |
| `-r`, `--reverse` | Reverse the order |
| `--dirs-first` | Directories before files |

You can combine short flags: `ftree -asD -L2 src`.

### Examples

```bash
ftree                                   # tree of the current folder
ftree -L 2 ~/projects                   # only two levels deep
ftree -d                                # just the folder structure
ftree -I "node_modules|.git|build"      # skip the noisy folders
ftree -P "*.cpp|*.h" --prune            # only C++ sources, hide empty folders
ftree --du -L 1 -S                      # which folder is eating my disk?
ftree -l                                # like `dir` / `ls -l`
ftree -l -s -t                          # listing, human sizes, newest first
ftree -f -n > files.txt                 # plain full paths into a file
```

List view output:

```
$ ftree -l -s
-rw-rw-rw-            705B  2026-12-19 14:41  CMakeLists.txt
-rw-rw-rw-            1.0K  2026-12-19 14:41  LICENSE
-rw-rw-rw-            473B  2026-12-19 14:41  Makefile
-rw-rw-rw-            8.7K  2026-12-19 14:41  README.md
drwxrwxrwx           <DIR>  2026-12-19 14:40  src

1 directory, 4 files, 11K total
```

### Exit codes

| Code | Meaning |
|------|---------|
| `0` | Success |
| `1` | At least one path did not exist |
| `2` | Invalid command-line usage |

---

## 🔧 How it works

All the code is in [`src/ftree.cpp`](src/ftree.cpp) (about 730 lines) and uses only the C++17 standard library plus a few OS calls.

1. **Parsing arguments.** A small hand-written parser handles short flags, combined flags (`-asD`), attached values (`-L2`), long flags (`--level=2` or `--level 2`) and `--`. On Windows it reads the wide-character command line (`CommandLineToArgvW`) and converts it to UTF-8, so paths with non-ASCII names work.

2. **Scanning.** `build()` reads each directory with `std::filesystem::directory_iterator` and makes a `Node` for each entry (name, type, size, mtime, permissions, symlink target). Filters are applied as it goes: hidden, ignore, dirs-only and include. It recurses into subdirectories until it reaches the `-L` depth.
   - It never descends into symlinks or Windows reparse points (junctions), which rules out infinite loops.
   - Every filesystem call uses the `std::error_code` overloads, so a permission error is recorded on that node and the scan carries on. Exceptions are never thrown.
   - With `--du`, folders below the depth limit are still walked to add up their sizes; they just aren't printed.

3. **Sorting.** The children of each directory are sorted with `std::stable_sort`. Names compare case-insensitively, with a case-sensitive tie-break so the order is stable.

4. **Printing.** The `Printer` walks the in-memory tree and builds a prefix string at each level: `│   ` while the parent still has siblings below it, and blank space once the parent was the last entry. Each entry gets `├── `, or `└── ` if it is the last. Output collects in a buffer and is written in chunks, so even huge trees print fast.

5. **Terminal setup.** On Windows it switches the console to UTF-8 (`SetConsoleOutputCP`) so the box characters render, and turns on ANSI escape handling (`ENABLE_VIRTUAL_TERMINAL_PROCESSING`) for colors. Colors are on only when stdout is a real terminal and `NO_COLOR` isn't set.

---

## 🗂️ Project layout

```
.
├── src/
│   └── ftree.cpp      # the whole program
├── CMakeLists.txt     # CMake build
├── Makefile           # make build (Linux / macOS / MSYS2)
├── LICENSE            # MIT
└── README.md
```

---

## 🤝 Contributing

Contributions are welcome!

1. Fork the repo and create a branch: `git checkout -b feature/my-idea`
2. Keep it to one file with no dependencies, and make it compile without warnings using `-Wall -Wextra -pedantic`
3. Test it on Windows *and* Linux/macOS if you can
4. Open a pull request that describes what changed and why

Some ideas: JSON output (`-J`), `.gitignore`-aware filtering, file-type icons, a recursive list mode (`-R`), and showing the owner and group in list mode on POSIX.

---

## 📄 License

[MIT](LICENSE): free to use, modify and share.
