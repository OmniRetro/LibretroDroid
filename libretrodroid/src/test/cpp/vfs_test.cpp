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

    // The game is "track01.bin": the part "ck0" starts at 3 and is 3 bytes long.
    const char* PART_PATH = "/disc/game.cxi";
    int partDescriptor = dup(gameDescriptor);
    std::vector<VFSFile> partFiles;
    partFiles.emplace_back(PART_PATH, partDescriptor, 3, 3);
    partFiles.emplace_back("/disc/tail.bin", dup(gameDescriptor), 7, VFSFile::NO_LENGTH);
    partFiles.emplace_back("/disc/past.bin", dup(gameDescriptor), 50, 4);
    partFiles.emplace_back("/disc/long.bin", dup(gameDescriptor), 8, 100);
    partFiles.emplace_back(GAME_PATH, dup(gameDescriptor));
    VFS::getInstance().initialize(std::move(partFiles));

    auto open = [](const char* path) { return VFS::open(path, RETRO_VFS_FILE_ACCESS_READ, 0); };
    char buffer[64] = {};

    file = open(PART_PATH);
    check(readGame(file) == "ck0", "reads a part from its start to its end");
    check(VFS::size(file) == 3, "gives the length of a part as its size");
    check(VFS::tell(file) == 3, "tells the position from the start of a part");
    check(VFS::read(file, buffer, sizeof(buffer)) == 0, "reads nothing at the end of a part");
    check(VFS::seek(file, 1, SEEK_SET) == 0 && VFS::tell(file) == 1 && readGame(file) == "k0", "seeks from the start of a part");
    check(VFS::seek(file, 1, SEEK_SET) == 0 && VFS::seek(file, 1, SEEK_CUR) == 0 && readGame(file) == "0", "seeks from the position in a part");
    check(VFS::seek(file, -2, SEEK_END) == 0 && readGame(file) == "k0", "seeks from the end of a part");
    check(VFS::seek(file, -1, SEEK_SET) == -1 && VFS::seek(file, -4, SEEK_END) == -1, "refuses a seek before the start of a part");
    VFS::seek(file, 0, SEEK_SET);
    check(VFS::read(file, buffer, 2) == 2 && std::string(buffer, 2) == "ck", "reads less than a part");
    check(VFS::read(file, buffer, 5) == 1 && buffer[0] == '0', "stops a read at the end of a part");
    VFS::close(file);

    int64_t partSize = 0;
    check(VFS::stat64(PART_PATH, &partSize) != 0 && partSize == 3, "gives the length of a part as the size of its path");

    retro_vfs_file_handle* first = open(PART_PATH);
    retro_vfs_file_handle* second = open(PART_PATH);
    check(VFS::read(first, buffer, 1) == 1 && buffer[0] == 'c', "reads the start of a part from a first stream");
    check(readGame(second) == "ck0", "starts a second stream at the start of the part");
    check(readGame(first) == "k0", "keeps the position of the first stream");
    check(VFS::close(first) == 0 && VFS::seek(second, 1, SEEK_SET) == 0 && readGame(second) == "k0", "keeps a stream working when another closes");
    VFS::close(second);

    file = open("/disc/tail.bin");
    check(VFS::size(file) == 4 && readGame(file) == ".bin", "shows a part with no length to the end of the file");
    VFS::close(file);

    file = open("/disc/past.bin");
    check(VFS::size(file) == 0 && readGame(file).empty(), "shows nothing of a part that starts past the end");
    VFS::close(file);

    file = open("/disc/long.bin");
    check(VFS::size(file) == 3 && readGame(file) == "bin", "cuts a part longer than the rest of the file");
    VFS::close(file);

    file = open(GAME_PATH);
    check(VFS::size(file) == (int64_t) GAME_CONTENT.size() && readGame(file) == GAME_CONTENT, "still shows a whole file entirely");
    check(VFS::seek(file, -3, SEEK_END) == 0 && readGame(file) == "bin", "still seeks a whole file from its end");
    VFS::close(file);

    VFS::getInstance().deinitialize();
    check(closesOfClosedDescriptor == 0, "never closes the descriptor of a part twice");

    VFS::getInstance().deinitialize();
    check(fcntl(gameDescriptor, F_GETFD) == -1, "closes the descriptor of the game at the end");
    check(closesOfClosedDescriptor == 0, "never closes a descriptor twice");

    return failures == 0 ? 0 : 1;
}
