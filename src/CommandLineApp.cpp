#include "CommandLineApp.hpp"

#include <exception>

namespace minigit {

namespace {

void printUsage(std::ostream& err)
{
    err << "Usage: minigit <command>\n"
        << "Commands: init, add, commit, log, status\n";
}

} // namespace

CommandLineApp::CommandLineApp(const std::filesystem::path& projectRoot,
                               std::ostream& out,
                               std::ostream& err)
    : repo_(projectRoot), out_(out), err_(err)
{
}

int CommandLineApp::run(const std::vector<std::string>& args)
{
    if (args.empty()) {
        err_ << "Error: no command given\n";
        printUsage(err_);
        return 1;
    }

    const std::string& command = args[0];

    try {
        if (command == "init") {
            if (args.size() > 1) {
                err_ << "Error: init takes no arguments\n";
                return 1;
            }

            const bool created = repo_.initialize();
            const std::string metadata = repo_.paths().metadataRoot().string();

            if (created) {
                out_ << "Initialized empty MiniGit repository in "
                     << metadata << "\n";
            } else {
                out_ << "MiniGit repository already exists in "
                     << metadata << "\n";
            }
            return 0;
        }

        if (command == "add") {
            repo_.requireRepository();   // throws outside a valid repository

            if (args.size() < 2) {
                err_ << "Error: add needs a file name\n";
                return 1;
            }
            if (args.size() > 2) {
                err_ << "Error: add takes exactly one file name\n";
                return 1;
            }

            // addFile() returns the clean path, e.g. "notes.txt" for "./notes.txt".
            const std::string added = repo_.addFile(args[1]);
            out_ << "Added " << added << "\n";
            return 0;
        }

               if (command == "commit") {
            repo_.requireRepository();   // throws outside a valid repository

            // Expected form: commit -m "<message>"
            if (args.size() < 2 || args[1] != "-m") {
                err_ << "Error: commit needs -m \"<message>\"\n";
                return 1;
            }
            if (args.size() < 3) {
                err_ << "Error: commit needs a message after -m\n";
                return 1;
            }
            if (args.size() > 3) {
                err_ << "Error: commit takes one message; put it in quotes\n";
                return 1;
            }

            // commit() throws on an empty message or an empty Stage.
            const std::string id = repo_.commit(args[2]);
            out_ << "Committed " << id << "\n";
            return 0;
        }

        if (command == "log") {
            repo_.requireRepository();   // throws outside a valid repository

            if (args.size() > 1) {
                err_ << "Error: log takes no arguments\n";
                return 1;
            }

            const std::vector<Commit> commits = repo_.log();
            if (commits.empty()) {
                out_ << "No commits yet\n";
                return 0;
            }

            for (const Commit& commit : commits) {
                out_ << "commit " << commit.id << "\n"
                     << "Date: " << commit.time << "\n"
                     << "    " << commit.message << "\n\n";
            }
            return 0;
        }

        if (command == "status") {
            repo_.requireRepository();   // throws outside a valid repository
            err_ << "Error: status is not implemented yet\n";
            return 1;
        }

        err_ << "Error: unknown command " << command << "\n";
        printUsage(err_);
        return 1;
    }
    catch (const std::exception& e) {
        err_ << "Error: " << e.what() << "\n";
        return 1;
    }
}

} // namespace minigit