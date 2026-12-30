// ftree - a fast, cross-platform tree-style file viewer.
//
// Shows a directory as a tree (like `tree`) or as a flat listing
// (like `dir` on Windows and `ls -l` on Linux/macOS).
//
// Single file, no dependencies beyond the C++17 standard library.
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <iostream>
#include <string>
#include <system_error>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <io.h>
#ifdef _MSC_VER
#pragma comment(lib, "shell32.lib")
#endif
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;

static const char* const kVersion = "1.0.0";

// ---------------------------------------------------------------------------
// Options
// ---------------------------------------------------------------------------

enum class SortKey { Name, Size, Time, None };

struct Options {
    bool showHidden = false;  // -a
    bool dirsOnly = false;    // -d
    bool fullPath = false;    // -f
    bool showSize = false;    // -s / -b / --du
    bool exactBytes = false;  // -b
    bool du = false;          // --du
    bool showDate = false;    // -D
    bool dirsFirst = false;   // --dirs-first
    bool reverse = false;     // -r
    bool list = false;        // -l
    bool ascii = false;       // --ascii
    bool summary = true;      // --no-summary
    bool prune = false;       // --prune
    int color = -1;           // -1 auto, 0 off, 1 on
    int maxDepth = -1;        // -L, -1 = unlimited
    SortKey sort = SortKey::Name;
    std::vector<std::string> ignore;   // -I patterns
    std::vector<std::string> include;  // -P patterns
    std::vector<std::string> paths;
};

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------

// path -> UTF-8 std::string (works for both C++17 and C++20 char8_t).
static std::string toUtf8(const fs::path& p) {
    auto s = p.u8string();
    return std::string(s.begin(), s.end());
}

// UTF-8 std::string -> path.
static fs::path fromUtf8(const std::string& s) {
#ifdef __cpp_char8_t
    return fs::path(std::u8string(s.begin(), s.end()));
#else
    return fs::u8path(s);
#endif
}

static char foldCase(char c) {
#ifdef _WIN32
    // Windows file names are case-insensitive.
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
#else
    return c;
#endif
}

// Glob matching with '*' and '?'.
static bool globMatch(const std::string& pat, const std::string& str) {
    size_t p = 0, s = 0, star = std::string::npos, mark = 0;
    while (s < str.size()) {
        if (p < pat.size() && (pat[p] == '?' || foldCase(pat[p]) == foldCase(str[s]))) {
            ++p;
            ++s;
        } else if (p < pat.size() && pat[p] == '*') {
            star = p++;
            mark = s;
        } else if (star != std::string::npos) {
            p = star + 1;
            s = ++mark;
        } else {
            return false;
        }
    }
    while (p < pat.size() && pat[p] == '*') ++p;
    return p == pat.size();
}

static bool matchesAny(const std::vector<std::string>& pats, const std::string& name) {
    for (const auto& p : pats)
        if (globMatch(p, name)) return true;
    return false;
}

// Split "a|b|c" into {"a","b","c"} (same convention as `tree -I`).
static void addPatterns(std::vector<std::string>& out, const std::string& arg) {
    size_t start = 0;
    while (start <= arg.size()) {
        size_t bar = arg.find('|', start);
        if (bar == std::string::npos) bar = arg.size();
        if (bar > start) out.push_back(arg.substr(start, bar - start));
        start = bar + 1;
    }
}

static std::string toLower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

static std::string humanSize(std::uintmax_t bytes) {
    static const char* units[] = {"B", "K", "M", "G", "T", "P", "E"};
    double v = static_cast<double>(bytes);
    int i = 0;
    while (v >= 1024.0 && i < 6) {
        v /= 1024.0;
        ++i;
    }
    char buf[32];
    if (i == 0)
        std::snprintf(buf, sizeof buf, "%lluB", static_cast<unsigned long long>(bytes));
    else if (v < 10.0)
        std::snprintf(buf, sizeof buf, "%.1f%s", v, units[i]);
    else
        std::snprintf(buf, sizeof buf, "%.0f%s", v, units[i]);
    return buf;
}

static std::string groupedBytes(std::uintmax_t bytes) {
    std::string digits = std::to_string(bytes), out;
    int n = 0;
    for (auto it = digits.rbegin(); it != digits.rend(); ++it) {
        if (n && n % 3 == 0) out.push_back(',');
        out.push_back(*it);
        ++n;
    }
    std::reverse(out.begin(), out.end());
    return out;
}

