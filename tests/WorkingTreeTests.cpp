// Unit tests for WorkingTree (milestone M4).
// WT-1: building a WorkingTree only stores references and creates nothing.
// WT-3/WT-4: stagedPaths() and isStageEmpty() list the files in the Stage.
// WT-5: clearStage() empties the Stage and touches nothing else.

#include "FileSystem.hpp"
#include "MiniGitRepository.hpp"
#include "PathLab.hpp"
#include "RepositoryPaths.hpp"
#include "WorkingTree.hpp"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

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

// A new repository made by init, so .minigit/stage/ exists and is empty.
void initRepository(const fs::path& root) {
    MiniGitRepository repo(root);
    repo.initialize();
}

// Put a file in the Stage the way add does: at stage/<relativePath>.
void stage(const RepositoryPaths& paths, const std::string& relativePath,
           const std::string& text) {
    const fs::path target = paths.stageFile(relativePath);
    fs::create_directories(target.parent_path());
    writeTextFile(target, text);
}

// Every path under a folder, used to prove a function changed nothing.
std::vector<std::string> everythingUnder(const fs::path& folder) {
    std::vector<std::string> entries;
    for (const auto& entry : fs::recursive_directory_iterator(folder)) {
        entries.push_back(entry.path().generic_string());
    }
    return entries;
}

// WT-3/WT-4: right after init, nothing is staged.
void testEmptyStageAfterInit() {
    TestDirectory folder("wt34-empty");
    initRepository(folder.path());
    const RepositoryPaths paths(folder.path());
    const FileSystem files;
    const WorkingTree tree(paths, files);

    check(tree.stagedPaths().empty(), "WT-3: stagedPaths() should be empty after init");
    check(tree.isStageEmpty(), "WT-4: isStageEmpty() should be true after init");
}

// WT-3/WT-4: files at the top and in a sub-folder, sorted, with '/' separators.
void testStagedPathsListsFilesSorted() {
    TestDirectory folder("wt34-files");
    initRepository(folder.path());
    const RepositoryPaths paths(folder.path());
    const FileSystem files;
    const WorkingTree tree(paths, files);

    stage(paths, "notes.txt", "hello");
    stage(paths, "docs/plan.txt", "plan");

    const std::vector<std::string> expected = {"docs/plan.txt", "notes.txt"};
    check(tree.stagedPaths() == expected,
          "WT-3: stagedPaths() should be {\"docs/plan.txt\", \"notes.txt\"}");
    check(!tree.isStageEmpty(), "WT-4: isStageEmpty() should be false with staged files");
}

// WT-3/WT-4: folders are not listed, so empty folders alone mean an empty Stage.
void testEmptyFoldersAreNotListed() {
    TestDirectory folder("wt34-folders");
    initRepository(folder.path());
    const RepositoryPaths paths(folder.path());
    const FileSystem files;
    const WorkingTree tree(paths, files);

    fs::create_directories(paths.metadataRoot() / "stage" / "docs" / "old");

    check(tree.stagedPaths().empty(), "WT-3: empty folders should not be listed");
    check(tree.isStageEmpty(), "WT-4: a Stage with only empty folders should count as empty");
}

// WT-3/WT-4: both functions only read the disk.
void testStagedPathsChangesNothing() {
    TestDirectory folder("wt34-readonly");
    initRepository(folder.path());
    const RepositoryPaths paths(folder.path());
    const FileSystem files;
    const WorkingTree tree(paths, files);

    stage(paths, "docs/plan.txt", "plan");
    const auto before = everythingUnder(folder.path());

    (void)tree.stagedPaths();
    (void)tree.isStageEmpty();

    check(everythingUnder(folder.path()) == before,
          "WT-3/WT-4: stagedPaths() and isStageEmpty() should change nothing on disk");
    check(FileSystem().readFile(paths.stageFile("docs/plan.txt")) == "plan",
          "WT-3/WT-4: staged content should be unchanged");
}

// WT-3: a missing stage/ folder (damaged repository) is reported, not ignored.
void testMissingStageThrows() {
    TestDirectory folder("wt34-missing");
    initRepository(folder.path());
    const RepositoryPaths paths(folder.path());
    const FileSystem files;
    const WorkingTree tree(paths, files);

    fs::remove_all(paths.metadataRoot() / "stage");

    bool threw = false;
    try {
        (void)tree.stagedPaths();
    } catch (const std::runtime_error&) {
        threw = true;
    }
    check(threw, "WT-3: a missing stage/ folder should throw std::runtime_error");
}

