// Tests for CLA-1, CLA-2, CLA-3, CLA-5, CLA-6 and CLA-7: the CommandLineApp
// constructor, run(), init, add, commit, log, and the other commands.

#include "CommandLineApp.hpp"

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

int failures = 0;

void check(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
        ++failures;   // keep going, so cleanup at the end always runs
    }
}

bool contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

// Create a file with the given text.
void writeFile(const fs::path& path, const std::string& text) {
    std::ofstream file(path);
    file << text;
}

// A fresh, empty folder that is removed when the test ends.
class TestDirectory {
public:
    TestDirectory()
        : path_(fs::temp_directory_path() /
                ("minigit-cla-" +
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

// CLA-1 test 1: no command prints "Error:" and usage to err, nothing to out,
// and returns 1 (HW12).
void testNoCommandPrintsUsage() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    const int code = app.run(std::vector<std::string>{});

    check(code == 1, "no command should return 1");
    check(err.str().rfind("Error: ", 0) == 0,
          "no command should start with Error: on err");
    check(contains(err.str(), "Usage"),
          "no command should print usage to err");
    check(out.str().empty(),
          "no command should print nothing to out");
}

// CLA-1 test 2: an unknown command prints an error and usage, and returns 1.
void testUnknownCommandIsRejected() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    const int code = app.run(std::vector<std::string>{"banana"});

    check(code == 1, "an unknown command should return 1");
    check(contains(err.str(), "Error: unknown command banana"),
          "an unknown command should print the error to err");
    check(contains(err.str(), "Usage"),
          "an unknown command should print usage to err");
    check(out.str().empty(),
          "an unknown command should print nothing to out");
}

// CLA-1 test 3: constructing and running a bad command create nothing on disk.
void testCreatesNothingOnDisk() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    app.run(std::vector<std::string>{});
    app.run(std::vector<std::string>{"banana"});

    check(!fs::exists(folder.path() / ".minigit"),
          "the constructor and usage errors should not create .minigit/");
    check(fs::is_empty(folder.path()),
          "the project folder should stay empty");
}

// CLA-2 test 1: init creates the repository, prints the message, returns 0.
void testInitCreatesRepository() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    const int code = app.run(std::vector<std::string>{"init"});

    check(code == 0, "init should return 0");
    check(contains(out.str(), "Initialized empty MiniGit repository in"),
          "init should print the initialized message to out");
    check(contains(out.str(), ".minigit"),
          "init should print the .minigit path");
    check(err.str().empty(), "init should print nothing to err");

    const minigit::MiniGitRepository repo(folder.path());
    check(repo.isInitialized(), "init should create the complete layout");
}

// CLA-2 test 2: running init again is harmless and says so.
void testInitTwiceIsHarmless() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    app.run(std::vector<std::string>{"init"});
    out.str("");

    const int code = app.run(std::vector<std::string>{"init"});

    check(code == 0, "a second init should return 0");
    check(contains(out.str(), "MiniGit repository already exists in"),
          "a second init should print the already-exists message");
    check(err.str().empty(), "a second init should print nothing to err");
}

// CLA-2 test 3: init with extra arguments is an error and creates nothing.
void testInitRejectsArguments() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    const int code = app.run(std::vector<std::string>{"init", "extra"});

    check(code == 1, "init with arguments should return 1");
    check(contains(err.str(), "Error: init takes no arguments"),
          "init with arguments should print the error to err");
    check(out.str().empty(), "init with arguments should print nothing to out");
    check(!fs::exists(folder.path() / ".minigit"),
          "init with arguments should create nothing");
}

// CLA-2 test 4: init in a damaged repository (HEAD missing) prints "Error:",
// returns 1 and does not recreate HEAD (HW12).
void testInitRejectsDamagedRepository() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    app.run(std::vector<std::string>{"init"});
    fs::remove(folder.path() / ".minigit" / "HEAD");
    out.str("");

    const int code = app.run(std::vector<std::string>{"init"});

    check(code == 1, "init in a damaged repository should return 1");
    check(err.str().rfind("Error: ", 0) == 0,
          "init in a damaged repository should start with Error: on err");
    check(contains(err.str(), "HEAD"),
          "the error should name the missing HEAD");
    check(out.str().empty(),
          "init in a damaged repository should print nothing to out");
    check(!fs::exists(folder.path() / ".minigit" / "HEAD"),
          "init in a damaged repository should not recreate HEAD");
}

