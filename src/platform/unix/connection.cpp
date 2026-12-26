#include "../connection.h"
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace {

bool SameUser(int connection) {
#ifdef __APPLE__
    uid_t user;
    gid_t group;
    return !getpeereid(connection, &user, &group) && user == geteuid();
#else
    ucred peer;
    socklen_t size = sizeof peer;
    return !getsockopt(connection, SOL_SOCKET, SO_PEERCRED, &peer, &size) && peer.uid == geteuid();
#endif
}

void Prepare(int fd) {
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
#ifdef SO_NOSIGPIPE
    int on = 1;
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
}

long Outcome(ssize_t done, bool zeroIsEnd) {
    if (done > 0) return done;
    if (done < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) return 0;
    return done == 0 && !zeroIsEnd ? 0 : -1;
}

} // namespace

namespace platform {

int Listen(const std::string &address, std::string &error) {
    sockaddr_un name = {};
    name.sun_family = AF_UNIX;
    if (address.size() >= sizeof name.sun_path) return error = address + " is too long", kNone;
    memcpy(name.sun_path, address.c_str(), address.size());

    // Only one game runs at a time, so a socket that is there was left behind by a crash.
    struct stat st;
    if (!lstat(address.c_str(), &st) && S_ISSOCK(st.st_mode)) unlink(address.c_str());

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return error = strerror(errno), kNone;
    Prepare(fd);
    if (bind(fd, reinterpret_cast<sockaddr *>(&name), sizeof name) || chmod(address.c_str(), 0600) || listen(fd, 4)) {
        error = address + ": " + strerror(errno);
        close(fd);
        return kNone;
    }
    return fd;
}

int Accept(int listener) {
    int fd = accept(listener, nullptr, nullptr);
    if (fd < 0) return kNone;
    if (!SameUser(fd)) return close(fd), kNone;
    Prepare(fd);
    return fd;
}

long Receive(int connection, char *data, size_t size) { return Outcome(recv(connection, data, size, 0), true); }

long Send(int connection, const char *data, size_t size) {
#ifdef MSG_NOSIGNAL
    return Outcome(send(connection, data, size, MSG_NOSIGNAL), false);
#else
    return Outcome(send(connection, data, size, 0), false);
#endif
}

void Close(int connection) { close(connection); }

void StopListening(int listener, const std::string &address) {
    close(listener);
    unlink(address.c_str());
}

} // namespace platform
