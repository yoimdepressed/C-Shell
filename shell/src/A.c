#include "A.h"

#include "B.h"
#include "C.h"
#include "D.h"
#include "E.h"

char *history[15];
int history_count = 0;
int history_current = 0;
static char **p_tokens;
static int p_idx;
char home[4097];
BGJ bg_arr[100];
int bg_count = 0;
char re_input[4097] = "";
Proc procs[100];
int proc_count = 0;
pid_t foreground_pid = -1;
int foreground_pgid = -1;
char foreground_cmd[4096] = "";
char hostname[100] = "";

char *get_current_dir() {
  static char path[4097];
  getcwd(path, sizeof(path));
  if (strncmp(path, home, strlen(home)) == 0) {
    // Replace home directory with ~
    static char result[4097];
    snprintf(result, sizeof(result), "~%s", path + strlen(home));
    return result;
  }
  return path;
}

void handle_exit(int sig) {
  save_history();
  exit(0);
}

// E3
void handle_sigint(int sig) {
  if (foreground_pid > 0) {
    printf("\n");                   
    kill(-foreground_pgid, SIGINT);  // Send to entire process group
  } else {
    printf("\n<%s@%s:%s> ", getlogin(), hostname, get_current_dir());
    fflush(stdout);
  }
}

void handle_sigtstp(int sig) {
  if (foreground_pid > 0) {
    printf("\n");                     // Print newline after ^Z
    kill(-foreground_pgid, SIGTSTP);  // Send to entire process group
  } else {
    printf("\n<%s@%s:%s> ", getlogin(), hostname, get_current_dir());
    fflush(stdout);
  }
}

void handle_eof() {
  // Print logout message only in interactive mode
  if (isatty(STDIN_FILENO) && foreground_pid <= 0) {
    printf("logout\n");
    fflush(stdout);  
  }

  // Send SIGTERM to all child processes first 
  for (int i = 0; i < proc_count; i++) {
    kill(procs[i].pid, SIGTERM);
  }

  // Also terminate any foreground process
  if (foreground_pid > 0) {
    kill(-foreground_pgid, SIGTERM);
  }

  // Wait a moment for processes to terminate
  usleep(10000);

  // Force kill any remaining processes
  for (int i = 0; i < proc_count; i++) {
    kill(procs[i].pid, SIGKILL);
  }
  if (foreground_pid > 0) {
    kill(-foreground_pgid, SIGKILL);
  }

  exit(0);
}

int token_or_not_1(char *token) {
  return strcmp(token, "|") == 0 || strcmp(token, ";") == 0 ||
         strcmp(token, "&") == 0;
}

int token_or_not_2(char *token) {
  return strcmp(token, "<") == 0 || strcmp(token, ">") == 0 ||
         strcmp(token, ">>") == 0;
}

int token_or_not_3(char *token) {
  return token_or_not_1(token) || token_or_not_2(token);
}

int parse_name() {
  if (p_tokens[p_idx] != NULL && !token_or_not_3(p_tokens[p_idx])) {
    p_idx++;
    return 1;
  }
  return 0;
}

int parse_atomic() {
  if (!parse_name()) return 0;

  int has_redirect = 0;
  while (p_tokens[p_idx] != NULL) {
    if (token_or_not_2(p_tokens[p_idx])) {
      has_redirect = 1;
      p_idx++;

      if (!parse_name()) return 0;
    }

    else if (token_or_not_1(p_tokens[p_idx]))
      break;

    else if (has_redirect)
      return 0;

    else
      p_idx++;
  }
  return 1;
}

int parse_cmd_group() {
  if (!parse_atomic()) return 0;

  while (p_tokens[p_idx] != NULL && strcmp(p_tokens[p_idx], "|") == 0) {
    p_idx++;
    if (!parse_atomic()) return 0;
  }
  return 1;
}

int parse_shell_cmd() {
  if (!parse_cmd_group()) return 0;

  while (p_tokens[p_idx] != NULL) {
    if (strcmp(p_tokens[p_idx], ";") == 0) {
      p_idx++;
      if (p_tokens[p_idx] == NULL) return 1;

      if (!parse_cmd_group()) return 0;

    } else if (strcmp(p_tokens[p_idx], "&") == 0) {
      p_idx++;
      if (p_tokens[p_idx] == NULL) return 1;

      if (p_tokens[p_idx] != NULL && !parse_cmd_group()) return 0;
    } else
      break;
  }

  if (p_tokens[p_idx] != NULL) return 0;

  return 1;
}

void tokenize(char *input, char *tokens[]) {
  char *p = input;
  int count = 0;
  while (*p != '\0') {
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if (*p == '\0') break;

    if (*p == '>' && *(p + 1) == '>') {
      tokens[count++] = strdup(">>");
      p += 2;
      continue;
    } else if (*p == '>') {
      tokens[count++] = strdup(">");
      p++;
      continue;
    } else if (*p == '<') {
      tokens[count++] = strdup("<");
      p++;
      continue;
    } else if (*p == '|') {
      tokens[count++] = strdup("|");
      p++;
      continue;
    } else if (*p == ';') {
      tokens[count++] = strdup(";");
      p++;
      continue;
    } else if (*p == '&') {
      tokens[count++] = strdup("&");
      p++;
      continue;
    }

    char buf[4097];
    int k = 0;
    while (*p && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r' &&
           *p != '<' && *p != '>' && *p != '|' && *p != ';' && *p != '&') {
      buf[k++] = *p++;
    }
    buf[k] = '\0';
    tokens[count] = strdup(buf);
    count++;
  }
  tokens[count] = NULL;  // END
}

