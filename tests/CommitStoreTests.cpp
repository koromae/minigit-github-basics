// Unit tests for CommitStore (milestone M4).
// CS-1: the constructor creates nothing on disk.
// CS-4: nextId() hands out 1, 2, 3, ... from next-id.txt.
// CS-5: createCommit() saves the files, message, parent, time and index.

#include "CommitStore.hpp"
#include "FileSystem.hpp"
#include "MiniGitRepository.hpp"
#include "PathLab.hpp"
#include "RepositoryPaths.hpp"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <map>
#include <regex>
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

// True if calling 'action' throws any exception.
template <typename Action>
bool throwsAny(Action action) {
    try {
        action();
    } catch (...) {
        return true;
    }
    return false;
}

// CS-5: a first commit with two files, one in a sub-folder.
void testCreateCommitSavesEverything() {
    TestDirectory folder("cs5-save");
    initRepository(folder.path());
    const RepositoryPaths paths(folder.path());
    const FileSystem files;
    const CommitStore store(paths, files);

    writeTextFile(paths.workingFile("notes.txt"), "hello\n");
    fs::create_directories(folder.path() / "docs");
    writeTextFile(paths.workingFile("docs/plan.txt"), "step 1\nstep 2\n");

    const std::map<std::string, fs::path> sources = {
        {"notes.txt", paths.workingFile("notes.txt")},
        {"docs/plan.txt", paths.workingFile("docs/plan.txt")},
    };
    store.createCommit("1", "first version", "", sources);

    const fs::path commit = paths.checkpointDirectory("1");
    check(fs::is_directory(commit / "files"), "CS-5: commits/1/files/ should exist");
    check(files.readFile(paths.commitFile("1", "notes.txt")) == "hello\n",
          "CS-5: notes.txt should be saved with the same content");
    check(files.readFile(paths.commitFile("1", "docs/plan.txt")) == "step 1\nstep 2\n",
          "CS-5: docs/plan.txt should be saved in a sub-folder with the same content");
    check(files.readFile(commit / "message.txt") == "first version",
          "CS-5: message.txt should hold the message exactly");
    check(files.readFile(commit / "parent.txt").empty(),
          "CS-5: parent.txt should be empty for the first commit");
    check(files.readFile(commit / "index.txt") == "docs/plan.txt\nnotes.txt\n",
          "CS-5: index.txt should list the paths sorted, one per line");

    const std::regex timeFormat(R"(\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2})");
    check(std::regex_match(files.readFile(commit / "time.txt"), timeFormat),
          "CS-5: time.txt should look like YYYY-MM-DD HH:MM:SS");

    // createCommit() must not touch HEAD or next-id.txt (MR-6 does that).
    check(files.readFile(paths.headFile()).empty(), "CS-5: HEAD should be unchanged");
    check(readNextIdFile(paths) == "1", "CS-5: next-id.txt should be unchanged");
}

// CS-5: a later commit records its parent, and the message is kept exactly.
void testCreateCommitParentAndMessage() {
    TestDirectory folder("cs5-parent");
    initRepository(folder.path());
    const RepositoryPaths paths(folder.path());
    const FileSystem files;
    const CommitStore store(paths, files);

    writeTextFile(paths.workingFile("notes.txt"), "v2");
    store.createCommit("2", "line one\nline two", "1",
                       {{"notes.txt", paths.workingFile("notes.txt")}});

    const fs::path commit = paths.checkpointDirectory("2");
    check(files.readFile(commit / "parent.txt") == "1",
          "CS-5: parent.txt should hold the parent ID");
    check(files.readFile(commit / "message.txt") == "line one\nline two",
          "CS-5: a message with a newline should be saved exactly");
}

// CS-5: an empty sources map still makes a complete commit folder.
void testCreateCommitWithNoFiles() {
    TestDirectory folder("cs5-empty");
    initRepository(folder.path());
    const RepositoryPaths paths(folder.path());
    const FileSystem files;
    const CommitStore store(paths, files);

    store.createCommit("1", "empty", "", {});

    const fs::path commit = paths.checkpointDirectory("1");
    check(fs::is_directory(commit / "files"), "CS-5: files/ should exist with no sources");
    check(files.readFile(commit / "index.txt").empty(),
          "CS-5: index.txt should be empty with no sources");
}

