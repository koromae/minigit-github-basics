// TEST-4: Integration test for the minigit log command (milestone M4).
// Runs the real minigit program in a temporary project for every log case
// in the M4 design, and checks that log only reads.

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
                ("minigit-test-4-" + name + "-" +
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

bool contains(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

// Every file and folder inside .minigit with its exact content, so a case
// can prove it changed nothing.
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
    check(contains(result.err, expectedError),
          name + " should say: " + expectedError);
    check(result.out.empty(), name + " should print nothing to standard output");
    check(snapshot(metadata) == before, name + " should change nothing in .minigit");
}

// Writes a file, adds it and commits it. Every step must succeed.
void makeCommit(const fs::path& executable,
                const fs::path& project,
                const std::string& file,
                const std::string& content,
                const std::string& message)
{
    writeFile(project / file, content);
    check(runMinigit(executable, project, "add " + file).succeeded,
          "add " + file + " should succeed before committing " + message);
    check(runMinigit(executable, project,
                     "commit -m \"" + message + "\"").succeeded,
          "commit -m \"" + message + "\" should succeed");
}

} // namespace

int main(int argc, char* argv[])
{
    if (argc != 2) {
        std::cerr << "Usage: log_integration_tests <minigit executable>\n";
        return 1;
    }

    const fs::path executable = fs::absolute(argv[1]);

    // Not a repository: log fails and creates nothing.
    {
        TestDirectory outside("outside");
        const Result result = runMinigit(executable, outside.path(), "log");
        check(!result.succeeded, "log outside a repository should fail");
        check(startsWith(result.err, "Error: "),
              "log outside a repository should print Error:");
        check(result.out.empty(),
              "log outside a repository should print nothing to standard output");
        check(fs::is_empty(outside.path()),
              "log outside a repository should create nothing");
    }

    TestDirectory project("project");
    const fs::path& root = project.path();
    const fs::path metadata = root / ".minigit";

    check(runMinigit(executable, root, "init").succeeded, "init should succeed");

    // New repository, no commits yet.
    {
        const auto before = snapshot(metadata);
        const Result result = runMinigit(executable, root, "log");
        check(result.succeeded, "log with no commits should succeed");
        check(result.out == "No commits yet\n",
              "log with no commits should print No commits yet");
        check(result.err.empty(), "log with no commits should print no error");
        check(snapshot(metadata) == before,
              "log with no commits should change nothing in .minigit");
    }

    // One commit: ID, date and message are shown.
    makeCommit(executable, root, "a.txt", "version one\n", "one");
    {
        const Result result = runMinigit(executable, root, "log");
        check(result.succeeded, "log after one commit should succeed");
        check(contains(result.out, "commit 1"), "log should show commit 1");
        check(contains(result.out, "Date:"), "log should show the date");
        check(contains(result.out, "one"), "log should show the message one");
        check(result.err.empty(), "log after one commit should print no error");
    }

    // Three commits: newest first, parent chain followed to the first.
    makeCommit(executable, root, "a.txt", "version two\n", "two");
    makeCommit(executable, root, "b.txt", "other file\n", "three");
    {
        const Result result = runMinigit(executable, root, "log");
        const std::size_t third = result.out.find("commit 3");
        const std::size_t second = result.out.find("commit 2");
        const std::size_t first = result.out.find("commit 1");

        check(result.succeeded, "log after three commits should succeed");
        check(third != std::string::npos && second != std::string::npos &&
                  first != std::string::npos,
              "log should show commits 3, 2 and 1");
        check(third < second && second < first,
              "log should show the newest commit first");
        check(contains(result.out, "three") && contains(result.out, "two") &&
                  contains(result.out, "one"),
              "log should show all three messages");
    }

    // A message with spaces and punctuation is shown as typed.
    makeCommit(executable, root, "c.txt", "text\n",
               "Fix bug #12: handle empty files (urgent)");
    {
        const Result result = runMinigit(executable, root, "log");
        check(contains(result.out, "Fix bug #12: handle empty files (urgent)"),
              "log should show a message with spaces and punctuation as typed");
        check(contains(result.out, "commit 4"), "log should show commit 4");
    }

    // A failed commit (empty Stage) leaves the history as it was.
    {
        const std::string before = runMinigit(executable, root, "log").out;
        const Result failed =
            runMinigit(executable, root, "commit -m \"nothing here\"");
        check(!failed.succeeded, "commit with an empty Stage should fail");

        const Result result = runMinigit(executable, root, "log");
        check(result.out == before,
              "log should be the same after a failed commit");
        check(!contains(result.out, "commit 5"),
              "a failed commit should not appear in log");
        check(!contains(result.out, "nothing here"),
              "the message of a failed commit should not appear in log");
    }

    // log only reads: running it changes nothing and gives the same output.
    {
        const auto before = snapshot(metadata);
        const Result first = runMinigit(executable, root, "log");
        const Result second = runMinigit(executable, root, "log");
        check(first.succeeded && second.succeeded, "log should succeed twice");
        check(first.out == second.out, "log twice should print the same output");
        check(snapshot(metadata) == before, "log should change nothing in .minigit");
    }

    // Extra arguments are an error and change nothing.
    checkRejected(executable, root, "log extra", "log takes no arguments");
    checkRejected(executable, root, "log --all", "log takes no arguments");

    if (failures > 0) {
        std::cerr << failures << " log integration check(s) failed\n";
        return 1;
    }
    std::cout << "All log integration tests passed\n";
    return 0;
}