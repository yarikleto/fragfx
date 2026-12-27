#include "../src/core/note.h"
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>

static bool g_ok = true;
static void Check(const char *name, bool ok) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    g_ok &= ok;
}

static std::string OnlyFile(const std::string &folder) {
    std::string found;
    int count = 0;
    DIR *d = opendir(folder.c_str());
    while (dirent *e = readdir(d))
        if (e->d_name[0] != '.') found = folder + "/" + e->d_name, count++;
    closedir(d);
    return count == 1 ? found : "";
}

static bool CanLock(const std::string &path) {
    int fd = open(path.c_str(), O_RDWR);
    bool ok = fd >= 0 && !flock(fd, LOCK_EX | LOCK_NB);
    close(fd);
    return ok;
}

static note::Files Files(const std::string &video, bool keep) {
    return {{{keep ? video : "", video + ".part-video", video + ".part"}}, {video + ".part-log", video + ".wav", video + ".part-sound"}};
}

// Behaves like a game that records, until it is killed.
static int Hold(const char *video) {
    note::Write(Files(video, true));
    puts("holding");
    fflush(stdout);
    for (;;) pause();
}

int main(int argc, char **argv) {
    if (argc == 3 && !strcmp(argv[1], "hold")) return Hold(argv[2]);

    char folder[] = "/tmp/note_test_XXXXXX";
    if (!mkdtemp(folder)) return 1;
    note::Write(Files("/v/a.mp4", true));
    Check("without a folder nothing is written", OnlyFile(folder).empty());
    setenv("AFX_RECORDINGS", folder, 1);

    int ready[2];
    if (pipe(ready)) return 1;
    pid_t game = fork();
    if (!game) {
        note::Write(Files("/v/my clip.mp4", true));
        if (write(ready[1], "x", 1) != 1) _exit(1);
        for (;;) pause();
    }
    char c;
    if (read(ready[0], &c, 1) != 1) return 1;
    const std::string path = OnlyFile(folder);
    std::ifstream in(path);
    const std::string text((std::istreambuf_iterator<char>(in)), {});
    Check("lists every file", text == "video /v/my clip.mp4\npicture /v/my clip.mp4.part-video\nmuxed /v/my clip.mp4.part\n"
                                      "other /v/my clip.mp4.part-log\nother /v/my clip.mp4.wav\nother /v/my clip.mp4.part-sound\n");
    Check("name says that it is complete", path.find("/recording-") != std::string::npos);
    Check("locked while the game lives", !path.empty() && !CanLock(path));
    kill(game, SIGKILL);
    waitpid(game, nullptr, 0);
    Check("not locked after a crash", CanLock(path));
    unlink(path.c_str());

    note::Files layers = Files("/v/a.mp4", true);
    layers.pictures.push_back({"/v/a far", "/v/a far.part-video", "/v/a far.part"});
    note::Write(layers);
    std::ifstream second(OnlyFile(folder));
    const std::string all((std::istreambuf_iterator<char>(second)), {});
    Check("lists the layers after the video", all.find("muxed /v/a.mp4.part\nvideo /v/a far\npicture /v/a far.part-video\nmuxed /v/a far.part\nother ") != std::string::npos);

    note::Write(Files("/v/clip.mp4", false));
    std::ifstream job(OnlyFile(folder));
    std::string first;
    std::getline(job, first);
    Check("does not ask to keep a clip of a job", first == "picture /v/clip.mp4.part-video");
    note::Remove();
    Check("gone after the recording", OnlyFile(folder).empty() && !rmdir(folder));
    return g_ok ? 0 : 1;
}
