#ifndef A_H
#define A_H

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <stdlib.h>
#include <dirent.h>
#include <fcntl.h>
#include <errno.h>
#include <math.h>
#include <signal.h>
#include <termios.h>

int token_or_not_1(char *token);
int token_or_not_2(char *token);
int token_or_not_3(char *token);
void tokenize(char *input,char *tokens[]);
void check_background_processes();

extern char home[4097]; 
extern char *history[15];
extern int history_count;
typedef struct {
    pid_t pid;
    char cmd[4096];
    int stopped;
    int bg;
} Proc;

extern Proc procs[100];
extern int proc_count;
typedef struct {
    pid_t pid;
    char command[4097];
    int job_id;
} BGJ;

extern BGJ bg_arr[100];
extern int bg_count;


#endif
