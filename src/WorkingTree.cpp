#include "WorkingTree.hpp"

#include <algorithm>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

namespace minigit {

// WT-1: Use the repository's existing path and file helpers. Building a
// WorkingTree only stores the references; it never touches the disk.
WorkingTree::WorkingTree(const RepositoryPaths& paths, const FileSystem& files)
    : paths_(paths), files_(files) {}

// WT-3: Every file inside .minigit/stage/, as a relative path with '/'
// separators (the same form index.txt uses), sorted. Folders are not listed.
// Only reads the disk; changes nothing.
std::vector<std::string> WorkingTree::stagedPaths() const {
    namespace fs = std::filesystem;
    const fs::path stageRoot = paths_.metadataRoot() / "stage";

    if (!fs::is_directory(stageRoot)) {
        throw std::runtime_error("Stage folder is missing: " + stageRoot.string());
    }

    std::vector<std::string> result;
    std::error_code error;
    for (fs::recursive_directory_iterator it(stageRoot, error), end;
         !error && it != end; it.increment(error)) {
        if (it->is_regular_file(error)) {
            // generic_string() uses '/' on every platform, even Windows.
            result.push_back(it->path().lexically_relative(stageRoot).generic_string());
        }
    }
    if (error) {
        throw std::runtime_error("Unable to read the Stage: " + error.message());
    }

    std::sort(result.begin(), result.end());
    return result;
}

// WT-4: True if no file is staged. A stage/ that holds only empty folders
// counts as empty, because there is nothing to commit.
bool WorkingTree::isStageEmpty() const {
    return stagedPaths().empty();
}

// WT-5: Remove every file and sub-folder inside .minigit/stage/, keeping the
// stage/ folder itself so the repository stays valid. Nothing outside stage/
// is touched. MR-6 calls this last, only after HEAD has been updated.
void WorkingTree::clearStage() const {
    namespace fs = std::filesystem;
    const fs::path stageRoot = paths_.metadataRoot() / "stage";

    if (!fs::is_directory(stageRoot)) {
        throw std::runtime_error("Stage folder is missing: " + stageRoot.string());
    }

    // List the entries first, then remove them: removing while still looping
    // over the same folder is not reliable on every platform.
    std::vector<fs::path> entries;
    std::error_code error;
    for (fs::directory_iterator it(stageRoot, error), end;
         !error && it != end; it.increment(error)) {
        entries.push_back(it->path());
    }
    if (error) {
        throw std::runtime_error("Unable to read the Stage: " + error.message());
    }

    for (const fs::path& entry : entries) {
        fs::remove_all(entry, error);   // a file, or a folder and its contents
        if (error) {
            throw std::runtime_error("Unable to remove " + entry.string() +
                                     " from the Stage: " + error.message());
        }
    }
}

} // namespace minigit