// CLA-3 test 1: outside a repository, every other command prints an error,
// returns 1, and creates nothing.
void testOtherCommandsRejectedOutsideRepository() {
    for (const char* command : {"add", "commit", "log", "status"}) {
        TestDirectory folder;
        std::ostringstream out;
        std::ostringstream err;
        minigit::CommandLineApp app(folder.path(), out, err);

        const int code = app.run(std::vector<std::string>{command});

        check(code == 1, "a command outside a repository should return 1");
        check(err.str().rfind("Error: ", 0) == 0,
              "a command outside a repository should print Error: to err");
        check(!contains(err.str(), "not implemented yet"),
              "the repository check should come before the not-implemented message");
        check(out.str().empty(),
              "a command outside a repository should print nothing to out");
        check(fs::is_empty(folder.path()),
              "a command outside a repository should create nothing");
    }
}

// CLA-3 test 2 (updated for CLA-6/CLA-7): inside a repository, status still
// reaches the not-implemented message and returns 1.
void testStatusNotImplementedInsideRepository() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    app.run(std::vector<std::string>{"init"});
    out.str("");

    const int code = app.run(std::vector<std::string>{"status"});

    check(code == 1, "status inside a repository should return 1");
    check(contains(err.str(), "Error: status is not implemented yet"),
          "status inside a repository should say it is not implemented");
    check(out.str().empty(),
          "status inside a repository should print nothing to out");
}

// CLA-5 test 1: add with no file name is an error and returns 1.
void testAddWithoutFileName() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    app.run(std::vector<std::string>{"init"});
    out.str("");

    const int code = app.run(std::vector<std::string>{"add"});

    check(code == 1, "add with no file name should return 1");
    check(err.str().rfind("Error: ", 0) == 0,
          "add with no file name should print Error: to err");
    check(out.str().empty(),
          "add with no file name should print nothing to out");
}

// CLA-5 test 2: add with more than one file name is an error and returns 1.
void testAddWithTwoFileNames() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    app.run(std::vector<std::string>{"init"});
    out.str("");

    const int code = app.run(std::vector<std::string>{"add", "a.txt", "b.txt"});

    check(code == 1, "add with two file names should return 1");
    check(err.str().rfind("Error: ", 0) == 0,
          "add with two file names should print Error: to err");
    check(out.str().empty(),
          "add with two file names should print nothing to out");
}

// CLA-5 test 3: add with one existing file prints Added <path> and returns 0.
void testAddOneFile() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    app.run(std::vector<std::string>{"init"});
    out.str("");

    writeFile(folder.path() / "a.txt", "hello\n");

    const int code = app.run(std::vector<std::string>{"add", "a.txt"});

    check(code == 0, "add with one file should return 0");
    check(contains(out.str(), "Added a.txt"),
          "add should print Added <path> to out");
    check(err.str().empty(), "add with one file should print nothing to err");
}

// CLA-5 test 4: add with a file that does not exist is an error and returns 1.
void testAddMissingFile() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    app.run(std::vector<std::string>{"init"});
    out.str("");

    const int code = app.run(std::vector<std::string>{"add", "missing.txt"});

    check(code == 1, "add with a missing file should return 1");
    check(err.str().rfind("Error: ", 0) == 0,
          "add with a missing file should print Error: to err");
    check(out.str().empty(),
          "add with a missing file should print nothing to out");
}

// CLA-5 test 5: add prints the clean path, not what the user typed.
void testAddPrintsCleanPath() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    app.run(std::vector<std::string>{"init"});
    out.str("");

    writeFile(folder.path() / "notes.txt", "hello\n");

    const int code = app.run(std::vector<std::string>{"add", "./notes.txt"});

    check(code == 0, "add ./notes.txt should return 0");
    check(out.str() == "Added notes.txt\n",
          "add ./notes.txt should print Added notes.txt");
}

