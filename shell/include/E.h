#ifndef E_H
#define E_H

#include <sys/wait.h>

#include "D.h"

void activities_cmd();
void ping_cmd(char *tokens[]);
void bg_cmd(char *tokens[]);
void fg_cmd(char *tokens[]);

#endif