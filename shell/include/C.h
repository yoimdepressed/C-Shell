#ifndef C_H
#define C_H

#include "B.h"
#include "D.h"

void exec_cmd(char *tokens[]);
int cmd_redirection(char *tokens[],int built_in);
void piping(char *tokens[]);

#endif
