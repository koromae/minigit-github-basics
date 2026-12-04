#include "CommitStore.hpp"
#include "PathLab.hpp"

#include <stdexcept>
#include <unordered_set>

namespace minigit {

// CS-1: Use the repository's existing path and file helpers.
CommitStore::CommitStore(const RepositoryPaths& paths, const FileSystem& files)
    : paths_(paths), files_(files) {}

// CS-2: Read the latest commit ID from HEAD.
std::string CommitStore::latestId() const {
    return files_.readFile(paths_.headFile());
}

// CS-3: Replace the ID stored in HEAD.
void CommitStore::setLatest(const std::string& id) const {
    if (!writeTextFile(paths_.headFile(), id)) {
        throw std::runtime_error("Unable to write HEAD");
    }
}

// CS-6: Start at HEAD and follow the parent IDs back to the first commit.
std::vector<Commit> CommitStore::historyNewestFirst() const {
    std::vector<Commit> history;
    std::unordered_set<std::string> visited;
    std::string id = latestId();

    while (!id.empty()) {
        if (id.find_first_not_of("0123456789") != std::string::npos) {
            throw std::runtime_error("Invalid commit ID in history");
        }

        // Stop if a bad parent link leads back to a commit we already read.
        if (!visited.insert(id).second) {
            throw std::runtime_error("Cycle in commit history at " + id);
        }

        const auto directory = paths_.commitDirectory(id);
        Commit commit;
        commit.id = id;
        commit.message = files_.readFile(directory / "message.txt");
        commit.parentId = files_.readFile(directory / "parent.txt");
        commit.time = files_.readFile(directory / "time.txt");
        history.push_back(commit);

        id = commit.parentId;
    }

    return history;
}

} // namespace minigit