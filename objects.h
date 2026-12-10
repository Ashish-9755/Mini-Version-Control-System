#ifndef OBJECTS_H
#define OBJECTS_H

#include <map>
#include <string>
#include <vector>

// One tracked file: octal mode string ("100644"/"100755") and blob SHA.
struct FileEntry {
    std::string mode;
    std::string sha;
};

struct TreeEntry {
    std::string mode;  // always 6 chars: "100644", "100755", "040000"
    std::string name;
    std::string sha;
    bool is_tree() const { return mode == "040000"; }
};

struct CommitInfo {
    std::string tree, parent, message;
    std::string author, committer;  // "Name <email>"
    long long ts = 0;
    std::string tz = "+0000";
};

// ---- Object store -------------------------------------------------------
// Builds "<type> <size>\0<content>", hashes it and (optionally) stores it zlib-compressed.
std::string hash_object(const std::string &type, const std::string &content, bool write,
                        std::string &err);
bool read_object(const std::string &sha, std::string &type, std::string &content, std::string &err);
bool object_exists(const std::string &sha);
// Resolves a full SHA or unique abbreviation (>= 4 hex chars) to a full SHA.
bool resolve_sha(const std::string &prefix, std::string &full, std::string &err);

// ---- Trees ---------------------------------------------------------------
bool parse_tree(const std::string &content, std::vector<TreeEntry> &out, std::string &err);
bool write_tree_entries(std::vector<TreeEntry> entries, std::string &sha, std::string &err);
// Snapshot of a working directory (files + sub directories) written as tree objects.
bool write_tree_from_dir(const std::string &dir, bool is_root, std::string &sha, bool &empty,
                         std::string &err);
// Recursively lists every file below a tree: path -> (mode, sha).
bool flatten_tree(const std::string &tree_sha, const std::string &prefix,
                  std::map<std::string, FileEntry> &out, std::string &err);
// Builds nested tree objects from a flat path -> entry map (the index).
bool write_tree_from_files(const std::map<std::string, FileEntry> &files, std::string &sha,
                           std::string &err);

// ---- Commits -------------------------------------------------------------
bool parse_commit(const std::string &content, CommitInfo &out);
bool read_commit(const std::string &sha, CommitInfo &out, std::string &err);
std::string build_commit(const std::string &tree, const std::string &parent,
                         const std::string &ident, long long ts, const std::string &tz,
                         const std::string &message);

// Mode string for a regular file on disk.
std::string file_mode(const std::string &path);

#endif