// WT-5: two staged files (one in a sub-folder) are removed; stage/ stays.
void testClearStageEmptiesTheStage() {
    TestDirectory folder("wt5-clear");
    initRepository(folder.path());
    const RepositoryPaths paths(folder.path());
    const FileSystem files;
    const WorkingTree tree(paths, files);

    stage(paths, "notes.txt", "hello");
    stage(paths, "docs/plan.txt", "plan");

    tree.clearStage();

    const fs::path stageRoot = paths.metadataRoot() / "stage";
    check(tree.isStageEmpty(), "WT-5: isStageEmpty() should be true after clearStage()");
    check(fs::is_directory(stageRoot), "WT-5: the stage/ folder itself should still exist");
    check(fs::is_empty(stageRoot),
          "WT-5: stage/ should hold nothing, not even the empty docs/ folder");
}

// WT-5: project files, index.txt, HEAD and commits/ are left exactly as they were.
void testClearStageTouchesNothingElse() {
    TestDirectory folder("wt5-others");
    initRepository(folder.path());
    const RepositoryPaths paths(folder.path());
    const FileSystem files;
    const WorkingTree tree(paths, files);

    // A project file with the same name as a staged one, and a tracked index.
    writeTextFile(paths.workingFile("notes.txt"), "project copy");
    writeTextFile(paths.indexFile(), "notes.txt\n");
    writeTextFile(paths.headFile(), "1");
    fs::create_directories(paths.checkpointDirectory("1") / "files");
    writeTextFile(paths.commitFile("1", "notes.txt"), "committed copy");
    stage(paths, "notes.txt", "staged copy");

    tree.clearStage();

    check(files.readFile(paths.workingFile("notes.txt")) == "project copy",
          "WT-5: the project file should be unchanged");
    check(files.readFile(paths.indexFile()) == "notes.txt\n",
          "WT-5: index.txt should be unchanged");
    check(files.readFile(paths.headFile()) == "1", "WT-5: HEAD should be unchanged");
    check(files.readFile(paths.commitFile("1", "notes.txt")) == "committed copy",
          "WT-5: files in commits/ should be unchanged");
}

// WT-5: clearing an already empty Stage is fine and changes nothing.
void testClearStageWhenAlreadyEmpty() {
    TestDirectory folder("wt5-empty");
    initRepository(folder.path());
    const RepositoryPaths paths(folder.path());
    const FileSystem files;
    const WorkingTree tree(paths, files);

    bool threw = false;
    try {
        tree.clearStage();
    } catch (...) {
        threw = true;
    }
    check(!threw, "WT-5: clearStage() on an empty Stage should not throw");
    check(fs::is_directory(paths.metadataRoot() / "stage"),
          "WT-5: stage/ should still exist after clearing an empty Stage");
}

// WT-5: a missing stage/ folder (damaged repository) is reported.
void testClearStageMissingStageThrows() {
    TestDirectory folder("wt5-missing");
    initRepository(folder.path());
    const RepositoryPaths paths(folder.path());
    const FileSystem files;
    const WorkingTree tree(paths, files);

    fs::remove_all(paths.metadataRoot() / "stage");

    bool threw = false;
    try {
        tree.clearStage();
    } catch (const std::runtime_error&) {
        threw = true;
    }
    check(threw, "WT-5: a missing stage/ folder should throw std::runtime_error");
    check(!fs::exists(paths.metadataRoot() / "stage"),
          "WT-5: clearStage() should not create a missing stage/ folder");
}

} // namespace

int main() {
    testConstructorCreatesNothing();
    testConstructorDoesNotCreateMissingFolder();
    testRepositoryWithTreeCreatesNothing();
    testEmptyStageAfterInit();
    testStagedPathsListsFilesSorted();
    testEmptyFoldersAreNotListed();
    testStagedPathsChangesNothing();
    testMissingStageThrows();
    testClearStageEmptiesTheStage();
    testClearStageTouchesNothingElse();
    testClearStageWhenAlreadyEmpty();
    testClearStageMissingStageThrows();

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "WorkingTree tests passed\n";
    return 0;
}
