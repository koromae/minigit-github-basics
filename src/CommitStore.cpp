#include "CommitStore.hpp"

namespace minigit {

// CS-1: Use the repository's existing path and file helpers.
CommitStore::CommitStore(const RepositoryPaths& paths, const FileSystem& files)
    : paths_(paths), files_(files) {}

} // namespace minigit