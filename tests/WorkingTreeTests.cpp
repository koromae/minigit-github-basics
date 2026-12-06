// Unit tests for WorkingTree (milestone M4).
// WT-1: building a WorkingTree only stores references and creates nothing.
// WT-3 to WT-5 add their tests to this file.

#include "FileSystem.hpp"
#include "MiniGitRepository.hpp"
#include "RepositoryPaths.hpp"
#include "WorkingTree.hpp"

#include <chrono>
#include <filesystem>
#include <iostream>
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
                ("minigit-workingtree-" + name + "-" +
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

// WT-1: a WorkingTree for an empty folder leaves the folder empty.
void testConstructorCreatesNothing() {
    TestDirectory folder("wt1-empty");
    const RepositoryPaths paths(folder.path());
    const FileSystem files;

    const WorkingTree tree(paths, files);
    (void)tree;

    check(fs::is_empty(folder.path()),
          "WT-1: constructing WorkingTree should create nothing on disk");
}

// WT-1: a WorkingTree for a folder that does not exist does not create it.
void testConstructorDoesNotCreateMissingFolder() {
    TestDirectory folder("wt1-missing");
    const fs::path missingRoot = folder.path() / "not-created";
    const RepositoryPaths paths(missingRoot);
    const FileSystem files;

    const WorkingTree tree(paths, files);
    (void)tree;

    check(!fs::exists(missingRoot),
          "WT-1: constructing WorkingTree should not create the project folder");
}

// WT-1: MiniGitRepository now builds tree_, and still creates nothing.
void testRepositoryWithTreeCreatesNothing() {
    TestDirectory folder("wt1-repo");

    const MiniGitRepository repo(folder.path());
    (void)repo;

    check(fs::is_empty(folder.path()),
          "WT-1: constructing MiniGitRepository (with tree_) should create nothing");
}

} // namespace

int main() {
    testConstructorCreatesNothing();
    testConstructorDoesNotCreateMissingFolder();
    testRepositoryWithTreeCreatesNothing();

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "WorkingTree tests passed\n";
    return 0;
}
