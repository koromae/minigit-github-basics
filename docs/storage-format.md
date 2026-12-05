# MiniGit storage format

Everything MiniGit stores lives in `.minigit/` at the project root. `status` and `log` only read these files; they never change anything.

## Layout

```
.minigit/
├── HEAD               ID of the latest commit, empty if there is none
├── index.txt          tracked paths, one per line, sorted
├── next-id.txt        ID the next commit will get
├── stage/             copies of the files chosen by add
└── commits/
    └── <id>/
        ├── files/         saved copy of every tracked file
        ├── message.txt    the commit message, exactly as typed
        ├── parent.txt     ID of the previous commit, empty for the first
        ├── time.txt       when the commit was made
        └── index.txt      tracked paths at that commit
```

## Every file and folder

| Path | Type | What it holds | Created by | Changed by |
| --- | --- | --- | --- | --- |
| `.minigit/` | Folder | All repository data | `init` | — |
| `.minigit/HEAD` | File | ID of the latest commit, empty if there is none | `init` (empty) | `commit` |
| `.minigit/index.txt` | File | Tracked relative paths, one per line, sorted | `init` (empty) | `add` |
| `.minigit/next-id.txt` | File | ID the next commit will get | `init` (`1`) | `commit` |
| `.minigit/stage/` | Folder | Copies of the files chosen by `add`, at their relative paths | `init` (empty) | `add` copies in, `commit` clears it |
| `.minigit/commits/` | Folder | One folder per commit | `init` (empty) | `commit` |
| `.minigit/commits/<id>/files/` | Folder | Saved copy of every tracked file at that commit | `commit` | never |
| `.minigit/commits/<id>/message.txt` | File | The commit message, exactly as typed | `commit` | never |
| `.minigit/commits/<id>/parent.txt` | File | ID of the previous commit, empty for the first | `commit` | never |
| `.minigit/commits/<id>/time.txt` | File | When the commit was made | `commit` | never |
| `.minigit/commits/<id>/index.txt` | File | Tracked paths at that commit | `commit` | never |

## Rules

- `init` creates `.minigit/`, `stage/`, `commits/`, an empty `HEAD`, an empty `index.txt` and `next-id.txt` containing `1`.
- Running `init` in a folder that is already a valid repository prints a message and changes nothing.
- Running `init` when `.minigit/` exists but a part is missing (a damaged repository) prints `Error: ...`, exits 1 and changes nothing. MiniGit never repairs a damaged repository.
- A folder is a valid repository only if `.minigit/`, `stage/`, `commits/`, `HEAD`, `index.txt` and `next-id.txt` all exist.
- Commit IDs are whole numbers written as text: `1`, `2`, `3`, ...
- Files inside a commit are never changed after the commit is created.

## Stage and index rules

- `stage/` holds copies of the files added by `add`.
- `add` copies the file into `stage/` and keeps the same folder names and relative path. For example, `add src/main.cpp` saves `.minigit/stage/src/main.cpp`.
- Adding the same file again replaces the old copy with the new one.
- `add` never changes the original file.
- `index.txt` holds the relative paths of the added files, one path per line.
- Each path in `index.txt` ends with a new line.
- Paths in `index.txt` are in A to Z order, and the same path never appears more than once.
- Paths use `/` between folder names, for example `README.md`, `src/main.cpp`, `src/test.cpp`.
- When reading `index.txt`, empty lines are ignored and a `\r` at the end of a path is removed.
- An empty `index.txt` means there are no paths to read.
- `add` checks the file before saving anything. If a check fails, MiniGit prints `Error: ...`, exits 1 and changes neither `stage/` nor `index.txt`.

## Commit rules

`minigit commit -m "<message>"` saves a full snapshot of every tracked file.

- Every check runs before anything is written. `commit` fails if the folder is not a valid repository, if the message is missing or empty, or if the Stage is empty (nothing was added).
- The tracked paths come from `index.txt`.
- For each tracked path, the saved copy comes from `stage/` if the file was added again, otherwise from the same path in the parent commit.
- The new ID is read from `next-id.txt`, and the ID after it is saved back.
- The commit folder `commits/<id>/` is written completely: `files/`, `message.txt`, `parent.txt`, `time.txt` and `index.txt`. `parent.txt` holds the ID that was in `HEAD`, or is empty for the first commit.
- Only after the commit folder is complete, `HEAD` is set to the new ID.
- `stage/` is cleared last. `index.txt` keeps its paths.
- On success `commit` prints the new commit ID.
- If `commit` fails, MiniGit prints `Error: ...`, exits 1 and `HEAD` is not changed, so it never points at a half-written commit.

## Log rules

`minigit log` lists the commits from newest to oldest.

- `log` fails if the folder is not a valid repository.
- It starts at the ID in `HEAD` and reads `message.txt`, `time.txt` and `parent.txt` of each commit, following `parent.txt` until it is empty.
- Commits are printed newest first, each with its ID, time and message.
- If there are no commits yet, `log` prints `No commits yet` and exits 0.
- `log` only reads. It never changes anything in `.minigit/`.

## Commit and log errors

| Command | Situation | Result |
| --- | --- | --- |
| `commit` | not a valid repository | `Error: not a MiniGit repository` |
| `commit` | missing `-m` or empty message | `Error: commit message is required` |
| `commit` | Stage is empty | `Error: nothing to commit` |
| `log` | not a valid repository | `Error: not a MiniGit repository` |

Every error exits 1 and changes nothing.

## Where each path comes from

| Path | RepositoryPaths function |
| --- | --- |
| `.minigit/` | `metadataRoot()` |
| `.minigit/HEAD` | `headFile()` |
| `.minigit/index.txt` | `indexFile()` |
| `.minigit/next-id.txt` | `metadataRoot() / "next-id.txt"` |
| `.minigit/stage/` | `metadataRoot() / "stage"` (a file inside it: `stageFile(path)`) |
| `.minigit/commits/` | `metadataRoot() / "commits"` |
| `.minigit/commits/<id>/` | `checkpointDirectory(id)` |
| `.minigit/commits/<id>/files/<path>` | `commitFile(id, path)` |
| `.minigit/commits/<id>/message.txt` | `checkpointDirectory(id) / "message.txt"` |
| `.minigit/commits/<id>/parent.txt` | `checkpointDirectory(id) / "parent.txt"` |
| `.minigit/commits/<id>/time.txt` | `checkpointDirectory(id) / "time.txt"` |
| `.minigit/commits/<id>/index.txt` | `checkpointDirectory(id) / "index.txt"` |