// Tests for CLA-1, CLA-2, CLA-3 and CLA-5: the CommandLineApp constructor,
// run(), init, add, and the other commands.

#include "CommandLineApp.hpp"

#include <chrono>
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

// CLA-3 test 2: inside a repository, commit, log and status reach the
// not-implemented message and return 1. (add is handled by CLA-5.)
void testOtherCommandsNotImplementedInsideRepository() {
    for (const char* command : {"commit", "log", "status"}) {
        TestDirectory folder;
        std::ostringstream out;
        std::ostringstream err;
        minigit::CommandLineApp app(folder.path(), out, err);

        app.run(std::vector<std::string>{"init"});
        out.str("");

        const int code = app.run(std::vector<std::string>{command});

        check(code == 1, "a command inside a repository should return 1");
        check(contains(err.str(),
                       std::string("Error: ") + command + " is not implemented yet"),
              "a command inside a repository should say it is not implemented");
        check(out.str().empty(),
              "a command inside a repository should print nothing to out");
    }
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

    {
        std::ofstream file(folder.path() / "a.txt");
        file << "hello\n";
    }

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

    {
        std::ofstream file(folder.path() / "notes.txt");
        file << "hello\n";
    }

    const int code = app.run(std::vector<std::string>{"add", "./notes.txt"});

    check(code == 0, "add ./notes.txt should return 0");
    check(out.str() == "Added notes.txt\n",
          "add ./notes.txt should print Added notes.txt");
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
    testOtherCommandsNotImplementedInsideRepository();
    testAddWithoutFileName();
    testAddWithTwoFileNames();
    testAddOneFile();
    testAddMissingFile();
    testAddPrintsCleanPath();

    if (failures > 0) {
        std::cerr << failures << " CommandLineApp check(s) failed\n";
        return 1;
    }
    std::cout << "All CommandLineApp tests passed\n";
    return 0;
}