static std::string padLeft(const std::string& s, size_t w) {
    return s.size() >= w ? s : std::string(w - s.size(), ' ') + s;
}

static std::string formatTime(fs::file_time_type ft) {
    using namespace std::chrono;
    // Portable C++17 conversion from the filesystem clock to system_clock.
    auto sys = time_point_cast<system_clock::duration>(ft - fs::file_time_type::clock::now() +
                                                       system_clock::now());
    std::time_t t = system_clock::to_time_t(sys);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M", &tm);
    return buf;
}

static std::string permString(const fs::file_status& st, bool isDir, bool isLink) {
    using P = fs::perms;
    P p = st.permissions();
    std::string s;
    s += isLink ? 'l' : isDir ? 'd' : '-';
    auto bit = [&](P b, char c) { s += (p != P::unknown && (p & b) != P::none) ? c : '-'; };
    bit(P::owner_read, 'r');
    bit(P::owner_write, 'w');
    bit(P::owner_exec, 'x');
    bit(P::group_read, 'r');
    bit(P::group_write, 'w');
    bit(P::group_exec, 'x');
    bit(P::others_read, 'r');
    bit(P::others_write, 'w');
    bit(P::others_exec, 'x');
    return s;
}

// ---------------------------------------------------------------------------
// File tree model
// ---------------------------------------------------------------------------

struct Node {
    fs::path path;
    std::string name;
    bool isDir = false;
    bool isLink = false;  // symlink, or junction / reparse point on Windows
    bool isExec = false;
    bool hidden = false;
    std::uintmax_t size = 0;  // file size, or total size with --du
    fs::file_time_type mtime{};
    fs::file_status status{};
    std::string linkTarget;
    std::string error;
    std::vector<Node> children;
};

static Node makeNode(const fs::directory_entry& de) {
    Node n;
    std::error_code ec;
    n.path = de.path();
    n.name = toUtf8(de.path().filename());

    n.isLink = de.is_symlink(ec);
#ifdef _WIN32
    DWORD attrs = GetFileAttributesW(n.path.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES) {
        if (attrs & FILE_ATTRIBUTE_HIDDEN) n.hidden = true;
        if (attrs & FILE_ATTRIBUTE_REPARSE_POINT) n.isLink = true;  // junctions too
    }
#endif
    if (!n.name.empty() && n.name[0] == '.') n.hidden = true;

    if (n.isLink) {
        auto target = fs::read_symlink(n.path, ec);
        if (!ec) n.linkTarget = toUtf8(target);
    }

    n.isDir = de.is_directory(ec);
    n.status = de.status(ec);
    if (ec) n.status = de.symlink_status(ec);

    if (!n.isDir) {
        auto sz = de.file_size(ec);
        n.size = ec ? 0 : sz;
    }
    auto mt = de.last_write_time(ec);
    if (!ec) n.mtime = mt;

#ifdef _WIN32
    if (!n.isDir) {
        static const char* exts[] = {".exe", ".bat", ".cmd", ".com", ".ps1", ".msi"};
        std::string ext = toLower(toUtf8(n.path.extension()));
        for (auto e : exts)
            if (ext == e) n.isExec = true;
    }
#else
    if (!n.isDir) {
        using P = fs::perms;
        n.isExec =
            (n.status.permissions() & (P::owner_exec | P::group_exec | P::others_exec)) != P::none;
    }
#endif
    return n;
}

// Total size of a directory's contents (used by --du beyond the depth limit).
static std::uintmax_t diskUsage(const fs::path& dir, const Options& o) {
    std::uintmax_t total = 0;
    std::error_code ec;
    fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec),
        end;
    for (; !ec && it != end; it.increment(ec)) {
        std::error_code e2;
        if (it->is_symlink(e2)) {
            if (it->is_directory(e2)) it.disable_recursion_pending();
            continue;
        }
        if (!o.showHidden) {
            std::string nm = toUtf8(it->path().filename());
            if (!nm.empty() && nm[0] == '.') {
                if (it->is_directory(e2)) it.disable_recursion_pending();
                continue;
            }
        }
        if (it->is_regular_file(e2)) {
            auto sz = it->file_size(e2);
            if (!e2) total += sz;
        }
    }
    return total;
}

