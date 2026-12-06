#include "WorkingTree.hpp"

namespace minigit {

// WT-1: Use the repository's existing path and file helpers. Building a
// WorkingTree only stores the references; it never touches the disk.
WorkingTree::WorkingTree(const RepositoryPaths& paths, const FileSystem& files)
    : paths_(paths), files_(files) {}

} // namespace minigit
