#include "encoder.h"
#include "soundtrack.h"
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <spawn.h>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

namespace encoder {
namespace {

// The game's library path must not leak into ffmpeg: it would load the game's old libraries.
std::vector<char *> CleanEnvironment() {
    std::vector<char *> env;
    for (char **e = environ; *e; e++)
        if (strncmp(*e, "DYLD_", 5) && strncmp(*e, "LD_", 3)) env.push_back(*e);
    env.push_back(nullptr);
    return env;
}

bool Spawn(const std::vector<std::string> &args, int stdinFd, const std::string &log, pid_t &pid, std::string &error) {
    std::vector<char *> argv;
    for (auto &a : args) argv.push_back(const_cast<char *>(a.c_str()));
    argv.push_back(nullptr);
    auto env = CleanEnvironment();

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    if (stdinFd >= 0) posix_spawn_file_actions_adddup2(&actions, stdinFd, 0);
    else posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&actions, 1, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&actions, 2, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);

    posix_spawnattr_t attr;
    posix_spawnattr_init(&attr);
    sigset_t defaults, none;
    sigemptyset(&defaults);
    sigaddset(&defaults, SIGPIPE);
    sigemptyset(&none);
    posix_spawnattr_setsigdefault(&attr, &defaults);
    posix_spawnattr_setsigmask(&attr, &none);
    short flags = POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETSIGMASK;
    // ffmpeg must not inherit the game's files. One of them is the lock that allows only one running game: after
    // a crash, ffmpeg would keep it a little longer and stop the next game from starting.
#ifdef POSIX_SPAWN_CLOEXEC_DEFAULT
    flags |= POSIX_SPAWN_CLOEXEC_DEFAULT;
#else
#error "Close inherited files on this platform, for example with posix_spawn_file_actions_addclosefrom_np"
#endif
    posix_spawnattr_setflags(&attr, flags);

    int rc = posix_spawn(&pid, args[0].c_str(), &actions, &attr, argv.data(), env.data());
    posix_spawnattr_destroy(&attr);
    posix_spawn_file_actions_destroy(&actions);
    if (rc) error = "cannot start " + args[0] + ": " + strerror(rc);
    return rc == 0;
}

bool Wait(pid_t pid, const std::string &log, std::string &error) {
    int status = 0;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR) {
            error = std::string("waiting for ffmpeg failed: ") + strerror(errno);
            return false;
        }
    if (WIFEXITED(status) && WEXITSTATUS(status) == 0) return true;
    std::ifstream in(log);
    std::string line, last;
    while (std::getline(in, line))
        if (!line.empty()) last = line;
    constexpr int kFullDisk = 256 - ENOSPC;
    if (last.empty() && WIFEXITED(status) && WEXITSTATUS(status) == kFullDisk) last = strerror(ENOSPC); // it had no space for its log either
    std::ostringstream os;
    os << "ffmpeg failed (" << (WIFSIGNALED(status) ? "signal " : "exit code ")
       << (WIFSIGNALED(status) ? WTERMSIG(status) : WEXITSTATUS(status)) << ")";
    if (!last.empty()) os << ": " << last;
    error = os.str();
    return false;
}

// ffmpeg would change the shades of gray by up to 3 steps if it had to work out their range.
constexpr const char *kToVideo = "out_color_matrix=bt709:out_range=tv", *kAsItIs = "in_range=pc:out_range=pc";
struct Form {
    const char *input, *output, *profile, *scaling, *padding;
};
const Form &FormOf(Preset preset) {
    static const Form kForms[] = {{"bgra", "yuv420p", "", kToVideo, ""},
                                  {"bgra", "yuv422p10le", "3", kToVideo, ""},
                                  {"rgba64le", "yuva444p10le", "4", kToVideo, ":color=black@0"},
                                  {"gray10le", "yuv444p10le", "4", kAsItIs, ""},
                                  {"grayf32le", "", "", "", ""}};
    return kForms[int(preset)];
}

// ffmpeg counts the pictures at a percent sign.
std::string Escaped(const std::string &path) {
    std::string escaped;
    for (char c : path) escaped += c == '%' ? "%%" : std::string(1, c);
    return escaped;
}

} // namespace