static bool lessBy(const Node& a, const Node& b, const Options& o) {
    switch (o.sort) {
        case SortKey::Size:
            if (a.size != b.size) return a.size > b.size;  // biggest first
            break;
        case SortKey::Time:
            if (a.mtime != b.mtime) return a.mtime > b.mtime;  // newest first
            break;
        default:
            break;
    }
    std::string la = toLower(a.name), lb = toLower(b.name);
    if (la != lb) return la < lb;
    return a.name < b.name;
}

static void sortChildren(std::vector<Node>& v, const Options& o) {
    if (o.sort == SortKey::None && !o.dirsFirst) return;
    std::stable_sort(v.begin(), v.end(), [&](const Node& a, const Node& b) {
        if (o.dirsFirst && a.isDir != b.isDir) return a.isDir;
        if (o.sort == SortKey::None) return false;
        return o.reverse ? lessBy(b, a, o) : lessBy(a, b, o);
    });
}

// Read `node`'s directory and recurse according to the options.
// `depth` is the depth of `node` itself (root = 0).
static void build(Node& node, int depth, const Options& o) {
    std::error_code ec;
    fs::directory_iterator it(node.path, ec), end;
    if (ec) {
        node.error = ec.message();
        return;
    }

    for (; it != end; it.increment(ec)) {
        if (ec) {
            node.error = ec.message();
            break;
        }
        Node child = makeNode(*it);

        if (child.hidden && !o.showHidden) continue;
        if (!o.ignore.empty() && matchesAny(o.ignore, child.name)) continue;
        if (o.dirsOnly && !child.isDir) continue;
        if (!child.isDir && !o.include.empty() && !matchesAny(o.include, child.name)) continue;

        if (child.isDir && !child.isLink) {
            bool descend = o.maxDepth < 0 || depth + 1 < o.maxDepth;
            if (descend) {
                build(child, depth + 1, o);
                if (o.prune && child.children.empty() && child.error.empty()) continue;
            } else if (o.du) {
                child.size = diskUsage(child.path, o);
            }
        }
        if (o.du) node.size += child.size;
        node.children.push_back(std::move(child));
    }
    sortChildren(node.children, o);
}

// ---------------------------------------------------------------------------
// Output
// ---------------------------------------------------------------------------

namespace ansi {
const char* const reset = "\x1b[0m";
const char* const dir = "\x1b[1;34m";
const char* const link = "\x1b[1;36m";
const char* const exec = "\x1b[1;32m";
const char* const err = "\x1b[31m";
const char* const dim = "\x1b[2m";
}  // namespace ansi

struct Stats {
    std::uintmax_t dirs = 0, files = 0, bytes = 0;
};

class Printer {
   public:
    explicit Printer(const Options& o) : o_(o) {
        if (o.ascii) {
            tee_ = "|-- ";
            last_ = "`-- ";
            pipe_ = "|   ";
        } else {
            tee_ = "\u251C\u2500\u2500 ";
            last_ = "\u2514\u2500\u2500 ";
            pipe_ = "\u2502   ";
        }
        blank_ = "    ";
    }

    void tree(const Node& root, const std::string& label) {
        out_ += paint(ansi::dir, label);
        if (!root.error.empty()) out_ += " " + paint(ansi::err, "[" + root.error + "]");
        out_ += '\n';
        walk(root, "", label);
        flush();
    }

    void list(const Node& root, const std::string& label, bool header) {
        if (header)
            out_ += "\n" + paint(ansi::dim, "Directory of ") + paint(ansi::dir, label) + "\n\n";
        if (!root.error.empty()) out_ += paint(ansi::err, "[" + root.error + "]") + "\n";
        for (const auto& n : root.children) {
            count(n);
            std::string size;
            if (n.isDir && !o_.du)
                size = "<DIR>";
            else
                size = o_.exactBytes || !o_.showSize ? groupedBytes(n.size) : humanSize(n.size);
            out_ += permString(n.status, n.isDir, n.isLink) + "  ";
            out_ += padLeft(size, 14) + "  ";
            out_ += formatTime(n.mtime) + "  ";
            out_ += styledName(n, n.name);
            out_ += '\n';
        }
        flush();
    }

