#include "CommitStore.hpp"
#include "PathLab.hpp"

#include <cctype>
#include <limits>
#include <stdexcept>
#include <string>

namespace minigit {

// CS-1: Use the repository's existing path and file helpers.
CommitStore::CommitStore(const RepositoryPaths& paths, const FileSystem& files)
    : paths_(paths), files_(files) {}

// CS-4: Return the ID in next-id.txt and save the next one (1, 2, 3, ...).
// Every check runs before anything is written, so a bad file is never changed.
std::string CommitStore::nextId() {
    const auto nextIdFile = paths_.metadataRoot() / "next-id.txt";

    // readFile() throws std::runtime_error if the file is missing.
    std::string text = files_.readFile(nextIdFile);

    // Ignore a trailing newline ("\n" or Windows "\r\n").
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
        text.pop_back();
    }

    if (text.empty()) {
        throw std::runtime_error("next-id.txt is empty: " + nextIdFile.string());
    }
    for (const char c : text) {
        if (!std::isdigit(static_cast<unsigned char>(c))) {
            throw std::runtime_error("next-id.txt must hold a whole number, not \"" +
                                     text + "\"");
        }
    }

    unsigned long long id = 0;
    try {
        id = std::stoull(text);
    } catch (const std::out_of_range&) {
        throw std::runtime_error("next-id.txt holds a number that is too large");
    }
    if (id == 0) {
        throw std::runtime_error("next-id.txt must hold a number of 1 or more");
    }
    // Adding 1 to the largest value would wrap around to 0, so stop here
    // instead, before next-id.txt is changed.
    if (id == std::numeric_limits<unsigned long long>::max()) {
        throw std::runtime_error("next-id.txt has reached the largest possible ID");
    }

    // Save the next ID first, then hand out this one.
    if (!writeTextFile(nextIdFile, std::to_string(id + 1))) {
        throw std::runtime_error("Unable to write next-id.txt: " + nextIdFile.string());
    }
    return std::to_string(id);
}

} // namespace minigit
