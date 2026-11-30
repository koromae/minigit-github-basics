// TEST-2: Integration test for the minigit add command (milestone M3).
// Runs the real minigit program in a temporary project for every add case in
// the M3 design, and checks that init and the other commands still behave.

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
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

// A fresh, empty folder that is removed when the test ends.
class TestDirectory {
public:
    explicit TestDirectory(const std::string& name)
        : path_(fs::temp_directory_path() /
                ("minigit-test-2-" + name + "-" +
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

    const fs::path& path() const
    {
        return path_;
    }

private:
    fs::path path_;
};

// Runs code in another folder and always returns to the original one.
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

// Exact bytes of a file (binary mode), or "" if it does not exist.
std::string readBytes(const fs::path& file)
{
    std::ifstream input(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input),
                       std::istreambuf_iterator<char>());
}

// Program output (text mode, so Windows "\r\n" reads as "\n").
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

// What one run of minigit did.
struct Result {
    bool succeeded;     // exit code 0 (only "0 or not 0" is portable)
    std::string out;    // standard output
    std::string err;    // error output
};

// Runs minigit with the given arguments inside project. Output goes to files
// in a separate folder, so nothing extra appears in the project.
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
    // cmd.exe strips the first and last quote when a command has more than
    // two, so wrap the whole command once more to keep the inner quotes.
    command = "\"" + command + "\"";
#endif

    int code = 0;
    {
        CurrentFolder inProject(project);
        code = std::system(command.c_str());
    }
    return Result{code == 0, readOutput(outFile), readOutput(errFile)};
}

bool startsWith(const std::string& text, const std::string& prefix)
{
    return text.rfind(prefix, 0) == 0;
}

// Every file and folder inside .minigit with its exact content, so an error
// case can prove it changed nothing.
std::map<std::string, std::string> snapshot(const fs::path& metadata)
{
    std::map<std::string, std::string> items;
    for (const auto& entry : fs::recursive_directory_iterator(metadata)) {
        const std::string name =
            fs::relative(entry.path(), metadata).generic_string();
        items[name] = entry.is_directory() ? "<folder>" : readBytes(entry.path());
    }
    return items;
}

// An error case: fails, prints "Error: ..." and nothing else, changes nothing.
void checkRejected(const fs::path& executable,
                   const fs::path& project,
                   const std::string& arguments,
                   const std::string& expectedError)
{
    const fs::path metadata = project / ".minigit";
    const auto before = snapshot(metadata);

    const Result result = runMinigit(executable, project, arguments);
    const std::string name = "minigit " + arguments;

    check(!result.succeeded, name + " should fail");
    check(startsWith(result.err, "Error: "), name + " should print Error:");
    check(result.err.find(expectedError) != std::string::npos,
          name + " should say: " + expectedError);
    check(result.out.empty(), name + " should print nothing to standard output");
    check(snapshot(metadata) == before, name + " should change nothing in .minigit");
}

} // namespace