    void summary(std::uintmax_t duTotal) {
        if (!o_.summary) return;
        std::string s = "\n" + std::to_string(stats_.dirs) +
                        (stats_.dirs == 1 ? " directory, " : " directories, ") +
                        std::to_string(stats_.files) + (stats_.files == 1 ? " file" : " files");
        if (o_.showSize || o_.list) {
            std::uintmax_t total = o_.du ? duTotal : stats_.bytes;
            s += ", " +
                 (o_.exactBytes || (!o_.showSize && o_.list) ? groupedBytes(total) + " bytes"
                                                             : humanSize(total)) +
                 " total";
        }
        out_ += paint(ansi::dim, s) + "\n";
        flush();
    }

   private:
    void walk(const Node& node, const std::string& prefix, const std::string& displayPath) {
        for (size_t i = 0; i < node.children.size(); ++i) {
            const Node& n = node.children[i];
            bool isLast = i + 1 == node.children.size();
            count(n);

            std::string childPath = joinDisplay(displayPath, n.name);
            out_ += prefix;
            out_ += paint(ansi::dim, isLast ? last_ : tee_);
            out_ += meta(n);
            out_ += styledName(n, o_.fullPath ? childPath : n.name);
            if (!n.error.empty()) out_ += " " + paint(ansi::err, "[" + n.error + "]");
            out_ += '\n';
            if (out_.size() > (1u << 16)) flush();

            if (n.isDir && !n.children.empty())
                walk(n, prefix + paint(ansi::dim, isLast ? blank_ : pipe_), childPath);
        }
    }

    std::string meta(const Node& n) const {
        if (!o_.showSize && !o_.showDate) return "";
        std::string m = "[";
        if (o_.showSize) {
            std::string sz;
            if (n.isDir && !o_.du)
                sz = "-";
            else
                sz = o_.exactBytes ? groupedBytes(n.size) : humanSize(n.size);
            m += padLeft(sz, o_.exactBytes ? 13 : 6);
        }
        if (o_.showDate) {
            if (o_.showSize) m += "  ";
            m += formatTime(n.mtime);
        }
        return m + "]  ";
    }

    std::string styledName(const Node& n, const std::string& text) const {
        std::string s;
        if (n.isLink)
            s = paint(ansi::link, text);
        else if (n.isDir)
            s = paint(ansi::dir, text);
        else if (n.isExec)
            s = paint(ansi::exec, text);
        else
            s = text;
        if (n.isLink && !n.linkTarget.empty()) s += " -> " + n.linkTarget;
        return s;
    }

    void count(const Node& n) {
        if (n.isDir)
            ++stats_.dirs;
        else {
            ++stats_.files;
            stats_.bytes += n.size;
        }
    }

    std::string paint(const char* code, const std::string& text) const {
        return o_.color == 1 ? std::string(code) + text + ansi::reset : text;
    }

    static std::string joinDisplay(const std::string& base, const std::string& name) {
        if (base.empty()) return name;
        char last = base.back();
        if (last == '/' || last == '\\') return base + name;
        return base + static_cast<char>(fs::path::preferred_separator) + name;
    }

    void flush() {
        std::fwrite(out_.data(), 1, out_.size(), stdout);
        out_.clear();
    }

    const Options& o_;
    Stats stats_;
    std::string out_;
    const char *tee_, *last_, *pipe_, *blank_;
};

// ---------------------------------------------------------------------------
// Command line
// ---------------------------------------------------------------------------

static void printHelp() {
    std::printf(
        "ftree %s - a tree-style file viewer (like tree, dir and ls)\n"
        "\n"
        "Usage: ftree [options] [path ...]\n"
        "\n"
        "Display:\n"
        "  -l, --list            Flat listing of one directory (like `dir` / `ls -l`)\n"
        "  -L, --level N         Descend at most N levels deep\n"
        "  -a, --all             Show hidden files (dotfiles / Windows hidden attribute)\n"
        "  -d, --dirs-only       List directories only\n"
        "  -f, --full-path       Print the full path of each entry\n"
        "  -s, --size            Show file sizes (human readable: 4.2K, 13M, ...)\n"
        "  -b, --bytes           Show exact sizes in bytes\n"
        "      --du              Show cumulative directory sizes (implies -s)\n"
        "  -D, --date            Show last modification time\n"
        "      --ascii           Draw the tree with plain ASCII characters\n"
        "  -C, --color           Always use colors\n"
        "  -n, --no-color        Never use colors (NO_COLOR is also honored)\n"
        "      --no-summary      Do not print the directory/file count\n"
        "\n"
        "Filtering:\n"
        "  -I, --ignore PATTERN  Skip entries matching PATTERN (e.g. \"node_modules|*.o\")\n"
        "  -P, --pattern PATTERN Only show files matching PATTERN (e.g. \"*.cpp|*.h\")\n"
        "      --prune           Hide directories that end up empty\n"
        "\n"
        "Sorting:\n"
        "      --sort KEY        name (default), size, time or none\n"
        "  -S                    Sort by size, largest first\n"
        "  -t                    Sort by modification time, newest first\n"
        "  -U                    Do not sort (directory order)\n"
        "  -r, --reverse         Reverse the sort order\n"
        "      --dirs-first      List directories before files\n"
        "\n"
        "  -h, --help            Show this help\n"
        "  -v, --version         Show version\n"
        "\n"
        "Patterns support * and ?; separate alternatives with |.\n"
        "Short flags can be combined: ftree -asD -L 2 src\n",
        kVersion);
}

