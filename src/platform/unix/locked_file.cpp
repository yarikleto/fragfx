#include "../locked_file.h"
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

namespace platform {

bool Create(LockedFile &file, const std::string &folder, const std::string &name, const std::string &text) {
    std::string unfinished = folder + "/new-" + name + "XXXXXX";
    const int fd = mkstemp(unfinished.data());
    if (fd < 0) return false;
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    const std::string path = folder + "/" + unfinished.substr(folder.size() + 5);
    // flock, because crates/fragfx-core tests the lock with File::try_lock, which does not see locks of fcntl.
    if (flock(fd, LOCK_EX | LOCK_NB) || write(fd, text.data(), text.size()) != ssize_t(text.size()) ||
        rename(unfinished.c_str(), path.c_str())) {
        unlink(unfinished.c_str());
        close(fd);
        return false;
    }
    file.fd = fd;
    file.path = path;
    return true;
}

void Remove(LockedFile &file) {
    if (file.fd < 0) return;
    unlink(file.path.c_str());
    close(file.fd);
    file = LockedFile();
}

} // namespace platform
