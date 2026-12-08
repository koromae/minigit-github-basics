#include "MiniGitRepository.hpp"
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>

namespace minigit {

namespace {

// MR-3: Write a new repository file, reporting any failure.
void writeNewFile(const std::filesystem::path& file, const std::string& text) {
    std::ofstream output(file);
    if (!output) {
        throw std::runtime_error("Cannot create repository file: " + file.string());
    }
    output << text;
    output.close();
    if (!output) {
        throw std::runtime_error("Cannot write repository file: " + file.string());
    }
}

// MR-3: Name the first part of the layout that is missing, for the
// "damaged repository" error.
std::string firstMissingPart(const RepositoryPaths& paths) {
    namespace fs = std::filesystem;
    const auto root = paths.metadataRoot();

    if (!fs::is_directory(root)) {
        return ".minigit is not a folder";
    }
    if (!fs::is_directory(root / "stage")) {
        return ".minigit/stage is missing";
    }
    if (!fs::is_directory(root / "commits")) {
        return ".minigit/commits is missing";
    }
    if (!fs::is_regular_file(paths.headFile())) {
        return ".minigit/HEAD is missing";
    }
    if (!fs::is_regular_file(paths.indexFile())) {
        return ".minigit/index.txt is missing";
    }
    return ".minigit/next-id.txt is missing";
}

} // namespace

// MR-1: Store the project root in RepositoryPaths. Only builds paths;
// nothing is created on disk until initialize() (MR-3) runs.
MiniGitRepository::MiniGitRepository(const std::filesystem::path& projectRoot)
    : paths_(projectRoot),
      files_(),
      index_(paths_, files_),
      commits_(paths_, files_),
      tree_(paths_, files_) {}

// MR-1: Give callers (CommandLineApp, tests) read-only access to the locations.
const RepositoryPaths& MiniGitRepository::paths() const {
    return paths_;
}
// MR-2: Check that the complete repository layout exists.
// MR-2: check all three directories and three files exist without creating any folder or file. 
bool MiniGitRepository::isInitialized() const {
    const auto root = paths_.metadataRoot();

    return std::filesystem::is_directory(root)
        && std::filesystem::is_directory(root / "stage")
        && std::filesystem::is_directory(root / "commits")
        && std::filesystem::is_regular_file(paths_.headFile())
        && std::filesystem::is_regular_file(paths_.indexFile())
        && std::filesystem::is_regular_file(root / "next-id.txt");
}
// MR-3: Create a new repository in an empty project. A complete repository
// is left unchanged (returns false). A damaged one, where .minigit exists but
// a part is missing, is an error and is never repaired (HW12).
bool MiniGitRepository::initialize() {
    // An existing complete repository needs no changes.
    if (isInitialized()) {
        return false;
    }

    const auto root = paths_.metadataRoot();

    // .minigit exists but is incomplete: report the first missing part.
    if (std::filesystem::exists(root)) {
        throw std::runtime_error(
            "Damaged MiniGit repository: " + firstMissingPart(paths_) +
            ". Fix or remove .minigit, then run minigit init again.");
    }

    // Create the metadata directory and its subdirectories.
    std::filesystem::create_directories(root / "stage");
    std::filesystem::create_directories(root / "commits");

    // Create the three starting files. The first commit ID will be 1.
    writeNewFile(paths_.headFile(), "");
    writeNewFile(paths_.indexFile(), "");
    writeNewFile(root / "next-id.txt", "1");

    return true;
}

// MR-4: Reject commands when the repository layout is incomplete.
void MiniGitRepository::requireRepository() const {
    if (!isInitialized()) {
        throw std::runtime_error(
            "Not a valid MiniGit repository. Run minigit init first.");
    }
}

// MR-5a: Check the file a user wants to add. Only reads the disk; never
// creates or changes anything, so a failed add leaves .minigit untouched.
std::string MiniGitRepository::checkFileToAdd(const std::string& argument) const {
    // Rejects empty, absolute, outside-the-project and .minigit paths, and
    // returns the cleaned path with / separators (e.g. "./a.txt" -> "a.txt").
    const std::string relativePath = paths_.safeRelativeFile(argument);
    const auto file = paths_.workingFile(relativePath);

    if (!std::filesystem::exists(file)) {
        throw std::runtime_error("File does not exist: " + relativePath);
    }
    if (std::filesystem::is_directory(file)) {
        throw std::runtime_error("Cannot add a folder: " + relativePath);
    }
    if (!std::filesystem::is_regular_file(file)) {
        throw std::runtime_error("Not a regular file: " + relativePath);
    }

    return relativePath;
}

// MR-5b: Add one file to the Stage and the index. Every check runs first, so
// a failed add changes nothing; only then is the file copied and recorded.
std::string MiniGitRepository::addFile(const std::string& argument) {
    requireRepository();
    const std::string relativePath = checkFileToAdd(argument);

    // Copy into .minigit/stage/<path>, replacing an older staged copy.
    files_.copy(paths_.workingFile(relativePath),
                paths_.stageFile(relativePath));

    // Record the path once; an already tracked path leaves index.txt as is.
    std::vector<std::string> entries = index_.read();
    if (!IndexTable::contains(entries, relativePath)) {
        entries.push_back(relativePath);
        index_.write(entries);
    }

    return relativePath;
}

// MR-06 (M4): Build the commit snapshot before advancing HEAD or next-id.txt.
// Every index path is reused from the Stage when changed, or from the parent
// commit when unchanged, so no tracked file is lost between commits.
std::string MiniGitRepository::commit(const std::string& message) {
    requireRepository();

    if (message.empty()) {
        throw std::runtime_error("commit needs a message: minigit commit -m \"<message>\"");
    }

    if (tree_.isStageEmpty()) {
        throw std::runtime_error("nothing to commit. Use minigit add first.");
    }

    const std::vector<std::string> trackedPaths = index_.read();
    const std::vector<std::string> stagedPaths = tree_.stagedPaths();
    const std::string parentId = commits_.latestId();

    std::map<std::string, std::filesystem::path> sources;
    for (const std::string& relativePath : trackedPaths) {
        if (IndexTable::contains(stagedPaths, relativePath)) {
            const std::filesystem::path source = paths_.stageFile(relativePath);
            if (!std::filesystem::is_regular_file(source)) {
                throw std::runtime_error(
                    "Cannot commit " + relativePath +
                    ": staged source file is missing: " + source.string());
            }
            sources.emplace(relativePath, source);
        } else if (!parentId.empty()) {
            const std::filesystem::path source =
                paths_.commitFile(parentId, relativePath);
            if (!std::filesystem::is_regular_file(source)) {
                throw std::runtime_error(
                    "Cannot commit " + relativePath +
                    ": saved source file is missing: " + source.string());
            }
            sources.emplace(relativePath, source);
        } else {
            throw std::runtime_error(
                "Cannot commit " + relativePath +
                ": tracked file is not in the Stage");
        }
    }

    // MR-06: allocate the ID, create the commit, update HEAD, then clear the
    // Stage only after HEAD succeeds.
    const std::string id = commits_.nextId();
    commits_.createCommit(id, message, parentId, sources);
    commits_.setLatest(id);
    tree_.clearStage();
    return id;
}

// MR-7: Return the repository's commits from newest to oldest.
std::vector<Commit> MiniGitRepository::log() const {
    requireRepository();
    return commits_.historyNewestFirst();
}

} // namespace minigit