// CS-5 error cases: nothing is overwritten and no half-written folder stays.
void testCreateCommitErrors() {
    TestDirectory folder("cs5-errors");
    initRepository(folder.path());
    const RepositoryPaths paths(folder.path());
    const FileSystem files;
    const CommitStore store(paths, files);

    writeTextFile(paths.workingFile("notes.txt"), "first");
    const std::map<std::string, fs::path> sources = {
        {"notes.txt", paths.workingFile("notes.txt")}};
    store.createCommit("1", "first", "", sources);

    // The same ID twice is refused, and commit 1 is left as it was.
    check(throwsAny([&] { store.createCommit("1", "again", "", sources); }),
          "CS-5: creating commit 1 twice should throw");
    check(files.readFile(paths.checkpointDirectory("1") / "message.txt") == "first",
          "CS-5: an existing commit should never be overwritten");

    // A missing source file is refused before the folder is created.
    const std::map<std::string, fs::path> missing = {
        {"gone.txt", paths.workingFile("gone.txt")}};
    check(throwsAny([&] { store.createCommit("2", "x", "1", missing); }),
          "CS-5: a missing source file should throw");
    check(!fs::exists(paths.checkpointDirectory("2")),
          "CS-5: a failed commit should leave no commits/2/ folder");

    // An empty ID is refused.
    check(throwsAny([&] { store.createCommit("", "x", "", sources); }),
          "CS-5: an empty ID should throw");
}

// CS-5: if saving the files fails part-way, the unfinished folder is deleted.
// Both sources exist, so every check before copying passes. The commit then
// saves "a" as a file, but "a/b.txt" needs a folder named "a", so the second
// copy fails after commits/1/ has already been created.
void testCreateCommitRemovesUnfinishedFolder() {
    TestDirectory folder("cs5-cleanup");
    initRepository(folder.path());
    const RepositoryPaths paths(folder.path());
    const FileSystem files;
    const CommitStore store(paths, files);

    writeTextFile(paths.workingFile("one.txt"), "one");
    writeTextFile(paths.workingFile("two.txt"), "two");
    const std::map<std::string, fs::path> clashing = {
        {"a", paths.workingFile("one.txt")},
        {"a/b.txt", paths.workingFile("two.txt")},
    };

    check(throwsAny([&] { store.createCommit("1", "x", "", clashing); }),
          "CS-5: a copy that fails while saving files should throw");
    check(!fs::exists(paths.checkpointDirectory("1")),
          "CS-5: the unfinished commits/1/ folder should be deleted");
    check(fs::is_directory(paths.metadataRoot() / "commits"),
          "CS-5: the commits/ folder itself should still exist");
}

} // namespace
void testHistoryIsEmptyAfterInit() {
    TestDirectory folder("cs6-empty");
    initRepository(folder.path());
    const RepositoryPaths paths(folder.path());
    const FileSystem files;
    const CommitStore store(paths, files);

    check(store.historyNewestFirst().empty(),
          "CS-6: history should be empty after init");
}

void testHistoryReturnsNewestFirst() {
    TestDirectory folder("cs6-order");
    initRepository(folder.path());
    const RepositoryPaths paths(folder.path());
    const FileSystem files;
    const CommitStore store(paths, files);

    store.createCommit("1", "First commit", "", {});
    store.createCommit("2", "Second commit", "1", {});
    store.createCommit("3", "Third commit", "2", {});
    store.setLatest("3");

    const auto history = store.historyNewestFirst();
    check(history.size() == 3 && history[0].id == "3" &&
              history[1].id == "2" && history[2].id == "1",
          "CS-6: history should return commits in order 3, 2, 1");
}

void testHistoryThrowsWhenMessageIsMissing() {
    TestDirectory folder("cs6-missing-message");
    initRepository(folder.path());
    const RepositoryPaths paths(folder.path());
    const FileSystem files;
    const CommitStore store(paths, files);

    store.createCommit("1", "First commit", "", {});
    store.setLatest("1");
    check(fs::remove(paths.checkpointDirectory("1") / "message.txt"),
          "CS-6: test setup should remove message.txt");

    check(throwsAny([&] { (void)store.historyNewestFirst(); }),
          "CS-6: history should throw when message.txt is missing");
}

int main() {
    testConstructorCreatesNothing();
    testNextIdCountsUp();
    testNextIdIgnoresTrailingNewline();
    testNextIdRejectsBadFile();
    testCreateCommitSavesEverything();
    testCreateCommitParentAndMessage();
    testCreateCommitWithNoFiles();
    testCreateCommitErrors();
    testCreateCommitRemovesUnfinishedFolder();
    testHistoryIsEmptyAfterInit();
    testHistoryReturnsNewestFirst();
    testHistoryThrowsWhenMessageIsMissing();

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "CommitStore tests passed\n";
    return 0;
}
