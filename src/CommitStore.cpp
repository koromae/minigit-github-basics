#include "CommitStore.hpp"
#include "PathLab.hpp"
#include <stdexcept>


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
} 
// namespace minigit
