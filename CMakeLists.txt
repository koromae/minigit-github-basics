cmake_minimum_required(VERSION 3.20)
project(MiniGitWeek1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# FS-17: Add the file-reading code to the library.
add_library(minigit_paths
    src/PathLab.cpp
    src/RepositoryPaths.cpp
    src/FileSystem.cpp
    src/IndexTable.cpp
    # MR-1: MiniGitRepository, the class that runs each command.
    src/MiniGitRepository.cpp
    src/CommitStore.cpp
    # WT-1: WorkingTree, the class that lists and empties the Stage.
    src/WorkingTree.cpp
    #CLA-1 : CommandLineApp, the class that reads the command line.
    src/CommandLineApp.cpp)
target_include_directories(minigit_paths PUBLIC include)

# BUILD-1: The minigit program. main.cpp is the entry point (CLA-4);
# every class lives in minigit_paths. New class sources (CommandLineApp.cpp,
# IndexTable.cpp, ...) go in the add_library list above, not here.
add_executable(minigit src/main.cpp)
target_link_libraries(minigit PRIVATE minigit_paths)

include(CTest)
if(BUILD_TESTING)
    add_executable(path_lab_tests tests/PathLabTests.cpp)
    target_link_libraries(path_lab_tests PRIVATE minigit_paths)
    add_test(NAME path_lab_tests COMMAND path_lab_tests)

    add_executable(repository_paths_tests tests/RepositoryPathsTests.cpp)
    target_link_libraries(repository_paths_tests PRIVATE minigit_paths)
    add_test(NAME repository_paths_tests COMMAND repository_paths_tests)

    # FS-17: Build and run the file-reading tests.
    add_executable(filesystem_tests tests/FileSystemTests.cpp)
    target_link_libraries(filesystem_tests PRIVATE minigit_paths)
    add_test(NAME filesystem_tests COMMAND filesystem_tests)

    # IT-1: Build and run the IndexTable constructor test.
    add_executable(index_table_tests tests/IndexTableTests.cpp)
    target_link_libraries(index_table_tests PRIVATE minigit_paths)
    add_test(NAME index_table_tests COMMAND index_table_tests)

    # RP-14 (#32) and RP-15 (#34): Build and run the workingFile() and
    # commitFile() tests, so CTest checks them before every push.
    add_executable(working_and_commit_file_tests tests/WorkingAndCommitFileTests.cpp)
    target_link_libraries(working_and_commit_file_tests PRIVATE minigit_paths)
    add_test(NAME working_and_commit_file_tests COMMAND working_and_commit_file_tests)

    # HDR-1: Check that every M2-M5 interface header compiles.
    add_executable(header_compile_tests tests/HeaderCompileTests.cpp)
    target_link_libraries(header_compile_tests PRIVATE minigit_paths)
    add_test(NAME header_compile_tests COMMAND header_compile_tests)

    # MR-1: MiniGitRepository tests. MR-2 to MR-4 add their checks here too.
    add_executable(minigit_repository_tests tests/MiniGitRepositoryTests.cpp)
    target_link_libraries(minigit_repository_tests PRIVATE minigit_paths)
    add_test(NAME minigit_repository_tests COMMAND minigit_repository_tests)

    # CS-1, CS-4 and CS-5 (M4): CommitStore unit tests.
    add_executable(commit_store_tests tests/CommitStoreTests.cpp)
    target_link_libraries(commit_store_tests PRIVATE minigit_paths)
    add_test(NAME commit_store_tests COMMAND commit_store_tests)

    # WT-1, WT-3, WT-4 and WT-5 (M4): WorkingTree unit tests.
    add_executable(working_tree_tests tests/WorkingTreeTests.cpp)
    target_link_libraries(working_tree_tests PRIVATE minigit_paths)
    add_test(NAME working_tree_tests COMMAND working_tree_tests)

    # CLA-1: CommandLineApp tests. CLA-2 and CLA-3 add their checks here too.
    add_executable(command_line_app_tests tests/CommandLineAppTests.cpp)
    target_link_libraries(command_line_app_tests PRIVATE minigit_paths)
    add_test(NAME command_line_app_tests COMMAND command_line_app_tests)

    # TEST-1: Integration test for the minigit init command.
    add_executable(init_integration_tests tests/InitIntegrationTests.cpp)
    add_test(NAME init_integration_tests
             COMMAND init_integration_tests $<TARGET_FILE:minigit>)

    # TEST-2: Integration test for the minigit add command.
    add_executable(add_integration_tests tests/AddIntegrationTests.cpp)
    add_test(NAME add_integration_tests
             COMMAND add_integration_tests $<TARGET_FILE:minigit>)

    # TEST-3: Integration test for the minigit commit command.
    add_executable(commit_integration_tests tests/CommitIntegrationTests.cpp)
    add_test(NAME commit_integration_tests
             COMMAND commit_integration_tests $<TARGET_FILE:minigit>)

    # TEST-4: Integration test for the minigit log command.
    add_executable(log_integration_tests tests/LogIntegrationTests.cpp)
    add_test(NAME log_integration_tests
             COMMAND log_integration_tests $<TARGET_FILE:minigit>)
endif()
