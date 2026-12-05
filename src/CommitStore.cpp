#include "CommitStore.hpp"
#include "PathLab.hpp"

#include <stdexcept>
#include <unordered_set>
#include <cctype>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace minigit {

namespace {

// CS-5: The current local time as "YYYY-MM-DD HH:MM:SS", for time.txt.
std::string currentLocalTime() {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);   // Windows version of the safe call
#else
    localtime_r(&now, &local);   // macOS and Linux version
#endif
    std::ostringstream text;
    text << std::put_time(&local, "%Y-%m-%d %H:%M:%S");
    return text.str();
}

// CS-5: Write one text file of a commit, reporting any failure.
void writeCommitFile(const std::filesystem::path& file, const std::string& text) {
    if (!writeTextFile(file, text)) {
        throw std::runtime_error("Unable to write commit file: " + file.string());
    }
}

} // namespace

// CS-1: Use the repository's existing path and file helpers.
CommitStore::CommitStore(const RepositoryPaths& paths, const FileSystem& files)
    : paths_(paths), files_(files) {}
// CS-2: Read the latest commit ID from HEAD.
std::string CommitStore::latestId() const {
    std::string id = files_.readFile(paths_.headFile());
    while (!id.empty() && (id.back() == '\n' || id.back() == '\r')) {
        id.pop_back();
    }
    return id;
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

// CS-5: Create commits/<id>/ with files/, message.txt, parent.txt, time.txt
// and index.txt. Everything is checked before the folder is created, and if a
// step fails part-way the folder is removed, so a half-written commit never stays.
void CommitStore::createCommit(
    const std::string& id,
    const std::string& message,
    const std::string& parentId,
    const std::map<std::string, std::filesystem::path>& sources) const {
    namespace fs = std::filesystem;

    // checkpointDirectory() throws std::invalid_argument for an empty ID.
    const fs::path commitDirectory = paths_.checkpointDirectory(id);
    if (fs::exists(commitDirectory)) {
        throw std::runtime_error("Commit " + id + " already exists");
    }

    // Check every source and work out every target before creating anything.
    // commitFile() throws std::invalid_argument for an empty or absolute path.
    std::vector<std::pair<fs::path, fs::path>> copies;
    std::string indexText;
    for (const auto& [relativePath, source] : sources) {
        if (!fs::is_regular_file(source)) {
            throw std::runtime_error("Cannot save " + relativePath +
                                     ": source file is missing: " + source.string());
        }
        copies.emplace_back(source, paths_.commitFile(id, relativePath));
        indexText += relativePath + "\n";   // std::map keeps the paths sorted
    }

    try {
        // files/ is created even when there is nothing to copy.
        fs::create_directories(commitDirectory / "files");

        for (const auto& [source, target] : copies) {
            files_.copy(source, target);   // creates sub-folders like docs/
        }

        writeCommitFile(commitDirectory / "message.txt", message);
        writeCommitFile(commitDirectory / "parent.txt", parentId);
        writeCommitFile(commitDirectory / "time.txt", currentLocalTime());
        writeCommitFile(commitDirectory / "index.txt", indexText);
    } catch (...) {
        std::error_code ignored;
        fs::remove_all(commitDirectory, ignored);
        throw;
    }
}
}// namespace minigit
