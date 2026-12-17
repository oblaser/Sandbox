// easy-cut: cut and merge video files with ffmpeg.
// C++17, no dependencies besides the ffmpeg/ffprobe executables on PATH.

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <optional>
#include <random>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#include <io.h>
#else
#include <cerrno>
#include <cstring>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace fs = std::filesystem;

static const char* VERSION = "0.1.2";
static bool g_verbose = false;

struct Error : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// ------------------------------------------------------------ terminal colours
//
// Only the prefixes are coloured ("easy-cut: error:", "easy-cut: warning:", "Done:"). Colour is
// on per stream when it is a terminal, unless NO_COLOR is set or --no-color is given.

static bool g_color_out = false, g_color_err = false;  // set by init_color()

enum class Color { red, yellow, green };

// Wraps s in a bright ANSI colour if `on`.
static std::string paint(const std::string& s, Color c, bool on) {
    if (!on) return s;
    const char* code = c == Color::red ? "\033[91m" : c == Color::yellow ? "\033[93m" : "\033[92m";
    return code + s + "\033[0m";
}

#ifdef _WIN32

// NOT TESTED: the Windows code path has not been built or run yet.
static bool enable_vt(DWORD std_handle) {
    HANDLE h = GetStdHandle(std_handle);
    DWORD mode = 0;
    if (h == INVALID_HANDLE_VALUE || !GetConsoleMode(h, &mode)) return false;
    return SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
}

static void init_color(bool disabled) {
    const char* nc = std::getenv("NO_COLOR");
    if (disabled || (nc && *nc)) return;
    g_color_out = _isatty(_fileno(stdout)) && enable_vt(STD_OUTPUT_HANDLE);
    g_color_err = _isatty(_fileno(stderr)) && enable_vt(STD_ERROR_HANDLE);
}

#else

static void init_color(bool disabled) {
    const char* nc = std::getenv("NO_COLOR");
    if (disabled || (nc && *nc)) return;
    g_color_out = isatty(STDOUT_FILENO);
    g_color_err = isatty(STDERR_FILENO);
}

#endif

static void warn(const std::string& msg) {
    std::cerr << paint("easy-cut: warning:", Color::yellow, g_color_err) << " " << msg << "\n";
}

// ------------------------------------------------------------ process utils
//
// Child processes are started directly (posix_spawnp / CreateProcess), never through a shell, so
// no argument is ever interpreted by sh or cmd.exe.

enum class Output {
    inherit,  // child writes to our stdout/stderr
    capture,  // capture stdout, stderr goes to our stderr
    merged,   // capture stdout and stderr together
};

struct ProcResult {
    int code;
    std::string output;
};

#ifdef _WIN32

// Quotes one argument so that the child's CommandLineToArgvW / CRT parser gets it back unchanged.
static std::string quote_arg(const std::string& s) {
    if (!s.empty() && s.find_first_of(" \t\n\v\"") == std::string::npos) return s;
    std::string out = "\"";
    size_t backslashes = 0;
    for (char c : s) {
        if (c == '\\') {
            ++backslashes;
            continue;
        }
        if (c == '"') out.append(backslashes * 2 + 1, '\\');
        else out.append(backslashes, '\\');
        out += c;
        backslashes = 0;
    }
    out.append(backslashes * 2, '\\');
    return out + "\"";
}

#else

// Only used to show commands with -v; POSIX processes get their arguments as an argv array.
static std::string quote_arg(const std::string& s) {
    if (!s.empty() && s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
                                          "0123456789-_./:=+,") == std::string::npos)
        return s;
    std::string out = "'";
    for (char c : s) {
        if (c == '\'') out += "'\\''";
        else out += c;
    }
    return out + "'";
}

#endif

// The full command line, quoted. On Windows this is the exact string passed to CreateProcess;
// on POSIX it is for display only (-v).
static std::string join_cmd(const std::vector<std::string>& args) {
    std::string cmd;
    for (const auto& a : args) {
        if (!cmd.empty()) cmd += ' ';
        cmd += quote_arg(a);
    }
    return cmd;
}

#ifdef _WIN32

