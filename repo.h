#ifndef REPO_H
#define REPO_H

#include <string>

// Repository layout:
//   .mygit/objects/xx/yyyy...   zlib-compressed objects (blob / tree / commit)
//   .mygit/refs/heads/<branch>  commit SHA of a branch
//   .mygit/HEAD                 "ref: refs/heads/main" or a raw commit SHA (detached)
//   .mygit/index                staging area (one "mode sha path" per line)

extern const std::string REPO_DIR;
extern const std::string DEFAULT_BRANCH;

bool repo_exists();
bool init_repo(std::string &err);

std::string head_commit();                          // "" when there are no commits yet
bool update_head(const std::string &sha, std::string &err);  // moves branch (or detached HEAD)
bool detach_head(const std::string &sha, std::string &err);
bool attach_head(const std::string &branch, std::string &err);
std::string branch_commit(const std::string &branch);        // "" if branch does not exist

#endif