[[noreturn]] static void usageError(const std::string& msg) {
    std::fprintf(stderr, "ftree: %s\nTry 'ftree --help' for more information.\n", msg.c_str());
    std::exit(2);
}

static std::vector<std::string> getArgs(int argc, char** argv) {
    std::vector<std::string> args;
#ifdef _WIN32
    // Use the wide command line so non-ASCII paths survive, then convert to UTF-8.
    (void)argc;
    (void)argv;
    int n = 0;
    LPWSTR* w = CommandLineToArgvW(GetCommandLineW(), &n);
    if (w) {
        for (int i = 1; i < n; ++i) {
            int len = WideCharToMultiByte(CP_UTF8, 0, w[i], -1, nullptr, 0, nullptr, nullptr);
            std::string s(len > 0 ? len - 1 : 0, '\0');
            if (len > 1) WideCharToMultiByte(CP_UTF8, 0, w[i], -1, &s[0], len, nullptr, nullptr);
            args.push_back(std::move(s));
        }
        LocalFree(w);
        return args;
    }
#endif
    for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);
    return args;
}

static int parseInt(const std::string& s, const char* what) {
    try {
        size_t used = 0;
        int v = std::stoi(s, &used);
        if (used != s.size() || v < 1) throw 0;
        return v;
    } catch (...) {
        usageError(std::string("invalid ") + what + ": '" + s + "'");
    }
}

static SortKey parseSort(const std::string& s) {
    if (s == "name") return SortKey::Name;
    if (s == "size") return SortKey::Size;
    if (s == "time") return SortKey::Time;
    if (s == "none") return SortKey::None;
    usageError("invalid sort key '" + s + "' (use name, size, time or none)");
}