// NOT TESTED: the Windows code path has not been built or run yet.
static ProcResult run_process(const std::vector<std::string>& args, Output mode) {
    HANDLE read_end = nullptr, write_end = nullptr;
    if (mode != Output::inherit) {
        SECURITY_ATTRIBUTES sa = {sizeof sa, nullptr, TRUE};
        if (!CreatePipe(&read_end, &write_end, &sa, 0)) throw Error("could not create a pipe");
        SetHandleInformation(read_end, HANDLE_FLAG_INHERIT, 0);
    }

    STARTUPINFOA si = {};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = write_end ? write_end : GetStdHandle(STD_OUTPUT_HANDLE);
    si.hStdError = mode == Output::merged ? write_end : GetStdHandle(STD_ERROR_HANDLE);

    // No application name: CreateProcess searches PATH and adds ".exe". cmd.exe is not involved.
    std::string cmd = join_cmd(args);
    std::vector<char> buf(cmd.begin(), cmd.end());
    buf.push_back('\0');
    PROCESS_INFORMATION pi = {};
    BOOL ok = CreateProcessA(nullptr, buf.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr,
                             &si, &pi);
    DWORD err = GetLastError();
    if (write_end) CloseHandle(write_end);  // so ReadFile sees EOF when the child exits
    if (!ok) {
        if (read_end) CloseHandle(read_end);
        throw Error("could not start " + args[0] + " (error " + std::to_string(err) + ")");
    }

    std::string out;
    if (read_end) {
        char chunk[4096];
        DWORD n;
        while (ReadFile(read_end, chunk, sizeof chunk, &n, nullptr) && n > 0) out.append(chunk, n);
        CloseHandle(read_end);
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return {static_cast<int>(code), out};
}

#else

static ProcResult run_process(const std::vector<std::string>& args, Output mode) {
    std::vector<char*> argv;
    for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);

    int fds[2] = {-1, -1};
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    if (mode != Output::inherit) {
        if (pipe(fds) != 0) {
            posix_spawn_file_actions_destroy(&actions);
            throw Error("could not create a pipe");
        }
        posix_spawn_file_actions_adddup2(&actions, fds[1], STDOUT_FILENO);
        if (mode == Output::merged)
            posix_spawn_file_actions_adddup2(&actions, fds[1], STDERR_FILENO);
        posix_spawn_file_actions_addclose(&actions, fds[0]);
        posix_spawn_file_actions_addclose(&actions, fds[1]);
    }

    pid_t pid;
    int err = posix_spawnp(&pid, argv[0], &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    if (fds[1] != -1) close(fds[1]);  // so read() sees EOF when the child exits
    if (err != 0) {
        if (fds[0] != -1) close(fds[0]);
        throw Error("could not start " + args[0] + ": " + std::strerror(err));
    }

    std::string out;
    if (fds[0] != -1) {
        char chunk[4096];
        for (;;) {
            ssize_t n = read(fds[0], chunk, sizeof chunk);
            if (n > 0) out.append(chunk, static_cast<size_t>(n));
            else if (n == 0 || errno != EINTR) break;
        }
        close(fds[0]);
    }

    int status = 0;
    while (waitpid(pid, &status, 0) == -1 && errno == EINTR) {}
    int code = WIFEXITED(status) ? WEXITSTATUS(status)
               : WIFSIGNALED(status) ? 128 + WTERMSIG(status)
                                     : 1;
    return {code, out};
}

#endif

// The last argument must be the output file: it is removed if ffmpeg fails, so a broken or
// empty file doesn't block the next try (check_output already made sure it may be replaced).
static void run_ffmpeg(const std::vector<std::string>& args) {
    auto remove_output = [&] {
        std::error_code ec;
        fs::remove(args.back(), ec);
    };
    if (g_verbose) {
        std::cerr << "$ " << join_cmd(args) << "\n";
        int rc = run_process(args, Output::inherit).code;
        if (rc != 0) {
            remove_output();
            throw Error("ffmpeg failed (exit code " + std::to_string(rc) + ")");
        }
        return;
    }
    ProcResult r = run_process(args, Output::merged);
    if (r.code != 0) {
        remove_output();
        // show the last lines of ffmpeg's log
        std::vector<std::string> lines;
        std::istringstream is(r.output);
        for (std::string l; std::getline(is, l);) lines.push_back(l);
        std::string tail;
        for (size_t i = lines.size() > 15 ? lines.size() - 15 : 0; i < lines.size(); ++i)
            tail += lines[i] + "\n";
        throw Error("ffmpeg failed:\n" + tail);
    }
}

// True if the tool can be started. 127 is what some spawn implementations return when exec fails.
static bool can_run(const std::string& tool) {
    try {
        return run_process({tool, "-version"}, Output::merged).code != 127;
    } catch (const Error&) {
        return false;
    }
}

static void require_ffmpeg() {
    for (const char* t : {"ffmpeg", "ffprobe"}) {
        if (!can_run(t))
            throw Error(std::string("'") + t +
                        "' was not found on your PATH. Install ffmpeg first "
                        "(brew install ffmpeg / sudo apt install ffmpeg / winget install ffmpeg).");
    }
}

// ------------------------------------------------------------ time helpers

static double parse_time(const std::string& v) {
    static const std::regex re(R"(\d+(\.\d+)?(:\d{1,2}(\.\d+)?){0,2})");
    if (!std::regex_match(v, re))
        throw Error("invalid time '" + v + "' (use seconds, MM:SS or HH:MM:SS[.ms])");
    double secs = 0;
    std::istringstream is(v);
    for (std::string part; std::getline(is, part, ':');) secs = secs * 60 + std::stod(part);
    return secs;
}

static std::string fmt_time(double s) {
    int h = int(s / 3600);
    int m = int((s - h * 3600) / 60);
    double sec = s - h * 3600 - m * 60;
    std::ostringstream os;
    os << std::setfill('0') << std::setw(2) << h << ':' << std::setw(2) << m << ':'
       << std::fixed << std::setprecision(3) << std::setw(6) << sec;
    return os.str();
}

static std::string num(double v) {
    std::ostringstream os;
    os << std::fixed << std::setprecision(3) << v;
    return os.str();
}

struct Range {
    double start = 0;
    std::optional<double> end;
};

static Range parse_range(const std::string& v) {
    auto dash = v.find('-');
    if (dash == std::string::npos) throw Error("invalid range '" + v + "' (use START-END)");
    Range r;
    std::string a = v.substr(0, dash), b = v.substr(dash + 1);
    if (!a.empty()) r.start = parse_time(a);
    if (!b.empty()) r.end = parse_time(b);
    if (r.end && *r.end <= r.start) throw Error("range '" + v + "': end must be after start");
    return r;
}

// ------------------------------------------------------------ probing

struct Stream {
    std::map<std::string, std::string> f;
    std::string get(const std::string& k) const {
        auto it = f.find(k);
        return it == f.end() ? "" : it->second;
    }
};

struct MediaInfo {
    std::string path;
    std::map<std::string, std::string> format;
    std::vector<Stream> streams;

    double duration() const {
        auto it = format.find("duration");
        if (it == format.end() || it->second.empty() || it->second == "N/A") return 0;
        return std::stod(it->second);
    }
    const Stream* first(const std::string& type) const {
        for (const auto& s : streams)
            if (s.get("codec_type") == type) return &s;
        return nullptr;
    }
};

// A value from ffprobe's flat output: quotes removed, \" \\ \` \$ unescaped.
static std::string flat_value(const std::string& raw) {
    if (raw.size() < 2 || raw.front() != '"' || raw.back() != '"') return raw;
    std::string v;
    for (size_t i = 1; i + 1 < raw.size(); ++i) {
        if (raw[i] == '\\' && i + 2 < raw.size()) ++i;
        v += raw[i];
    }
    return v;
}

// Parses ffprobe "-of flat" output, e.g.  streams.stream.0.codec_name="h264".
// Stream tags come in as e.g. "tags.title".
static MediaInfo probe(const std::string& path) {
    if (!fs::is_regular_file(path)) throw Error("file not found: " + path);
    ProcResult r = run_process({"ffprobe", "-v", "error", "-of", "flat", "-show_entries",
                                "format=duration,size,format_name:stream=codec_type,codec_name,"
                                "codec_tag_string,width,height,pix_fmt,r_frame_rate,"
                                "sample_rate,channels"
                                ":stream_tags=title,language",
                                path},
                               Output::capture);
    if (r.code != 0) throw Error("could not read " + path);

    MediaInfo info;
    info.path = path;
    std::istringstream is(r.output);
    static const std::regex stream_re(R"(streams\.stream\.(\d+)\.([\w.]+)=(.*))");
    static const std::regex format_re(R"(format\.([\w.]+)=(.*))");
    std::smatch m;
    for (std::string line; std::getline(is, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (std::regex_match(line, m, stream_re)) {
            size_t idx = std::stoul(m[1]);
            if (info.streams.size() <= idx) info.streams.resize(idx + 1);
            info.streams[idx].f[m[2]] = flat_value(m[3]);
        } else if (std::regex_match(line, m, format_re)) {
            info.format[m[1]] = flat_value(m[2]);
        }
    }
    return info;
}

// Properties that must match for a lossless (stream copy) concat.
static std::vector<std::pair<std::string, std::string>> signature(const MediaInfo& i) {
    const Stream* v = i.first("video");
    const Stream* a = i.first("audio");
    std::vector<std::pair<std::string, std::string>> s;
    for (auto k : {"codec_name", "width", "height", "pix_fmt", "r_frame_rate"})
        s.emplace_back(std::string("video ") + k, v ? v->get(k) : "none");
    for (auto k : {"codec_name", "sample_rate", "channels"})
        s.emplace_back(std::string("audio ") + k, a ? a->get(k) : "none");
    return s;
}

// Returns e.g. "video pix_fmt yuv420p vs yuv444p", or "" if identical.
static std::string difference(const MediaInfo& ref, const MediaInfo& other) {
    auto r = signature(ref), o = signature(other);
    std::string d;
    for (size_t k = 0; k < r.size(); ++k)
        if (r[k].second != o[k].second)
            d += (d.empty() ? "" : ", ") + r[k].first + " " + o[k].second + " vs " + r[k].second;
    return d;
}

// ------------------------------------------------------------ shared helpers

struct EncodeOpts {
    int crf = 20;
    std::string preset = "veryfast";
};

static void add_encode_args(std::vector<std::string>& cmd, const EncodeOpts& e) {
    cmd.insert(cmd.end(), {"-c:v", "libx264", "-crf", std::to_string(e.crf), "-preset", e.preset,
                           "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "192k"});
}

static bool is_mp4_like(const std::string& p) {
    std::string ext = fs::path(p).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    return ext == ".mp4" || ext == ".mov" || ext == ".m4v";
}

// <dir>/<stem>_<tag><ext>; ext defaults to the input's extension.
static std::string default_output(const std::string& input, const std::string& tag,
                                  const std::string& ext = "") {
    fs::path p(input);
    std::string e = ext.empty() ? p.extension().string() : ext;
    return (p.parent_path() / (p.stem().string() + "_" + tag + e)).string();
}

// Refuses to write over an input (also through another path to it, e.g. ./a.mp4 for a.mp4), and
// over an existing file without -y. run_ffmpeg deletes the output on failure, so this matters.
static void check_output(const std::string& out, const std::vector<std::string>& inputs,
                         bool overwrite) {
    std::error_code ec;
    for (const auto& in : inputs)
        if (fs::equivalent(out, in, ec))
            throw Error("output " + out + " is the same file as input " + in);
    if (fs::exists(out) && !overwrite) throw Error(out + " already exists (use -y to overwrite)");
}

struct TempDir {
    fs::path path;
    TempDir() {
        std::random_device rd;
        path = fs::temp_directory_path() / ("easy-cut-" + std::to_string(rd()));
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

static void concat_copy(const std::vector<std::string>& files, const std::string& out) {
    TempDir tmp;
    fs::path list = tmp.path / "list.txt";
    {
        std::ofstream os(list);
        for (const auto& f : files) {
            std::string abs = fs::absolute(f).generic_string(), esc;
            for (char c : abs) esc += (c == '\'') ? std::string("'\\''") : std::string(1, c);
            os << "file '" << esc << "'\n";
        }
    }
    run_ffmpeg({"ffmpeg", "-hide_banner", "-y", "-f", "concat", "-safe", "0", "-i",
                list.string(), "-map", "0", "-c", "copy", out});
}

// ------------------------------------------------------------ cut

static void cut_segment(const std::string& src, const std::string& dst, const Range& r,
                        bool accurate, const EncodeOpts& e) {
    std::vector<std::string> cmd = {"ffmpeg", "-hide_banner", "-y", "-ss", num(r.start), "-i", src};
    if (r.end) cmd.insert(cmd.end(), {"-t", num(*r.end - r.start)});
    cmd.insert(cmd.end(), {"-map", "0:v?", "-map", "0:a?"});
    if (accurate) {
        add_encode_args(cmd, e);
    } else {
        cmd.insert(cmd.end(), {"-c", "copy", "-avoid_negative_ts", "make_zero"});
    }
    if (is_mp4_like(dst)) cmd.insert(cmd.end(), {"-movflags", "+faststart"});
    cmd.push_back(dst);
    run_ffmpeg(cmd);
}

struct CutArgs {
    std::string input, output;
    std::optional<double> start, end, duration;
    std::vector<Range> keep;
    bool accurate = false, overwrite = false;
    EncodeOpts enc;
};

static void cmd_cut(CutArgs a) {
    MediaInfo info = probe(a.input);
    double total = info.duration();

    std::vector<Range> ranges = a.keep;
    if (a.start || a.end || a.duration || ranges.empty()) {
        if (!ranges.empty()) throw Error("use either --start/--end or --keep, not both");
        Range r;
        r.start = a.start.value_or(0);
        r.end = a.end;
        if (a.duration) {
            if (a.end) throw Error("use either --end or --duration, not both");
            r.end = r.start + *a.duration;
        }
        if (r.end && *r.end <= r.start) throw Error("end must be after start");
        ranges.push_back(r);
    }
    for (const auto& r : ranges)
        if (total > 0 && r.start >= total)
            throw Error("start " + fmt_time(r.start) + " is past the end of the video (" +
                        fmt_time(total) + ")");

    std::string out = a.output.empty() ? default_output(a.input, "cut") : a.output;
    check_output(out, {a.input}, a.overwrite);

    std::cout << "Cutting " << a.input << " -> " << out << "  ["
              << (a.accurate ? "re-encoding (frame-accurate)"
                             : "stream copy (fast, lossless; cuts snap to keyframes)")
              << "]\n";
    auto describe = [](const Range& r) {
        std::cout << "  keep " << fmt_time(r.start) << " - "
                  << (r.end ? fmt_time(*r.end) : std::string("end")) << "\n";
    };

    if (ranges.size() == 1) {
        describe(ranges[0]);
        cut_segment(a.input, out, ranges[0], a.accurate, a.enc);
    } else {
        TempDir tmp;
        std::string ext = fs::path(out).extension().string();
        if (ext.empty()) ext = fs::path(a.input).extension().string();
        std::vector<std::string> parts;
        for (size_t i = 0; i < ranges.size(); ++i) {
            describe(ranges[i]);
            std::string part = (tmp.path / ("part" + std::to_string(i) + ext)).string();
            cut_segment(a.input, part, ranges[i], a.accurate, a.enc);
            parts.push_back(part);
        }
        concat_copy(parts, out);
    }
    std::cout << paint("Done:", Color::green, g_color_out) << " " << out << "\n";
}

// ------------------------------------------------------------ merge

static void concat_reencode(const std::vector<MediaInfo>& infos, const std::string& out,
                            const EncodeOpts& e) {
    const Stream* v0 = infos[0].first("video");
    if (!v0) throw Error(infos[0].path + " has no video stream");
    int w = std::stoi(v0->get("width")), h = std::stoi(v0->get("height"));
    w -= w % 2;
    h -= h % 2;
    std::string fps = v0->get("r_frame_rate");
    if (fps.empty() || fps == "0/0") fps = "30";
    bool any_audio = std::any_of(infos.begin(), infos.end(),
                                 [](const MediaInfo& i) { return i.first("audio") != nullptr; });

    std::vector<std::string> cmd = {"ffmpeg", "-hide_banner", "-y"};
    for (const auto& i : infos) cmd.insert(cmd.end(), {"-i", i.path});

    std::string filters, labels;
    size_t silent_idx = infos.size();
    std::string W = std::to_string(w), H = std::to_string(h);
    for (size_t i = 0; i < infos.size(); ++i) {
        std::string n = std::to_string(i);
        if (!infos[i].first("video")) throw Error(infos[i].path + " has no video stream");
        filters += "[" + n + ":v:0]scale=" + W + ":" + H +
                   ":force_original_aspect_ratio=decrease,pad=" + W + ":" + H +
                   ":(ow-iw)/2:(oh-ih)/2,setsar=1,fps=" + fps + ",format=yuv420p[v" + n + "];";
        labels += "[v" + n + "]";
        if (any_audio) {
            if (infos[i].first("audio")) {
                filters += "[" + n + ":a:0]aformat=sample_rates=48000:channel_layouts=stereo[a" +
                           n + "];";
                labels += "[a" + n + "]";
            } else {  // fill with silence so every segment has an audio track
                cmd.insert(cmd.end(), {"-f", "lavfi", "-t", num(infos[i].duration()), "-i",
                                       "anullsrc=r=48000:cl=stereo"});
                labels += "[" + std::to_string(silent_idx++) + ":a]";
            }
        }
    }
    filters += labels + "concat=n=" + std::to_string(infos.size()) +
               ":v=1:a=" + (any_audio ? "1[v][a]" : "0[v]");

    cmd.insert(cmd.end(), {"-filter_complex", filters, "-map", "[v]"});
    if (any_audio) cmd.insert(cmd.end(), {"-map", "[a]"});
    add_encode_args(cmd, e);
    if (is_mp4_like(out)) cmd.insert(cmd.end(), {"-movflags", "+faststart"});
    cmd.push_back(out);
    run_ffmpeg(cmd);
}

struct MergeArgs {
    std::vector<std::string> inputs;
    std::string output;
    bool reencode = false, overwrite = false;
    EncodeOpts enc;
};

static void cmd_merge(const MergeArgs& a) {
    if (a.inputs.size() < 2) throw Error("merge needs at least two input files");
    std::vector<MediaInfo> infos;
    for (const auto& f : a.inputs) infos.push_back(probe(f));

    std::string out = a.output.empty() ? default_output(a.inputs[0], "merged") : a.output;
    check_output(out, a.inputs, a.overwrite);

    bool compatible = true;
    for (size_t i = 1; i < infos.size(); ++i) {
        std::string d = difference(infos[0], infos[i]);
        if (!d.empty()) {
            if (!a.reencode) std::cout << "Note: " << infos[i].path << " differs (" << d << ")\n";
            compatible = false;
        }
    }
    bool reencode = a.reencode || !compatible;
    if (!compatible && !a.reencode)
        std::cout << "-> re-encoding to " << infos[0].path << "'s resolution and frame rate\n";
    std::cout << "Merging " << a.inputs.size() << " files -> " << out << "  ["
              << (reencode ? "re-encoding" : "stream copy (fast, lossless)") << "]\n";
    for (const auto& i : infos)
        std::cout << "  + " << i.path << "  (" << fmt_time(i.duration()) << ")\n";

    if (reencode) concat_reencode(infos, out, a.enc);
    else concat_copy(a.inputs, out);
    std::cout << paint("Done:", Color::green, g_color_out) << " " << out << "\n";
}

// ------------------------------------------------------------ remove audio / extract audio
//
// Both commands only rewrite the container: the kept streams are stream-copied, bit for bit.

static void cmd_rma(const std::string& input, const std::string& output, bool overwrite) {
    MediaInfo info = probe(input);
    if (!info.first("video")) throw Error(input + " has no video stream");
    if (!info.first("audio")) throw Error(input + " has no audio stream (nothing to remove)");

    std::string out = output.empty() ? default_output(input, "noaudio") : output;
    check_output(out, {input}, overwrite);

    std::cout << "Removing audio " << input << " -> " << out << "  [stream copy (lossless)]\n";
    // keep every stream (video, subtitles, ...) except audio
    std::vector<std::string> cmd = {"ffmpeg", "-hide_banner", "-y", "-i", input,
                                    "-map", "0", "-map", "-0:a", "-c", "copy"};
    // ffmpeg can't write streams whose codec it doesn't know (e.g. the "mett" timed-metadata
    // track of action cams and phones), so drop those
    for (size_t k = 0; k < info.streams.size(); ++k) {
        const Stream& s = info.streams[k];
        std::string codec = s.get("codec_name");
        if (s.get("codec_type") == "audio" || (!codec.empty() && codec != "unknown")) continue;
        std::string tag = s.get("codec_tag_string");
        warn("dropping stream " + std::to_string(k) + " (" + s.get("codec_type") +
             (tag.empty() ? "" : ", " + tag) + "): ffmpeg can't copy this codec");
        cmd.insert(cmd.end(), {"-map", "-0:" + std::to_string(k)});
    }
    if (is_mp4_like(out)) cmd.insert(cmd.end(), {"-movflags", "+faststart"});
    cmd.push_back(out);
    run_ffmpeg(cmd);
    std::cout << paint("Done:", Color::green, g_color_out) << " " << out << "\n";
}

// The natural file extension for an audio codec, so stream copy works without a re-encode.
static std::string audio_ext(const std::string& codec) {
    static const std::map<std::string, std::string> ext = {
        {"aac", ".m4a"},   {"alac", ".m4a"}, {"mp3", ".mp3"},  {"opus", ".opus"},
        {"vorbis", ".ogg"}, {"flac", ".flac"}, {"ac3", ".ac3"}, {"eac3", ".eac3"},
    };
    if (codec.rfind("pcm_", 0) == 0) return ".wav";
    auto it = ext.find(codec);
    return it == ext.end() ? ".mka" : it->second;  // Matroska takes almost any codec
}

// Makes a tag value usable in a file name: letters, digits, '-', '_' and UTF-8 bytes are kept,
// every other run of characters becomes one '.'; trimmed, at most 40 bytes.
static std::string file_label(const std::string& s) {
    std::string out;
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c >= 0x80) out += static_cast<char>(c);
        else if (!out.empty() && out.back() != '.') out += '.';
    }
    if (out.size() > 40) {
        size_t n = 40;
        while (n > 0 && (static_cast<unsigned char>(out[n]) & 0xC0) == 0x80) --n;  // UTF-8
        out.resize(n);
    }
    while (!out.empty() && out.back() == '.') out.pop_back();
    return out;
}

// The default-name tag for audio track n (1-based) of count: audio[N][-TITLE][-LANGUAGE].
static std::string audio_tag(const Stream& s, int n, int count) {
    std::string tag = "audio";
    if (count > 1) tag += std::to_string(n);
    std::string title = file_label(s.get("tags.title"));
    std::string lang = s.get("tags.language") == "und" ? "" : file_label(s.get("tags.language"));
    if (!title.empty()) tag += "-" + title;
    if (!lang.empty()) tag += "-" + lang;
    return tag;
}

static void cmd_extract_audio(const std::string& input, const std::string& output,
                              bool overwrite, std::optional<int> track) {
    MediaInfo info = probe(input);
    std::vector<const Stream*> audio;
    for (const auto& s : info.streams)
        if (s.get("codec_type") == "audio") audio.push_back(&s);
    if (audio.empty()) throw Error(input + " has no audio stream");

    int n = track.value_or(1);
    int count = static_cast<int>(audio.size());
    if (n > count)
        throw Error(input + " has only " + std::to_string(count) + " audio track" +
                    (count == 1 ? "" : "s"));
    if (count > 1 && !track)
        warn(input + " has " + std::to_string(count) +
             " audio tracks, using track 1 (pick another with --track N)");

    std::string codec = audio[n - 1]->get("codec_name");
    std::string ext = audio_ext(codec);
    std::string out =
        output.empty() ? default_output(input, audio_tag(*audio[n - 1], n, count), ext) : output;
    check_output(out, {input}, overwrite);

    std::cout << "Extracting audio " << input << " -> " << out << "  [stream copy (lossless), "
              << codec << (count > 1 ? ", track " + std::to_string(n) : "") << "]\n";
    std::vector<std::string> cmd = {"ffmpeg", "-hide_banner", "-y", "-i", input,
                                    "-map", "0:a:" + std::to_string(n - 1),
                                    "-vn", "-sn", "-dn", "-c", "copy"};
    if (is_mp4_like(out) || fs::path(out).extension() == ".m4a")
        cmd.insert(cmd.end(), {"-movflags", "+faststart"});
    cmd.push_back(out);
    try {
        run_ffmpeg(cmd);
    } catch (const Error& e) {
        std::string msg = e.what();
        if (fs::path(out).extension().string() != ext)
            msg += std::string(msg.back() == '\n' ? "" : " ") + "(the audio is " + codec +
                   "; try -o name" + ext + ")";
        throw Error(msg);
    }
    std::cout << paint("Done:", Color::green, g_color_out) << " " << out << "\n";
}

// ------------------------------------------------------------ info

static void cmd_info(const std::vector<std::string>& inputs) {
    for (const auto& p : inputs) {
        MediaInfo i = probe(p);
        int audio_no = 0;
        double mb = 0;
        try { mb = std::stod(i.format["size"]) / 1048576.0; } catch (...) {}
        std::cout << p << "\n"
                  << "  duration : " << fmt_time(i.duration()) << "\n"
                  << "  size     : " << std::fixed << std::setprecision(1) << mb
                  << " MB   container: " << i.format["format_name"] << "\n";
        for (const auto& s : i.streams) {
            std::string t = s.get("codec_type");
            if (t == "video")
                std::cout << "  video    : " << s.get("codec_name") << " " << s.get("width") << "x"
                          << s.get("height") << " @ " << s.get("r_frame_rate") << " fps  "
                          << s.get("pix_fmt") << "\n";
            else if (t == "audio") {
                std::string lang = s.get("tags.language"), title = s.get("tags.title");
                std::cout << "  " << std::left << std::setw(9)
                          << "audio " + std::to_string(++audio_no) << ": " << s.get("codec_name")
                          << " " << s.get("sample_rate") << " Hz " << s.get("channels") << " ch"
                          << (lang.empty() || lang == "und" ? "" : "  [" + lang + "]")
                          << (title.empty() ? "" : "  \"" + title + "\"") << "\n";
            }
            else if (!t.empty()) {
                // an unknown codec says nothing, so show its tag (e.g. "unknown (mett)")
                std::string codec = s.get("codec_name"), tag = s.get("codec_tag_string");
                bool unknown = codec.empty() || codec == "unknown";
                std::cout << "  " << std::left << std::setw(9) << t << ": " << codec
                          << (unknown && !tag.empty() ? " (" + tag + ")" : "") << "\n";
            }
        }
    }
}

// ------------------------------------------------------------ CLI

static void usage(std::ostream& os) {
    os << "easy-cut " << VERSION << " - cut and merge video files with ffmpeg\n\n"
          "Usage:\n"
          "  easy-cut cut   INPUT [-s START] [-e END | -d DURATION] [-o OUT] [options]\n"
          "  easy-cut cut   INPUT -k START-END [-k START-END ...] [-o OUT] [options]\n"
          "  easy-cut merge INPUT1 INPUT2 [...] [-o OUT] [-r] [options]\n"
          "  easy-cut info  INPUT [...]\n"
          "  easy-cut rma   INPUT [-o OUT]\n"
          "  easy-cut extract-audio INPUT [--track N] [-o OUT]     (short: xaud)\n\n"
          "cut options:\n"
          "  -s, --start TIME      start time (default: beginning)\n"
          "  -e, --end TIME        end time (default: end of file)\n"
          "  -d, --duration TIME   length instead of --end\n"
          "  -k, --keep A-B        keep a range; repeat to keep several, joined in order\n"
          "  -a, --accurate        re-encode for frame-exact cuts (slower)\n\n"
          "merge options:\n"
          "  -r, --reencode        always re-encode (automatic when inputs don't match)\n"
          "  When re-encoding, the output takes the first file's resolution and frame rate\n"
          "  (H.264/AAC, 48 kHz stereo); put the file whose format you want first.\n\n"
          "rma / extract-audio:\n"
          "  rma removes the audio and keeps the video; extract-audio keeps one audio track.\n"
          "  Lossless: the kept streams are copied unchanged, only the container is rewritten.\n"
          "  extract-audio picks the file type from the audio codec (aac -> .m4a, mp3 -> .mp3, ...).\n"
          "      --track N         audio track to extract, 1 = first (default 1)\n\n"
          "common options:\n"
          "  -o, --output FILE     output file (default: <input>_cut / <first>_merged /\n"
          "                        <input>_noaudio / <input>_audio[N][-TITLE][-LANG].<ext>)\n"
          "  -y, --yes             overwrite output if it exists\n"
          "      --crf N           quality when re-encoding, lower = better (default 20)\n"
          "      --preset NAME     x264 preset when re-encoding (default veryfast)\n"
          "  -v, --verbose         show ffmpeg commands and output\n"
          "      --no-color        no coloured output (also: NO_COLOR env var)\n"
          "  -h, --help           show this help\n"
          "      --version         show version\n\n"
          "Times: seconds (90), MM:SS (1:30) or HH:MM:SS.ms (00:01:30.5).\n"
          "A range may leave out either side: '-k 5:00-' keeps from 5:00 to the end.\n";
}

int main(int argc, char** argv) {
    std::vector<std::string> args(argv + 1, argv + argc);
    // Before parsing, so errors thrown while parsing already respect --no-color.
    init_color(std::find(args.begin(), args.end(), "--no-color") != args.end());
    try {
        if (args.empty()) {
            usage(std::cerr);
            return 2;
        }
        if (args[0] == "-h" || args[0] == "--help" || args[0] == "help") {
            usage(std::cout);
            return 0;
        }
        if (args[0] == "--version") {
            std::cout << "easy-cut " << VERSION << "\n";
            return 0;
        }

        std::string command = args[0];
        if (command == "xaud") command = "extract-audio";  // short alias
        if (command != "cut" && command != "merge" && command != "info" && command != "rma" &&
            command != "extract-audio")
            throw Error("unknown command '" + command +
                        "' (try: cut, merge, info, rma, extract-audio)");

        CutArgs cut;
        MergeArgs merge;
        std::optional<int> track;
        std::vector<std::string> positional;
        EncodeOpts enc;
        std::string output;
        bool overwrite = false;

        for (size_t i = 1; i < args.size(); ++i) {
            const std::string& a = args[i];
            auto value = [&]() -> std::string {
                if (i + 1 >= args.size()) throw Error("option " + a + " needs a value");
                return args[++i];
            };
            if (a == "-h" || a == "--help") { usage(std::cout); return 0; }
            else if (a == "-v" || a == "--verbose") g_verbose = true;
            else if (a == "-o" || a == "--output") output = value();
            else if (a == "-y" || a == "--yes") overwrite = true;
            else if (a == "--no-color") {}  // handled by init_color() before parsing
            else if (a == "--crf") {
                std::string v = value();
                if (!std::regex_match(v, std::regex(R"(\d+)"))) throw Error("--crf needs a number");
                enc.crf = std::stoi(v);
            }
            else if (a == "--preset") enc.preset = value();
            else if (command == "cut" && (a == "-s" || a == "--start")) cut.start = parse_time(value());
            else if (command == "cut" && (a == "-e" || a == "--end")) cut.end = parse_time(value());
            else if (command == "cut" && (a == "-d" || a == "--duration")) cut.duration = parse_time(value());
            else if (command == "cut" && (a == "-k" || a == "--keep")) cut.keep.push_back(parse_range(value()));
            else if (command == "cut" && (a == "-a" || a == "--accurate")) cut.accurate = true;
            else if (command == "merge" && (a == "-r" || a == "--reencode")) merge.reencode = true;
            else if (command == "extract-audio" && a == "--track") {
                std::string v = value();
                if (!std::regex_match(v, std::regex(R"(\d+)")) || std::stoi(v) < 1)
                    throw Error("--track needs a number from 1 up");
                track = std::stoi(v);
            }
            else if (a.size() > 1 && a[0] == '-' && a != "-") throw Error("unknown option '" + a + "' for " + command);
            else positional.push_back(a);
        }

        require_ffmpeg();

        if (command == "cut") {
            if (positional.size() != 1) throw Error("cut needs exactly one input file");
            cut.input = positional[0];
            cut.output = output;
            cut.overwrite = overwrite;
            cut.enc = enc;
            cmd_cut(cut);
        } else if (command == "merge") {
            merge.inputs = positional;
            merge.output = output;
            merge.overwrite = overwrite;
            merge.enc = enc;
            cmd_merge(merge);
        } else if (command == "rma" || command == "extract-audio") {
            if (positional.size() != 1) throw Error(command + " needs exactly one input file");
            if (command == "rma") cmd_rma(positional[0], output, overwrite);
            else cmd_extract_audio(positional[0], output, overwrite, track);
        } else {
            if (positional.empty()) throw Error("info needs at least one file");
            cmd_info(positional);
        }
    } catch (const std::exception& e) {
        std::cerr << paint("easy-cut: error:", Color::red, g_color_err) << " " << e.what() << "\n";
        return 1;
    }
    return 0;
}
