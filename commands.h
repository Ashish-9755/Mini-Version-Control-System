#ifndef COMMANDS_H
#define COMMANDS_H

#include <string>
#include <vector>

typedef std::vector<std::string> Args;  // arguments after the command name

// Every command returns the process exit code (0 = success).
int cmd_init(const Args &args);
int cmd_hash_object(const Args &args);
int cmd_cat_file(const Args &args);
int cmd_write_tree(const Args &args);
int cmd_ls_tree(const Args &args);
int cmd_add(const Args &args);
int cmd_commit(const Args &args);
int cmd_log(const Args &args);
int cmd_checkout(const Args &args);

#endif
