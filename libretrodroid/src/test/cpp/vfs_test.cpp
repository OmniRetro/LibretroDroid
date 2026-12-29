#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <string>
#include <unistd.h>
#include <vector>

#include "../../main/cpp/vfs/vfs.h"

using libretrodroid::VFS;
using libretrodroid::VFSFile;

static int closesOfClosedDescriptor = 0;

// The linker sends every close() of the code under test here (see run.sh).
extern "C" int __real_close(int fd);
extern "C" int __wrap_close(int fd) {
    int result = __real_close(fd);
    if (result != 0 && errno == EBADF) {
        closesOfClosedDescriptor++;
    }
    return result;
}

static int failures = 0;

static void check(bool condition, const char* behaviour) {
    printf("%s: %s\n", condition ? "ok" : "FAILED", behaviour);
    if (!condition) {
        failures++;
    }
}

static const char* const GAME_PATH = "/disc/game.gdi";
static const std::string GAME_CONTENT = "track01.bin";

static int openGameDescriptor() {
    char path[] = "/tmp/vfs_test_XXXXXX";
    int fd = mkstemp(path);
    unlink(path);
    if (write(fd, GAME_CONTENT.data(), GAME_CONTENT.size()) != (ssize_t) GAME_CONTENT.size()) {
        perror("write");
        exit(2);
    }
    return fd;
}

static std::string readGame(retro_vfs_file_handle* file) {
    char buffer[64] = {};
    int64_t count = VFS::read(file, buffer, sizeof(buffer));
    if (count <= 0) {
        return "";
    }
    return std::string(buffer, count);
}

int main() {
    int gameDescriptor = openGameDescriptor();
    std::vector<VFSFile> files;
    files.emplace_back(GAME_PATH, gameDescriptor);
    VFS::getInstance().initialize(std::move(files));

    int firstFree = dup(gameDescriptor);
    __real_close(firstFree);

    retro_vfs_file_handle* file = VFS::open(GAME_PATH, RETRO_VFS_FILE_ACCESS_READ, 0);
    check(file != nullptr && readGame(file) == GAME_CONTENT, "reads a virtual file");
    check(VFS::close(file) == 0, "closes a virtual file");
    check(closesOfClosedDescriptor == 0, "closes the descriptor of a virtual file only once");

    int nextFree = dup(gameDescriptor);
    __real_close(nextFree);
    check(nextFree == firstFree, "leaves no descriptor open after a close");

    file = VFS::open(GAME_PATH, RETRO_VFS_FILE_ACCESS_READ, 0);
    check(file != nullptr && readGame(file) == GAME_CONTENT, "reads a virtual file again after a close");
    VFS::close(file);

    check(VFS::open("/disc/missing.bin", RETRO_VFS_FILE_ACCESS_READ, 0) == nullptr, "does not open a missing file");

    VFS::getInstance().deinitialize();
    check(fcntl(gameDescriptor, F_GETFD) == -1, "closes the descriptor of the game at the end");
    check(closesOfClosedDescriptor == 0, "never closes a descriptor twice");

    return failures == 0 ? 0 : 1;
}