static Options parseArgs(const std::vector<std::string>& args) {
    Options o;
    bool onlyPaths = false;

    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];

        auto needValue = [&](const std::string& opt) -> std::string {
            if (i + 1 >= args.size()) usageError("option '" + opt + "' requires a value");
            return args[++i];
        };

        if (onlyPaths || a.size() < 2 || a[0] != '-') {
            o.paths.push_back(a);
            continue;
        }
        if (a == "--") {
            onlyPaths = true;
            continue;
        }

        if (a[1] == '-') {
            std::string name = a.substr(2), value;
            bool hasValue = false;
            size_t eq = name.find('=');
            if (eq != std::string::npos) {
                value = name.substr(eq + 1);
                name.resize(eq);
                hasValue = true;
            }
            auto val = [&]() { return hasValue ? value : needValue("--" + name); };

            if (name == "all")
                o.showHidden = true;
            else if (name == "dirs-only")
                o.dirsOnly = true;
            else if (name == "full-path")
                o.fullPath = true;
            else if (name == "size")
                o.showSize = true;
            else if (name == "bytes")
                o.showSize = o.exactBytes = true;
            else if (name == "du")
                o.showSize = o.du = true;
            else if (name == "date")
                o.showDate = true;
            else if (name == "dirs-first" || name == "dirsfirst")
                o.dirsFirst = true;
            else if (name == "reverse")
                o.reverse = true;
            else if (name == "list")
                o.list = true;
            else if (name == "ascii")
                o.ascii = true;
            else if (name == "color")
                o.color = 1;
            else if (name == "no-color")
                o.color = 0;
            else if (name == "no-summary")
                o.summary = false;
            else if (name == "prune")
                o.prune = true;
            else if (name == "level")
                o.maxDepth = parseInt(val(), "level");
            else if (name == "ignore")
                addPatterns(o.ignore, val());
            else if (name == "pattern")
                addPatterns(o.include, val());
            else if (name == "sort")
                o.sort = parseSort(val());
            else if (name == "help") {
                printHelp();
                std::exit(0);
            } else if (name == "version") {
                std::printf("ftree %s\n", kVersion);
                std::exit(0);
            } else
                usageError("unknown option '" + a + "'");
            continue;
        }

        // Short options, possibly combined (-asD) and with attached values (-L2).
        for (size_t j = 1; j < a.size(); ++j) {
            char c = a[j];
            auto attachedOrNext = [&](const char* opt) {
                std::string rest = a.substr(j + 1);
                j = a.size();
                return rest.empty() ? needValue(opt) : rest;
            };
            switch (c) {
                case 'a':
                    o.showHidden = true;
                    break;
                case 'd':
                    o.dirsOnly = true;
                    break;
                case 'f':
                    o.fullPath = true;
                    break;
                case 's':
                    o.showSize = true;
                    break;
                case 'b':
                    o.showSize = o.exactBytes = true;
                    break;
                case 'D':
                    o.showDate = true;
                    break;
                case 'r':
                    o.reverse = true;
                    break;
                case 'l':
                    o.list = true;
                    break;
                case 'C':
                    o.color = 1;
                    break;
                case 'n':
                    o.color = 0;
                    break;
                case 'S':
                    o.sort = SortKey::Size;
                    break;
                case 't':
                    o.sort = SortKey::Time;
                    break;
                case 'U':
                    o.sort = SortKey::None;
                    break;
                case 'L':
                    o.maxDepth = parseInt(attachedOrNext("-L"), "level");
                    break;
                case 'I':
                    addPatterns(o.ignore, attachedOrNext("-I"));
                    break;
                case 'P':
                    addPatterns(o.include, attachedOrNext("-P"));
                    break;
                case 'h':
                    printHelp();
                    std::exit(0);
                case 'v':
                    std::printf("ftree %s\n", kVersion);
                    std::exit(0);
                default:
                    usageError(std::string("unknown option '-") + c + "'");
            }
        }
    }
    if (o.paths.empty()) o.paths.push_back(".");
    return o;
}

static bool stdoutIsTerminal() {
#ifdef _WIN32
    return _isatty(_fileno(stdout)) != 0;
#else
    return isatty(fileno(stdout)) != 0;
#endif
}

static void setupConsole(Options& o) {
    if (o.color == -1) {
        const char* noColor = std::getenv("NO_COLOR");
        o.color = (stdoutIsTerminal() && !(noColor && *noColor)) ? 1 : 0;
    }
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);  // so the box-drawing characters render
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (o.color == 1 && h != INVALID_HANDLE_VALUE && GetConsoleMode(h, &mode)) {
        if (!SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING))
            o.color = 0;  // very old console: no ANSI support
    }
#endif
}

int main(int argc, char** argv) {
    Options o = parseArgs(getArgs(argc, argv));
    setupConsole(o);

    int rc = 0;
    Printer printer(o);
    std::uintmax_t duTotal = 0;
    bool printedAny = false;

    for (const auto& arg : o.paths) {
        fs::path p = fromUtf8(arg);
        std::error_code ec;
        auto st = fs::status(p, ec);
        if (ec || !fs::exists(st)) {
            std::fprintf(stderr, "ftree: %s: no such file or directory\n", arg.c_str());
            rc = 1;
            continue;
        }
        if (!fs::is_directory(st)) {
            // A plain file: just print it, like ls does.
            std::printf("%s\n", arg.c_str());
            continue;
        }

        Node root;
        root.path = p;
        root.isDir = true;
        if (o.list) {
            Options flat = o;
            flat.maxDepth = 1;
            build(root, 0, flat);
            printer.list(root, arg, o.paths.size() > 1 || printedAny);
        } else {
            if (printedAny) std::fputc('\n', stdout);
            build(root, 0, o);
            printer.tree(root, arg);
        }
        duTotal += root.size;
        printedAny = true;
    }

    if (printedAny) printer.summary(duTotal);
    std::fflush(stdout);
    return rc;
}
