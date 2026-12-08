// TEST-3: Add integration test for minigit commit.

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <regex>
#include <string>

namespace fs = std::filesystem;

namespace {

int failures = 0;

void check(bool condition, const std::string& message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
        ++failures;
    }
}

class TestDirectory {
public:
    explicit TestDirectory(const std::string& name)
        : path_(fs::temp_directory_path() /
                ("minigit-test-3-" + name + "-" +
                 std::to_string(std::chrono::steady_clock::now()
                                    .time_since_epoch()
                                    .count())))
    {
        fs::create_directories(path_);
    }

    ~TestDirectory()
    {
        std::error_code error;
        fs::remove_all(path_, error);
    }

    const fs::path& path() const { return path_; }

private:
    fs::path path_;
};

class CurrentFolder {
public:
    explicit CurrentFolder(const fs::path& folder)
        : original_(fs::current_path())
    {
        fs::current_path(folder);
    }

    ~CurrentFolder()
    {
        std::error_code error;
        fs::current_path(original_, error);
    }

private:
    fs::path original_;
};

std::string readBytes(const fs::path& file)
{
    std::ifstream input(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input),
                       std::istreambuf_iterator<char>());
}

std::string readOutput(const fs::path& file)
{
    std::ifstream input(file);
    return std::string(std::istreambuf_iterator<char>(input),
                       std::istreambuf_iterator<char>());
}

void writeFile(const fs::path& file, const std::string& text)
{
    fs::create_directories(file.parent_path());
    std::ofstream output(file, std::ios::binary | std::ios::trunc);
    output << text;
}

struct Result {
    bool succeeded;
    std::string out;
    std::string err;
};

Result runMinigit(const fs::path& executable,
                  const fs::path& project,
                  const std::string& arguments)
{
    static TestDirectory outputs("output");
    const fs::path outFile = outputs.path() / "stdout.txt";
    const fs::path errFile = outputs.path() / "stderr.txt";

    std::string command = "\"" + executable.string() + "\"";
    if (!arguments.empty()) {
        command += " " + arguments;
    }
    command += " > \"" + outFile.string() + "\"";
    command += " 2> \"" + errFile.string() + "\"";
#ifdef _WIN32
    command = "\"" + command + "\"";
#endif

    int code = 0;
    {
        CurrentFolder inProject(project);
        code = std::system(command.c_str());
    }
    return Result{code == 0, readOutput(outFile), readOutput(errFile)};
}

bool startsWithError(const Result& result)
{
    return result.err.rfind("Error: ", 0) == 0;
}

} // namespace

