# AOS Assignment 4 – Mini Version Control System (`mygit`)

A small Git-like version control system written in C++17.
Objects are stored the same way Git stores them (`<type> <size>\0<content>`, SHA-1 hashed,
zlib compressed), so hashes of blobs, trees and tree-structure match real Git.

## Build and run

```
make            # produces ./mygit
make clean
./mygit <command> [args]
```

Requirements: `g++` with C++17 and the zlib development files (`-lz`, package `zlib1g-dev`).
Only these libraries are used: C++ STL, `<filesystem>`, zlib (compression), and our own
SHA-1 implementation (`sha1.cpp`).

## Source files (which file implements what)

| File | Purpose |
|------|---------|
| `main.cpp` | Argument parsing and command dispatch |
| `commands.cpp/.h` | One function per command: init, hash-object, cat-file, write-tree, ls-tree, add, commit, log, checkout |
| `objects.cpp/.h` | Object store (write/read/verify blobs, trees, commits), tree building/parsing, SHA-prefix resolution |
| `index.cpp/.h` | Staging area (`.mygit/index`) and the logic behind `add` |
| `repo.cpp/.h` | Repository layout, HEAD and branch reference handling |
| `sha1.cpp/.h` | SHA-1 implementation |
| `utils.cpp/.h` | File I/O, zlib wrappers, hex helpers, path normalisation, date formatting |

## Repository layout (`.mygit/`)

```
.mygit/
├── HEAD                 "ref: refs/heads/main"  (or a raw commit SHA when detached)
├── index                staging area, one line per file: "<mode> <sha> <path>"
├── objects/xx/yyyy...   zlib-compressed objects (blob / tree / commit)
└── refs/heads/main      SHA of the latest commit on the branch
```

## Commands

Run all commands from the project root (the directory that contains `.mygit`).

1. **`./mygit init`** – creates `.mygit` with `objects/`, `refs/heads/`, `HEAD` and an empty `index`.
   Running it again does not destroy anything ("Reinitialized...").
2. **`./mygit hash-object [-w] <file>`** – prints the SHA-1 of the blob for the file
   (`"blob <size>\0" + content`). With `-w` the blob is compressed and stored; identical content is stored once.
3. **`./mygit cat-file <-p|-s|-t> <sha>`** – `-p` prints content (trees are printed like `ls-tree`),
   `-s` prints size in bytes, `-t` prints the type (blob / tree / commit).
   Full SHAs or unique abbreviations (>= 4 hex chars) are accepted. Object integrity (SHA-1) is verified on every read.
4. **`./mygit write-tree`** – snapshots the *current working directory* (files + sub directories,
   recursively, excluding `.mygit`) into blob and tree objects and prints the root tree SHA.
5. **`./mygit ls-tree [--name-only] <tree_sha>`** – prints `mode type sha name` per entry
   (`100644`/`100755` for files, `040000` for directories) or only names (directories get a trailing `/`).
   A commit SHA is also accepted (its tree is listed).
6. **`./mygit add . | <file|dir> ...`** – hashes files, stores blobs and records them in the index.
   Re-adding updates changed files; `add .` / `add dir` also stages deletions of files that no longer exist.
   `add <deleted-file>` stages that deletion. If any path is invalid nothing is added (all-or-nothing).
7. **`./mygit commit [-m "msg"]`** – builds a tree from the **index**, creates a commit object
   (`tree`, `parent`, `author`, `committer` + timestamp/timezone, message), and moves HEAD (the branch) to it.
   Without `-m` the message is `No commit message`. Prints the commit SHA.
   If nothing changed since the last commit, it prints "nothing to commit" and exits with 1 (like Git).
8. **`./mygit log`** – prints commits from latest to oldest: commit SHA, parent SHA, committer, date, message.
9. **`./mygit checkout <commit_sha>`** – restores the working directory to that commit.
   Accepts full/abbreviated SHA or the branch name `main` (to return to the newest commit).
   Tracked files not present in the target commit are removed (and empty directories pruned),
   all files of the commit are rewritten (executable bit restored), the index is reset to the commit and
   HEAD is updated (detached when a SHA is used). Everything is validated *before* the working directory is modified.

## Working procedure (typical session)

```
./mygit init
echo hi > a.txt && ./mygit add .
./mygit commit -m "first"      # prints commit SHA
./mygit log
./mygit checkout <sha>         # go back to an older snapshot
./mygit checkout main          # return to the latest commit
```

## Assumptions and design notes

- Commands are executed from the repository root; paths outside it are rejected.
- Empty directories are not tracked (same as Git). Symbolic links are skipped.
- The running `mygit` executable itself is never added/snapshotted, so `./mygit add .` works even if the binary lives in the project directory.
- `commit` snapshots the **staging area**; `write-tree` snapshots the **working directory** (as the assignment describes).
- Author/committer name comes from `MYGIT_AUTHOR_NAME` or `$USER` (email from `MYGIT_AUTHOR_EMAIL`, default `<name>@localhost`).
- `checkout` overwrites tracked files in the working directory (uncommitted changes to tracked files are lost) and leaves untracked files alone.
- Commit history is linear (single parent). File names containing a newline are not supported.
- Errors (missing repo, bad SHA, corrupt object, missing file, wrong usage) print `error: ...` to stderr and return exit code 1.

## Testing (manual)

Quick checks against real Git (optional):

```
echo -n "hello world" > t.txt
./mygit hash-object t.txt          # 95d09f2b10159347eece71399a7e2e907ea3df4f
git hash-object t.txt              # must be identical
```

Full walkthrough used during development: `init` -> create files and sub directories -> `add .` ->
`commit -m "c1"` -> modify/delete/add files -> `add .` -> `commit -m "c2"` -> `log` ->
`checkout <c1 sha>` (files restored, later files removed) -> `checkout main` (back to latest).
Error cases tested: no repository, invalid / unknown / abbreviated SHA, missing file, corrupt object, wrong usage.
The code was also checked with AddressSanitizer/UBSanitizer (no memory errors).

## Known limitations

- Tested on Linux and written to also work on macOS (the binary is located via argv[0] when /proc is unavailable).
- Must be run from the repository root (from a subdirectory it reports "not a mygit repository").
- Symbolic links are skipped silently; empty directories are not tracked.
- Whole files are loaded in memory (a 200 MB file needs roughly 400 MB RAM).
- No branches/merge/diff/status (not part of the assignment); only linear history.