std::string Ffmpeg() {
    const char *path = getenv("AFX_FFMPEG");
    return path && access(path, X_OK) == 0 ? path : "";
}

bool VideoPipe::Open(const std::string &ffmpeg, const std::string &out, const std::string &logPath, int width,
                     int height, int fps, Preset preset, const Quality &quality, std::string &error) {
    int fds[2];
    if (pipe(fds)) {
        error = std::string("pipe: ") + strerror(errno);
        return false;
    }
    fcntl(fds[0], F_SETFD, FD_CLOEXEC);
    fcntl(fds[1], F_SETFD, FD_CLOEXEC);
    signal(SIGPIPE, SIG_IGN); // a dead encoder is reported by write() instead of killing the game

    const Form &form = FormOf(preset);
    std::vector<std::string> args = {
        ffmpeg, "-hide_banner", "-loglevel", "error", "-nostats", "-n",
        "-f", "rawvideo", "-pixel_format", form.input,
        "-video_size", std::to_string(width) + "x" + std::to_string(height),
        "-framerate", std::to_string(fps), "-i", "pipe:0", "-vf"};
    if (preset == Preset::Exr) {
        args.insert(args.end(), {"vflip", "-c:v", "exr", "-format", "float", "-compression", "zip16", "-f", "image2", Escaped(out) + "/%06d.exr"});
    } else {
        args.push_back("vflip,pad=ceil(iw/2)*2:ceil(ih/2)*2" + std::string(form.padding) + ",scale=" + form.scaling +
                       ",format=" + form.output + ",setparams=range=tv:color_primaries=bt709:color_trc=bt709:colorspace=bt709");
        if (preset == Preset::H264)
            args.insert(args.end(), {"-c:v", "libx264", "-preset", quality.speed, "-crf", std::to_string(quality.crf)});
        else
            args.insert(args.end(), {"-c:v", "prores_ks", "-profile:v", form.profile, "-vendor", "apl0"});
        args.insert(args.end(), {"-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709",
                                 "-color_range", "tv", "-f", "mov", out});
    }

    log_ = logPath;
    bool ok = Spawn(args, fds[0], logPath, pid_, error);
    close(fds[0]);
    if (!ok) {
        close(fds[1]);
        return false;
    }
    fd_ = fds[1];
    return true;
}

bool VideoPipe::Write(const void *data, size_t size, std::string &error) {
    auto *p = static_cast<const char *>(data);
    while (size) {
        ssize_t n = write(fd_, p, size);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) {
            std::string why = strerror(errno);
            if (Close(error)) error = "ffmpeg stopped early: " + why;
            return false;
        }
        p += n;
        size -= n;
    }
    return true;
}

bool VideoPipe::Close(std::string &error) {
    if (fd_ < 0) return true;
    close(fd_);
    fd_ = -1;
    return Wait(pid_, log_, error);
}

bool Mux(const std::string &ffmpeg, const std::string &video, const std::string &wav, const std::string &out,
         const std::string &logPath, double seconds, int slow, Preset preset, std::string &error) {
    std::vector<std::string> args = {ffmpeg, "-hide_banner", "-loglevel", "error", "-nostats", "-n", "-i", video};
    if (!wav.empty()) args.insert(args.end(), {"-f", "wav", "-i", wav, "-map", "0:v", "-map", "1:a"});
    if (!wav.empty() && slow > 1) { // like a tape that runs slower
        const std::string rate = std::to_string(soundtrack::kSampleRate);
        args.insert(args.end(), {"-af", "asetrate=" + rate + "/" + std::to_string(slow) + ",aresample=" + rate});
    }
    args.insert(args.end(), {"-c:v", "copy", "-t", std::to_string(seconds)});
    if (preset == Preset::H264) args.insert(args.end(), {"-c:a", "aac", "-b:a", "320k", "-movflags", "+faststart", "-f", "mp4"});
    else args.insert(args.end(), {"-c:a", "pcm_s16le", "-f", "mov"});
    args.push_back(out);
    pid_t pid;
    return Spawn(args, -1, logPath, pid, error) && Wait(pid, logPath, error);
}

} // namespace encoder