int main(int argc, char* argv[])
{
    if (argc != 2) {
        std::cerr << "Usage: add_integration_tests <minigit executable>\n";
        return 1;
    }

    const fs::path executable = fs::absolute(argv[1]);
    TestDirectory project("project");
    const fs::path& root = project.path();
    const fs::path stage = root / ".minigit" / "stage";
    const fs::path index = root / ".minigit" / "index.txt";

    writeFile(root / "notes.txt", "first version\n");
    writeFile(root / "docs" / "a.txt", "nested file\n");

    // Not a repository: add fails and creates nothing.
    {
        const Result result = runMinigit(executable, root, "add notes.txt");
        check(!result.succeeded, "add outside a repository should fail");
        check(startsWith(result.err, "Error: "),
              "add outside a repository should print Error:");
        check(!fs::exists(root / ".minigit"),
              "add outside a repository should not create .minigit");
    }

    check(runMinigit(executable, root, "init").succeeded, "init should succeed");

    // New file: staged copy made, path added to the index, message printed.
    {
        const Result result = runMinigit(executable, root, "add notes.txt");
        check(result.succeeded, "add notes.txt should succeed");
        check(result.out == "Added notes.txt\n",
              "add notes.txt should print Added notes.txt");
        check(result.err.empty(), "add notes.txt should print no error");
        check(readBytes(stage / "notes.txt") == "first version\n",
              "notes.txt should be copied into the Stage");
        check(readBytes(index) == "notes.txt\n",
              "notes.txt should be added to the index");
        check(readBytes(root / "notes.txt") == "first version\n",
              "add should not change the original file");
    }

    // Same file added again: still one index entry, same staged content.
    {
        const Result result = runMinigit(executable, root, "add notes.txt");
        check(result.succeeded, "adding notes.txt again should succeed");
        check(readBytes(index) == "notes.txt\n",
              "adding notes.txt again should not duplicate the index entry");
        check(readBytes(stage / "notes.txt") == "first version\n",
              "adding notes.txt again should keep the same staged content");
    }

    // Changed file added again: the staged copy gets the new content.
    {
        writeFile(root / "notes.txt", "second version\n");
        const Result result = runMinigit(executable, root, "add notes.txt");
        check(result.succeeded, "adding a changed notes.txt should succeed");
        check(readBytes(stage / "notes.txt") == "second version\n",
              "the staged copy should be replaced with the new content");
        check(readBytes(index) == "notes.txt\n",
              "adding a changed file should leave the index unchanged");
    }

    // File in a subfolder: same relative path in the Stage, "/" in the index,
    // index kept sorted.
    {
        const Result result = runMinigit(executable, root, "add docs/a.txt");
        check(result.succeeded, "add docs/a.txt should succeed");
        check(result.out == "Added docs/a.txt\n",
              "add docs/a.txt should print Added docs/a.txt");
        check(readBytes(stage / "docs" / "a.txt") == "nested file\n",
              "docs/a.txt should be staged at stage/docs/a.txt");
        check(readBytes(index) == "docs/a.txt\nnotes.txt\n",
              "the index should list docs/a.txt and notes.txt, sorted, with /");
    }

    // Messy path: cleaned before it is used and printed.
    {
        const Result result = runMinigit(executable, root, "add ./notes.txt");
        check(result.succeeded, "add ./notes.txt should succeed");
        check(result.out == "Added notes.txt\n",
              "add ./notes.txt should print the clean path notes.txt");
        check(readBytes(index) == "docs/a.txt\nnotes.txt\n",
              "add ./notes.txt should not add a second entry");
    }

    // Every error case fails with "Error:" and changes nothing in .minigit.
    checkRejected(executable, root, "add", "add needs a file name");
    checkRejected(executable, root, "add notes.txt docs/a.txt", "one file name");
    checkRejected(executable, root, "add missing.txt", "File does not exist");
    checkRejected(executable, root, "add docs", "Cannot add a folder");
    checkRejected(executable, root, "add ../secret.txt", "within the project");
    checkRejected(executable, root,
                  "add \"" + (root / "notes.txt").string() + "\"",
                  "must be relative");
    checkRejected(executable, root, "add .minigit/HEAD", "repository metadata");

    // init still works and leaves the staged work alone.
    {
        const Result result = runMinigit(executable, root, "init");
        check(result.succeeded, "init in an existing repository should succeed");
        check(readBytes(index) == "docs/a.txt\nnotes.txt\n",
              "init should not change the index");
        check(readBytes(stage / "notes.txt") == "second version\n",
              "init should not change the Stage");
    }

    // The M4/M5 commands are still not implemented.
    {
        const Result result = runMinigit(executable, root, "status");
        check(!result.succeeded, "status should still fail in M3");
        check(startsWith(result.err, "Error: "), "status should print Error:");
    }

    if (failures > 0) {
        std::cerr << failures << " add integration check(s) failed\n";
        return 1;
    }
    std::cout << "All add integration tests passed\n";
    return 0;
}
