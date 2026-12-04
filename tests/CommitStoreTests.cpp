// Unit tests for CommitStore (milestone M4).
// CS-1: the constructor creates nothing on disk.
// CS-4: nextId() hands out 1, 2, 3, ... from next-id.txt.

#include "CommitStore.hpp"
#include "FileSystem.hpp"
#include "MiniGitRepository.hpp"
#include "PathLab.hpp"
#include "RepositoryPaths.hpp"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;
using namespace minigit;

namespace {

int failures = 0;

void check(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
        ++failures;   // keep going, so every folder is still removed
    }
}

// A fresh, empty folder that is removed when the test ends.
class TestDirectory {
public:
    explicit TestDirectory(const std::string& name)
        : path_(fs::temp_directory_path() /
                ("minigit-commitstore-" + name + "-" +
                 std::to_string(std::chrono::steady_clock::now()
                                    .time_since_epoch()
                                    .count()))) {
        fs::create_directories(path_);
    }

    ~TestDirectory() {
        std::error_code error;
        fs::remove_all(path_, error);
    }

    const fs::path& path() const { return path_; }

private:
    fs::path path_;
};

// A new repository made by init, so next-id.txt starts at 1.
void initRepository(const fs::path& root) {
    MiniGitRepository repo(root);
    repo.initialize();
}

std::string readNextIdFile(const RepositoryPaths& paths) {
    return FileSystem().readFile(paths.metadataRoot() / "next-id.txt");
}

// True if calling nextId() throws std::runtime_error.
bool nextIdThrows(CommitStore& store) {
    try {
        store.nextId();
    } catch (const std::runtime_error&) {
        return true;
    }
    return false;
}

// CS-1: building a CommitStore only stores references.
void testConstructorCreatesNothing() {
    TestDirectory folder("cs1");
    const RepositoryPaths paths(folder.path());
    const FileSystem files;

    const CommitStore store(paths, files);
    (void)store;

    check(fs::is_empty(folder.path()),
          "CS-1: constructing CommitStore should create nothing on disk");
}

// CS-4: after init, IDs come out as 1, 2, 3 and the file holds the next one.
void testNextIdCountsUp() {
    TestDirectory folder("cs4-count");
    initRepository(folder.path());
    const RepositoryPaths paths(folder.path());
    const FileSystem files;
    CommitStore store(paths, files);

    check(store.nextId() == "1", "CS-4: first nextId() after init should be 1");
    check(readNextIdFile(paths) == "2", "CS-4: next-id.txt should hold 2 after one call");
    check(store.nextId() == "2", "CS-4: second nextId() should be 2");
    check(store.nextId() == "3", "CS-4: third nextId() should be 3");
    check(readNextIdFile(paths) == "4", "CS-4: next-id.txt should hold 4 after three calls");
}

// CS-4: a trailing "\n" or "\r\n" (e.g. from a text editor) is ignored.
void testNextIdIgnoresTrailingNewline() {
    TestDirectory folder("cs4-newline");
    initRepository(folder.path());
    const RepositoryPaths paths(folder.path());
    const FileSystem files;
    CommitStore store(paths, files);
    const auto nextIdFile = paths.metadataRoot() / "next-id.txt";

    writeTextFile(nextIdFile, "5\n");
    check(store.nextId() == "5", "CS-4: \"5\\n\" should give ID 5");
    check(readNextIdFile(paths) == "6", "CS-4: next-id.txt should then hold 6");

    writeTextFile(nextIdFile, "7\r\n");
    check(store.nextId() == "7", "CS-4: \"7\\r\\n\" should give ID 7");
}

// CS-4 error cases: a bad file throws std::runtime_error and is not changed.
void testNextIdRejectsBadFile() {
    TestDirectory folder("cs4-bad");
    initRepository(folder.path());
    const RepositoryPaths paths(folder.path());
    const FileSystem files;
    CommitStore store(paths, files);
    const auto nextIdFile = paths.metadataRoot() / "next-id.txt";

    writeTextFile(nextIdFile, "abc");
    check(nextIdThrows(store), "CS-4: \"abc\" should throw std::runtime_error");
    check(readNextIdFile(paths) == "abc", "CS-4: a bad next-id.txt should not be changed");

    writeTextFile(nextIdFile, "");
    check(nextIdThrows(store), "CS-4: an empty next-id.txt should throw");

    writeTextFile(nextIdFile, "0");
    check(nextIdThrows(store), "CS-4: ID 0 should throw (IDs start at 1)");

    writeTextFile(nextIdFile, "-3");
    check(nextIdThrows(store), "CS-4: a negative number should throw");

    // At the largest possible ID, adding 1 would wrap around to 0.
    const std::string largestId =
        std::to_string(std::numeric_limits<unsigned long long>::max());
    writeTextFile(nextIdFile, largestId);
    check(nextIdThrows(store), "CS-4: the largest possible ID should throw");
    check(readNextIdFile(paths) == largestId,
          "CS-4: next-id.txt should be unchanged at the largest ID");

    // One more than the largest possible ID does not fit at all.
    writeTextFile(nextIdFile, "99999999999999999999999");
    check(nextIdThrows(store), "CS-4: a number too large to store should throw");
    check(readNextIdFile(paths) == "99999999999999999999999",
          "CS-4: next-id.txt should be unchanged when the number is too large");

    fs::remove(nextIdFile);
    check(nextIdThrows(store), "CS-4: a missing next-id.txt should throw");
    check(!fs::exists(nextIdFile), "CS-4: a missing next-id.txt should not be created");
}

} // namespace

int main() {
    testConstructorCreatesNothing();
    testNextIdCountsUp();
    testNextIdIgnoresTrailingNewline();
    testNextIdRejectsBadFile();

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "CommitStore tests passed\n";
    return 0;
}
