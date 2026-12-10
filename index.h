#ifndef INDEX_H
#define INDEX_H

#include <map>
#include <string>

#include "objects.h"

// Staging area: sorted map of repository-relative path -> (mode, blob sha).
typedef std::map<std::string, FileEntry> Index;

bool load_index(Index &idx, std::string &err);
bool save_index(const Index &idx, std::string &err);

// Stages one repository-relative path ("" = whole repository).
//  - file       : hashes it, stores the blob and records it in the index
//  - directory  : stages every file below it, and drops index entries of files that vanished
//  - missing    : stages the deletion of an already tracked path
bool stage_path(const std::string &rel, Index &idx, std::string &err);

#endif