// CLA-6 test 1: commit with no -m is an error and returns 1.
void testCommitWithoutMessageFlag() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    app.run(std::vector<std::string>{"init"});
    out.str("");

    const int code = app.run(std::vector<std::string>{"commit"});

    check(code == 1, "commit with no -m should return 1");
    check(err.str().rfind("Error: ", 0) == 0,
          "commit with no -m should print Error: to err");
    check(out.str().empty(), "commit with no -m should print nothing to out");
}

// CLA-6 test 2: commit -m with no message is an error and returns 1.
void testCommitFlagWithoutMessage() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    app.run(std::vector<std::string>{"init"});
    out.str("");

    const int code = app.run(std::vector<std::string>{"commit", "-m"});

    check(code == 1, "commit -m with no message should return 1");
    check(err.str().rfind("Error: ", 0) == 0,
          "commit -m with no message should print Error: to err");
    check(out.str().empty(),
          "commit -m with no message should print nothing to out");
}

// CLA-6 test 3: commit with extra arguments is an error and returns 1.
void testCommitWithExtraArguments() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    app.run(std::vector<std::string>{"init"});
    out.str("");

    const int code =
        app.run(std::vector<std::string>{"commit", "-m", "first", "second"});

    check(code == 1, "commit with extra arguments should return 1");
    check(err.str().rfind("Error: ", 0) == 0,
          "commit with extra arguments should print Error: to err");
    check(out.str().empty(),
          "commit with extra arguments should print nothing to out");
}

// CLA-6 test 4: an empty message is an error and creates no commit.
void testCommitWithEmptyMessage() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    app.run(std::vector<std::string>{"init"});
    writeFile(folder.path() / "a.txt", "hello\n");
    app.run(std::vector<std::string>{"add", "a.txt"});
    out.str("");

    const int code = app.run(std::vector<std::string>{"commit", "-m", ""});

    check(code == 1, "commit with an empty message should return 1");
    check(err.str().rfind("Error: ", 0) == 0,
          "commit with an empty message should print Error: to err");
    check(out.str().empty(),
          "commit with an empty message should print nothing to out");
    check(!fs::exists(folder.path() / ".minigit" / "commits" / "1"),
          "commit with an empty message should create no commit folder");
}

// CLA-6 test 5: an empty Stage is an error and creates no commit.
void testCommitWithEmptyStage() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    app.run(std::vector<std::string>{"init"});
    out.str("");

    const int code = app.run(std::vector<std::string>{"commit", "-m", "first"});

    check(code == 1, "commit with an empty Stage should return 1");
    check(contains(err.str(), "nothing to commit"),
          "commit with an empty Stage should say nothing to commit");
    check(out.str().empty(),
          "commit with an empty Stage should print nothing to out");
    check(!fs::exists(folder.path() / ".minigit" / "commits" / "1"),
          "commit with an empty Stage should create no commit folder");
}

// CLA-6 test 6: a good commit prints the new ID and returns 0.
void testCommitPrintsId() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    app.run(std::vector<std::string>{"init"});
    writeFile(folder.path() / "a.txt", "hello\n");
    app.run(std::vector<std::string>{"add", "a.txt"});
    out.str("");

    const int code = app.run(std::vector<std::string>{"commit", "-m", "first"});

    check(code == 0, "commit should return 0");
    check(out.str() == "Committed 1\n", "commit should print Committed 1");
    check(err.str().empty(), "commit should print nothing to err");
    check(fs::exists(folder.path() / ".minigit" / "commits" / "1"),
          "commit should create the commit folder");
}

// CLA-7 test 1: log in an empty repository says so and returns 0.
void testLogWithNoCommits() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    app.run(std::vector<std::string>{"init"});
    out.str("");

    const int code = app.run(std::vector<std::string>{"log"});

    check(code == 0, "log with no commits should return 0");
    check(out.str() == "No commits yet\n",
          "log with no commits should print No commits yet");
    check(err.str().empty(), "log with no commits should print nothing to err");
}