void add_to_history(const char *input) {
  if (input[0] == '\0') return;  // empty input
  if (strcmp(input, "log") == 0) return;
  if (history_count > 0 && strcmp(history[history_count - 1], input) == 0)
    return;
  if (history_count < 15) {
    history[history_count++] = strdup(input);
  } else {
    free(history[0]);
    for (int i = 1; i < 15; i++) {
      history[i - 1] = history[i];
    }
    history[14] = strdup(input);
  }
  history_current = history_count;  // Reset current position
}

void check_background_processes() {
  for (int i = 0; i < proc_count; i++) {
    int status;
    pid_t result = waitpid(procs[i].pid, &status, WNOHANG);

    if (result == procs[i].pid) {
      if (WIFEXITED(status)) {
        printf("%s with pid %d exited normally\n", procs[i].cmd, procs[i].pid);
        // Remove from array
        for (int j = i; j < proc_count - 1; j++) {
          procs[j] = procs[j + 1];
        }
        proc_count--;
        i--;  // Adjust index
      } else if (WIFSIGNALED(status)) {
        printf("%s with pid %d exited abnormally\n", procs[i].cmd,
               procs[i].pid);
        // Remove from array
        for (int j = i; j < proc_count - 1; j++) {
          procs[j] = procs[j + 1];
        }
        proc_count--;
        i--;  // Adjust index
      } else if (WIFSTOPPED(status)) {
        procs[i].stopped = 1;
      } else if (WIFCONTINUED(status)) {
        procs[i].stopped = 0;
      }
    } else if (result == -1) {
      // Process doesn't exist anymore, remove it
      for (int j = i; j < proc_count - 1; j++) {
        procs[j] = procs[j + 1];
      }
      proc_count--;
      i--;  // Adjust index
    }
  }
}

int main() {
  char *name = getlogin();
  char host[100];
  char path[4097];

  getcwd(home, sizeof(home));
  gethostname(host, sizeof(host));
  strcpy(hostname, host);  

  load_history();
  atexit(save_history);  // save on normal exit

  signal(SIGINT, handle_sigint);    // Ctrl+C
  signal(SIGTSTP, handle_sigtstp);  // Ctrl+Z
  signal(SIGTERM, handle_exit);

  signal(SIGQUIT, SIG_IGN);
  signal(SIGTTIN, SIG_IGN);
  signal(SIGTTOU, SIG_IGN);

  while (1) {
    // for background jobs
    check_background_processes();

    foreground_pid = -1;
    foreground_pgid = -1;
    foreground_cmd[0] = '\0';

    // A1
    getcwd(path, sizeof(path));
    if (strncmp(path, home, strlen(home)) == 0)
      printf("<%s@%s:~%s> ", name, host, path + strlen(home));
    else
      printf("<%s@%s:%s> ", name, host, path);

    fflush(stdout);

    // A2
    char input[4097];
    // for log command
    if (re_input[0] != '\0') {
      strcpy(input, re_input);
      re_input[0] = '\0';
      printf("%s\n", input);
    } else {
      if (fgets(input, sizeof(input), stdin) == NULL) {
        if (feof(stdin)) {
          clearerr(stdin);            // Clear EOF state
          if (foreground_pid <= 0) {  // Only handle EOF at prompt
            handle_eof();
          }
          continue;  // Skip processing this input
        }
      }
      input[strcspn(input, "\n")] = 0;
    }

    // printf("%s\n",input);
    // A3
    char *tokens[4097];
    tokenize(input, tokens);
    // printf("%s\n",tokens[0]);
    if (tokens[0] != NULL) {
      p_tokens = tokens;
      p_idx = 0;
      if (parse_shell_cmd()) {
        // printf("wie");
        int seq_flag = 0;
        int bg_flag = 0;
        int pipe_flag = 0;
        if (strcmp(tokens[0], "activities") == 0) {
          // printf("woho");
          activities_cmd();
          continue;  // Skip the rest of the processing
        } else if (strcmp(tokens[0], "ping") == 0) {
          ping_cmd(tokens);
          continue;
        } else if (strcmp(tokens[0], "bg") == 0) {
          bg_cmd(tokens);
          continue;
        } else if (strcmp(tokens[0], "fg") == 0) {
          fg_cmd(tokens);
          continue;
        }

        // for C1,C2,C3,D1,D2
        for (int j = 0; tokens[j] != NULL; j++) {
          if (strcmp(tokens[j], ";") == 0) seq_flag = 1;
          if (strcmp(tokens[j], "&") == 0) bg_flag = 1;
          if (strcmp(tokens[j], "|") == 0) pipe_flag = 1;
        }
        // for log
        if (tokens[0] != NULL && strcmp(tokens[0], "log") != 0) {
          add_to_history(input);
        }

        // D1
        if (seq_flag) sequence_cmd(tokens);
        // D2
        else if (bg_flag)
          background_cmd(tokens);
        else if (pipe_flag)
          piping(tokens);
        else {
          // printf("%s\n",tokens[0]);
          execute_command(tokens);
        }

      } else
        printf("Invalid Syntax!\n");
    } else
      continue;  // just pressing enter
  }
}
