#include "encoder.h"
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <spawn.h>
#include <sstream>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

namespace encoder {
namespace {

using ffmpeg::Arguments;
using formats::Format;
using formats::Source;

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

std::string FirstProblem(const std::string &log) {
    std::ifstream in(log);
    std::string line;
    while (std::getline(in, line) && line.empty()) {}
    while (!line.empty() && line[0] == '[' && line.find("] ") != std::string::npos) line.erase(0, line.find("] ") + 2);
    return line;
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
    if (last.empty() && WIFEXITED(status) && WEXITSTATUS(status) == kFullDisk) last = strerror(ENOSPC);
    std::ostringstream os;
    os << "ffmpeg failed (" << (WIFSIGNALED(status) ? "signal " : "exit code ")
       << (WIFSIGNALED(status) ? WTERMSIG(status) : WEXITSTATUS(status)) << ")";
    if (!last.empty()) os << ": " << last;
    error = os.str();
    return false;
}

}

std::string Ffmpeg() {
    const char *path = getenv("AFX_FFMPEG");
    return path && access(path, X_OK) == 0 ? path : "";
}

bool VideoPipe::Open(const std::string &ffmpeg, const std::string &out, const std::string &logPath, const Shape &shape,
                     const Format &format, Source source, std::string &error) {
    int fds[2];
    if (pipe(fds)) {
        error = std::string("pipe: ") + strerror(errno);
        return false;
    }
    fcntl(fds[0], F_SETFD, FD_CLOEXEC);
    fcntl(fds[1], F_SETFD, FD_CLOEXEC);
    signal(SIGPIPE, SIG_IGN);

    const Arguments args = ::ffmpeg::ForVideo(ffmpeg, out, shape, format, source);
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

bool SaveSound(const std::string &ffmpeg, const std::string &wav, const std::string &out, const std::string &logPath, double seconds, int slow, std::string &error) {
    pid_t pid;
    return Spawn(::ffmpeg::ForSound(ffmpeg, wav, out, seconds, slow), -1, logPath, pid, error) && Wait(pid, logPath, error);
}

bool Mux(const std::string &ffmpeg, const std::string &video, const std::string &wav, const std::string &out,
         const std::string &logPath, double seconds, int slow, const Format &format, std::string &error) {
    pid_t pid;
    return Spawn(::ffmpeg::ForCompleting(ffmpeg, video, wav, out, seconds, slow, format), -1, logPath, pid, error) && Wait(pid, logPath, error);
}

bool Try(const std::string &ffmpeg, const std::string &out, const std::string &muxed, const std::string &logPath, const Shape &shape,
         const Format &format, Source source, std::string &error) {
    constexpr int kPictures = 2;
    constexpr double kLongEnough = 1;
    const size_t bytes = ::ffmpeg::BytesPerPixel(source);
    const std::vector<char> black(size_t(shape.width) * size_t(shape.height) * bytes);
    if (formats::IsPictures(format) && mkdir(out.c_str(), 0755) && errno != EEXIST) return error = "cannot create the folder " + out + ": " + strerror(errno), false;
    VideoPipe pipe;
    bool ok = pipe.Open(ffmpeg, out, logPath, shape, format, source, error);
    for (int i = 0; ok && i < kPictures; i++) ok = pipe.Write(black.data(), black.size(), error);
    std::string ignored;
    ok = pipe.Close(ok ? error : ignored) && ok;
    if (ok && !formats::IsPictures(format)) ok = Mux(ffmpeg, out, ::ffmpeg::kSilence, muxed, logPath, kLongEnough, 1, format, error);
    if (const std::string first = FirstProblem(logPath); !ok && !first.empty()) error = first;
    return ok;
}

std::string PictureName(const Format &format, unsigned long long number) {
    char name[32];
    snprintf(name, sizeof name, "%06llu.", number);
    return name + format.ending;
}

void RemovePictures(const std::string &folder, const Format &format, unsigned long long first) {
    while (!unlink((folder + "/" + PictureName(format, first)).c_str())) first++;
}

}
