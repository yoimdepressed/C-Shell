#include "C.h"

// C1
void exec_cmd(char *tokens[]) {
  execvp(tokens[0], tokens);
  printf("Command not found!\n");
  _exit(1);
}

// C2,C3
int cmd_redirection(char *tokens[], int is_builtin) {
  char *input_file = NULL;
  char *output_file = NULL;
  int output_mode = 0;

  char *list[4097];
  int idx = 0;

  for (int i = 0; tokens[i] != NULL; i++) {
    if (strcmp(tokens[i], "<") == 0) {
      // Test if input file can be opened
      char *test_input = tokens[i + 1];
      int test_fd = open(test_input, O_RDONLY);
      if (test_fd < 0) {
        fprintf(stderr, "No such file or directory\n");
        _exit(1);
      }
      close(test_fd);
    } else if (strcmp(tokens[i], ">") == 0 || strcmp(tokens[i], ">>") == 0) {
      // Test if output file can be created
      char *test_output = tokens[i + 1];
      int test_fd;
      if (strcmp(tokens[i], ">>") == 0) {
        test_fd = open(test_output, O_WRONLY | O_CREAT | O_APPEND, 0644);
      } else {
        test_fd = open(test_output, O_WRONLY | O_CREAT | O_TRUNC, 0644);
      }
      if (test_fd < 0) {
        fprintf(stderr, "Unable to create file for writing\n");
        _exit(1);
      }
      close(test_fd);
    }
  }

  // Second pass: find the LAST valid redirection of each type
  for (int i = 0; tokens[i] != NULL; i++) {
    if (strcmp(tokens[i], "<") == 0) {
      input_file = tokens[i + 1];
    } else if (strcmp(tokens[i], ">") == 0 || strcmp(tokens[i], ">>") == 0) {
      output_file = tokens[i + 1];
      if (strcmp(tokens[i], ">>") == 0) {
        output_mode = 1;
      } else {
        output_mode = 0;
      }
    }
  }

  for (int i = 0; tokens[i] != NULL; i++) {
    // Check if this token should be skipped
    int skip = 0;

    // Skip all redirection operators and their files
    if (strcmp(tokens[i], "<") == 0 || strcmp(tokens[i], ">") == 0 ||
        strcmp(tokens[i], ">>") == 0) {
      skip = 1;
    }
    // Skip the file that follows a redirection operator
    else if (i > 0 && (strcmp(tokens[i - 1], "<") == 0 ||
                       strcmp(tokens[i - 1], ">") == 0 ||
                       strcmp(tokens[i - 1], ">>") == 0)) {
      skip = 1;
    }

    if (skip) {
      continue;
    }

    list[idx++] = tokens[i];
  }
  list[idx] = NULL;

  int fd_in = -1;
  int fd_out = -1;

  // Open files for actual redirection
  if (input_file != NULL) {
    fd_in = open(input_file, O_RDONLY);
  }

  if (output_file != NULL) {
    if (output_mode == 1) {
      fd_out = open(output_file, O_WRONLY | O_CREAT | O_APPEND, 0644);
    } else {
      fd_out = open(output_file, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    }
  }

  // Perform redirection
  if (fd_in >= 0) {
    dup2(fd_in, STDIN_FILENO);
    close(fd_in);
  }

  if (fd_out >= 0) {
    dup2(fd_out, STDOUT_FILENO);
    close(fd_out);
  }

  if (is_builtin) {
    // For builtin commands, call them directly with cleaned tokens
    if (strcmp(list[0], "hop") == 0) {
      hop_cmd(list);
    } else if (strcmp(list[0], "reveal") == 0) {
      reveal_cmd(list);
    } else if (strcmp(list[0], "log") == 0) {
      log_cmd(list);
    } else if (strcmp(list[0], "activities") == 0) {
      activities_cmd();
    }
    return 0;
  } else {
    exec_cmd(list);
    fprintf(stderr, "Command not found!\n");
    exit(1);
  }
}

// C4
void piping(char *tokens[]) {
  char *commands[100][100];
  int cmd_idx = 0;
  int arg_idx = 0;

  for (int i = 0; tokens[i] != NULL; i++) {
    if (strcmp(tokens[i], "|") == 0) {
      commands[cmd_idx][arg_idx] = NULL;
      cmd_idx++;
      arg_idx = 0;
    } else {
      commands[cmd_idx][arg_idx++] = tokens[i];
    }
  }
  commands[cmd_idx][arg_idx] = NULL;
  int n = cmd_idx + 1;

  int pipes[n - 1][2];
  for (int i = 0; i < n - 1; i++) {
    if (pipe(pipes[i]) < 0) {
      perror("");
      return;
    }
  }

  for (int i = 0; i < n; i++) {
    pid_t pid = fork();
    if (pid == 0) {
      if (i > 0) {
        dup2(pipes[i - 1][0], STDIN_FILENO);
      }
      if (i < n - 1) {
        dup2(pipes[i][1], STDOUT_FILENO);
      }

      for (int j = 0; j < n - 1; j++) {
        close(pipes[j][0]);
        close(pipes[j][1]);
      }
      int has_redir = 0;

      // Check for redirection within the current piped command.
      for (int k = 0; commands[i][k] != NULL; k++) {
        if (strcmp(commands[i][k], "<") == 0 ||
            strcmp(commands[i][k], ">") == 0 ||
            strcmp(commands[i][k], ">>") == 0) {
          has_redir = 1;
          break;
        }
      }

      if (has_redir) {
        // Check if it's a builtin command with redirection
        if (strcmp(commands[i][0], "hop") == 0 ||
            strcmp(commands[i][0], "reveal") == 0 ||
            strcmp(commands[i][0], "log") == 0 ||
            strcmp(commands[i][0], "activities") == 0) {
          cmd_redirection(commands[i], 1);
          if (strcmp(commands[i][0], "hop") == 0) {
            hop_cmd(commands[i]);
          } else if (strcmp(commands[i][0], "reveal") == 0) {
            reveal_cmd(commands[i]);
          } else if (strcmp(commands[i][0], "log") == 0) {
            log_cmd(commands[i]);
          } else if (strcmp(commands[i][0], "activities") == 0) {
            activities_cmd();
          }
          _exit(0);
        } else {
          cmd_redirection(commands[i], 0);
        }
      } else {
        // Handle builtin commands in pipes
        if (strcmp(commands[i][0], "hop") == 0) {
          hop_cmd(commands[i]);
          _exit(0);
        } else if (strcmp(commands[i][0], "reveal") == 0) {
          reveal_cmd(commands[i]);
          _exit(0);
        } else if (strcmp(commands[i][0], "log") == 0) {
          log_cmd(commands[i]);
          _exit(0);
        } else if (strcmp(commands[i][0], "activities") == 0) {
          activities_cmd();
          _exit(0);
        } else {
          exec_cmd(commands[i]);
        }
      }
    } else if (pid < 0) {
      perror("");
    }
  }

  for (int i = 0; i < n - 1; i++) {
    close(pipes[i][0]);
    close(pipes[i][1]);
  }

  for (int i = 0; i < n; i++) {
    wait(NULL);
  }
}