int main(int argc, char* argv[])
{
    if (argc != 2) {
        std::cerr << "Usage: commit_integration_tests <minigit executable>\n";
        return 1;
    }

    const fs::path executable = fs::absolute(argv[1]);
    TestDirectory project("project");
    const fs::path& root = project.path();
    const fs::path metadata = root / ".minigit";
    const fs::path stage = metadata / "stage";
    const fs::path head = metadata / "HEAD";
    const fs::path index = metadata / "index.txt";

    writeFile(root / "a.txt", "a1\n");
    writeFile(root / "b.txt", "b1\n");

    // TEST-3: Commit outside a repository fails and creates no metadata.
    {
        const Result result =
            runMinigit(executable, root, "commit -m \"outside\"");
        check(!result.succeeded,
              "commit outside a repository should fail");
        check(startsWithError(result),
              "commit outside a repository should print Error:");
        check(!fs::exists(metadata),
              "commit outside a repository should create nothing");
    }

    // TEST-3: Init and add must continue to work.
    check(runMinigit(executable, root, "init").succeeded,
          "init should still work");
    check(runMinigit(executable, root, "add a.txt").succeeded,
          "add should still work before commit");

    const fs::path nextId = metadata / "next-id.txt";
    const std::regex timeFormat(R"(\d{4}-\d{2}-\d{2} \d{2}:\d{2}:\d{2})");

    // TEST-3: First commit checks the snapshot, HEAD, parent, message, time,
    // index copy, next ID, and Stage.
    {
        const Result result =
            runMinigit(executable, root, "commit -m \"first commit\"");
        check(result.succeeded, "first commit should succeed");
        check(result.out == "Committed 1\n",
              "first commit should print Committed 1");
        check(result.err.empty(), "first commit should print no error");
        check(readBytes(head) == "1",
              "HEAD should be 1 after the first commit");
        check(readBytes(metadata / "commits" / "1" / "parent.txt").empty(),
              "the first commit should have an empty parent");
        check(readBytes(metadata / "commits" / "1" / "message.txt") ==
                  "first commit",
              "the first commit should save its message");
        check(readBytes(metadata / "commits" / "1" / "files" / "a.txt") ==
                  "a1\n",
              "the first commit should save a.txt");
        check(std::regex_match(readBytes(metadata / "commits" / "1" / "time.txt"),
                               timeFormat),
              "the first commit should save its time as YYYY-MM-DD HH:MM:SS");
        check(readBytes(metadata / "commits" / "1" / "index.txt") == "a.txt\n",
              "the first commit should save a copy of the index");
        check(readBytes(nextId) == "2",
              "next-id.txt should be 2 after the first commit");
        check(readBytes(index) == "a.txt\n",
              "commit should leave the index unchanged");
        check(!fs::exists(stage / "a.txt"),
              "commit should clear the staged file");
        check(fs::is_empty(stage),
              "commit should empty the Stage");
    }

    // TEST-3: Second commit adds b.txt and copies unchanged a.txt from commit 1.
    check(runMinigit(executable, root, "add b.txt").succeeded,
          "add b.txt for the second commit should succeed");
    {
        const Result result =
            runMinigit(executable, root, "commit -m \"second commit\"");
        check(result.succeeded, "second commit should succeed");
        check(result.out == "Committed 2\n",
              "second commit should print Committed 2");
        check(readBytes(head) == "2",
              "HEAD should be 2");
        check(readBytes(metadata / "commits" / "2" / "parent.txt") == "1",
              "the second commit should point to commit 1");
        check(readBytes(metadata / "commits" / "2" / "files" / "a.txt") ==
                  "a1\n",
              "unchanged a.txt should be copied from commit 1");
        check(readBytes(metadata / "commits" / "2" / "files" / "b.txt") ==
                  "b1\n",
              "b.txt should come from the Stage");
        check(std::regex_match(readBytes(metadata / "commits" / "2" / "time.txt"),
                               timeFormat),
              "the second commit should save its time");
        check(readBytes(metadata / "commits" / "2" / "index.txt") ==
                  "a.txt\nb.txt\n",
              "the second commit's index copy should list a.txt and b.txt");
        check(readBytes(nextId) == "3",
              "next-id.txt should be 3 after the second commit");
        check(fs::is_empty(stage),
              "second commit should empty the Stage");
    }

    // TEST-3: Unstaged working-tree changes are not saved.
    writeFile(root / "a.txt", "a2 staged\n");
    check(runMinigit(executable, root, "add a.txt").succeeded,
          "add a.txt before changing it unstaged should succeed");
    writeFile(root / "a.txt", "a3 unstaged\n");
    {
        const Result result =
            runMinigit(executable, root, "commit -m \"third commit\"");
        check(result.succeeded, "third commit should succeed");
        check(readBytes(metadata / "commits" / "3" / "files" / "a.txt") ==
                  "a2 staged\n",
              "the commit should save the staged copy");
        check(readBytes(root / "a.txt") == "a3 unstaged\n",
              "commit should not change the unstaged working file");
        check(fs::is_empty(stage),
              "third commit should empty the Stage");
    }

    // TEST-3: Missing messages and an empty Stage are rejected without changing HEAD.
    {
        const Result result = runMinigit(executable, root, "commit");
        check(!result.succeeded, "commit without -m should fail");
        check(startsWithError(result),
              "commit without -m should print Error:");
        check(readBytes(head) == "3",
              "a missing message should not change HEAD");
    }
    {
        const Result result =
            runMinigit(executable, root, "commit -m \"\"");
        check(!result.succeeded,
              "commit with an empty message should fail");
        check(startsWithError(result),
              "an empty message should print Error:");
        check(readBytes(head) == "3",
              "an empty message should not change HEAD");
    }
    {
        const Result result =
            runMinigit(executable, root, "commit -m \"empty stage\"");
        check(!result.succeeded,
              "commit with an empty Stage should fail");
        check(startsWithError(result),
              "an empty Stage should print Error:");
        check(result.err.find("nothing to commit") != std::string::npos,
              "an empty Stage should say nothing to commit");
        check(readBytes(head) == "3",
              "an empty Stage should not change HEAD");
        check(!fs::exists(metadata / "commits" / "4"),
              "an empty Stage should not create commit 4");
    }

    if (failures > 0) {
        std::cerr << failures << " commit integration check(s) failed\n";
        return 1;
    }
    std::cout << "All commit integration tests passed\n";
    return 0;
}