// CLA-7 test 2: log with extra arguments is an error and returns 1.
void testLogWithExtraArguments() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    app.run(std::vector<std::string>{"init"});
    out.str("");

    const int code = app.run(std::vector<std::string>{"log", "extra"});

    check(code == 1, "log with arguments should return 1");
    check(err.str().rfind("Error: ", 0) == 0,
          "log with arguments should print Error: to err");
    check(out.str().empty(), "log with arguments should print nothing to out");
}

// CLA-7 test 3: log shows one commit with its ID, time and message.
void testLogShowsOneCommit() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    app.run(std::vector<std::string>{"init"});
    writeFile(folder.path() / "a.txt", "hello\n");
    app.run(std::vector<std::string>{"add", "a.txt"});
    app.run(std::vector<std::string>{"commit", "-m", "first commit"});
    out.str("");

    const int code = app.run(std::vector<std::string>{"log"});

    check(code == 0, "log with one commit should return 0");
    check(contains(out.str(), "commit 1"), "log should show the commit ID");
    check(contains(out.str(), "first commit"),
          "log should show the commit message");
    check(contains(out.str(), "Date:"), "log should show the commit time");
    check(err.str().empty(), "log with one commit should print nothing to err");
}

// CLA-7 test 4: log shows several commits, newest first.
void testLogShowsNewestFirst() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    app.run(std::vector<std::string>{"init"});
    writeFile(folder.path() / "a.txt", "one\n");
    app.run(std::vector<std::string>{"add", "a.txt"});
    app.run(std::vector<std::string>{"commit", "-m", "first commit"});
    writeFile(folder.path() / "a.txt", "two\n");
    app.run(std::vector<std::string>{"add", "a.txt"});
    app.run(std::vector<std::string>{"commit", "-m", "second commit"});
    out.str("");

    const int code = app.run(std::vector<std::string>{"log"});

    const std::size_t second = out.str().find("second commit");
    const std::size_t first = out.str().find("first commit");

    check(code == 0, "log with two commits should return 0");
    check(second != std::string::npos && first != std::string::npos,
          "log should show both messages");
    check(second < first, "log should show the newest commit first");
}

// CLA-7 test 5: log only reads: nothing in .minigit/ changes.
void testLogChangesNothing() {
    TestDirectory folder;
    std::ostringstream out;
    std::ostringstream err;
    minigit::CommandLineApp app(folder.path(), out, err);

    app.run(std::vector<std::string>{"init"});
    writeFile(folder.path() / "a.txt", "hello\n");
    app.run(std::vector<std::string>{"add", "a.txt"});
    app.run(std::vector<std::string>{"commit", "-m", "first commit"});

    auto count = [&folder]() {
        std::size_t n = 0;
        for (const auto& entry :
             fs::recursive_directory_iterator(folder.path() / ".minigit")) {
            (void)entry;
            ++n;
        }
        return n;
    };
    const std::size_t before = count();

    app.run(std::vector<std::string>{"log"});

    check(count() == before, "log should not change anything in .minigit/");
}

} // namespace

int main() {
    testNoCommandPrintsUsage();
    testUnknownCommandIsRejected();
    testCreatesNothingOnDisk();
    testInitCreatesRepository();
    testInitTwiceIsHarmless();
    testInitRejectsArguments();
    testInitRejectsDamagedRepository();
    testOtherCommandsRejectedOutsideRepository();
    testStatusNotImplementedInsideRepository();
    testAddWithoutFileName();
    testAddWithTwoFileNames();
    testAddOneFile();
    testAddMissingFile();
    testAddPrintsCleanPath();
    testCommitWithoutMessageFlag();
    testCommitFlagWithoutMessage();
    testCommitWithExtraArguments();
    testCommitWithEmptyMessage();
    testCommitWithEmptyStage();
    testCommitPrintsId();
    testLogWithNoCommits();
    testLogWithExtraArguments();
    testLogShowsOneCommit();
    testLogShowsNewestFirst();
    testLogChangesNothing();

    if (failures > 0) {
        std::cerr << failures << " CommandLineApp check(s) failed\n";
        return 1;
    }
    std::cout << "All CommandLineApp tests passed\n";
    return 0;
}