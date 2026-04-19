#include "D.h"
extern pid_t foreground_pid;
extern int foreground_pgid;
extern char foreground_cmd[4096];

// helper function to run commands in order and handles fork
void execute_command(char *tokens[]) {
  int has_redir = 0;
  int is_bg = 0;

  // Check for redirection and background
  for (int j = 0; tokens[j] != NULL; j++) {
    if (strcmp(tokens[j], "<") == 0 || strcmp(tokens[j], ">") == 0 ||
        strcmp(tokens[j], ">>") == 0) {
      has_redir = 1;
    }
    if (strcmp(tokens[j], "&") == 0) {
      is_bg = 1;
      tokens[j] = NULL;  // Remove & from command
    }
  }

  if (strcmp(tokens[0], "hop") == 0) {
    if (has_redir) {
      pid_t pid = fork();
      if (pid == 0) {
        cmd_redirection(tokens, 1);
        _exit(0);
      } else if (pid > 0) {
        int status;
        waitpid(pid, &status, 0);
      }
    } else {
      hop_cmd(tokens);
    }
  } else if (strcmp(tokens[0], "reveal") == 0) {
    if (has_redir) {
      pid_t pid = fork();
      if (pid == 0) {
        cmd_redirection(tokens, 1);
        _exit(0);
      } else if (pid > 0) {
        int status;
        waitpid(pid, &status, 0);
      }
    } else {
      reveal_cmd(tokens);
    }
  } else if (strcmp(tokens[0], "log") == 0) {
    if (has_redir) {
      pid_t pid = fork();
      if (pid == 0) {
        cmd_redirection(tokens, 1);
        _exit(0);
      } else if (pid > 0) {
        int status;
        waitpid(pid, &status, 0);
      }
    } else {
      log_cmd(tokens);
    }
  } else if (strcmp(tokens[0], "activities") == 0) {
    if (has_redir) {
      pid_t pid = fork();
      if (pid == 0) {
        cmd_redirection(tokens, 1);
        _exit(0);
      } else if (pid > 0) {
        int status;
        waitpid(pid, &status, 0);
      }
    } else {
      activities_cmd();
    }
  } else if (strcmp(tokens[0], "bg") == 0) {
    bg_cmd(tokens);
  } else if (strcmp(tokens[0], "fg") == 0) {
    fg_cmd(tokens);
  } else {
    pid_t pid = fork();
    if (pid == 0) {
      if (!is_bg) {
        setpgid(0, 0);  // Create new process group
      }
      if (has_redir)
        cmd_redirection(tokens, 0);
      else
        exec_cmd(tokens);
    } else if (pid > 0) {
      if (is_bg) {
        // Background process - add to tracking
        if (proc_count < 100) {
          char command_str[4097] = "";
          for (int i = 0; tokens[i] != NULL; i++) {
            strcat(command_str, tokens[i]);
            if (tokens[i + 1] != NULL) strcat(command_str, " ");
          }
          strcat(command_str, " &");

          procs[proc_count].pid = pid;
          strncpy(procs[proc_count].cmd, command_str,
                  sizeof(procs[proc_count].cmd) - 1);
          procs[proc_count].cmd[sizeof(procs[proc_count].cmd) - 1] = '\0';
          procs[proc_count].stopped = 0;
          procs[proc_count].bg = 1;
          proc_count++;
          printf("[%d] %d\n", proc_count, pid);
        }
      } else {
        foreground_pid = pid;
        foreground_pgid = pid;  

        char command_str[4097] = "";
        for (int i = 0; tokens[i] != NULL; i++) {
          strcat(command_str, tokens[i]);
          if (tokens[i + 1] != NULL) strcat(command_str, " ");
        }
        strncpy(foreground_cmd, command_str, sizeof(foreground_cmd) - 1);

        int status;
        waitpid(pid, &status, WUNTRACED);

        if (WIFSTOPPED(status)) {
          if (proc_count < 100) {
            procs[proc_count].pid = pid;
            strncpy(procs[proc_count].cmd, foreground_cmd,
                    sizeof(procs[proc_count].cmd) - 1);
            procs[proc_count].cmd[sizeof(procs[proc_count].cmd) - 1] = '\0';
            procs[proc_count].stopped = 1;
            procs[proc_count].bg = 1;
            printf("[%d] Stopped %s\n", proc_count + 1, foreground_cmd);
            proc_count++;
          }
        } else if (WIFEXITED(status) || WIFSIGNALED(status)) {
          // Process completed normally or was killed
          // No need to track anymore
        }

        foreground_pid = -1;
        foreground_pgid = -1;
        foreground_cmd[0] = '\0';
      }
    } else {
      perror("fork");
    }
  }
}

// D1
void sequence_cmd(char *tokens[]) {
  char *sequence[4097][100];
  int seq_idx = 0;
  int arg_idx = 0;

  for (int i = 0; tokens[i] != NULL; i++) {
    if (strcmp(tokens[i], ";") == 0) {
      sequence[seq_idx][arg_idx] = NULL;
      seq_idx++;
      arg_idx = 0;
    } else {
      sequence[seq_idx][arg_idx++] = tokens[i];
    }
  }
  sequence[seq_idx][arg_idx] = NULL;

  for (int i = 0; i <= seq_idx; i++) {
    int has_pipe = 0;
    for (int j = 0; sequence[i][j] != NULL; j++) {
      if (strcmp(sequence[i][j], "|") == 0) {
        has_pipe = 1;
        break;
      }
    }
    if (has_pipe) {
      piping(sequence[i]);
    } else {
      execute_command(sequence[i]);
    }
  }
}

// D2
void background_cmd(char *tokens[]) {
  pid_t pid = fork();
  if (pid == 0) {
    setpgid(0, 0);
    // to prevent shell breakdown on background process input/output
    int fd_in = open("/dev/null", O_RDONLY);
    if (fd_in != -1) {
      dup2(fd_in, STDIN_FILENO);
      close(fd_in);
    }

    int fd_out = open("/dev/null", O_WRONLY);
    if (fd_out != -1) {
      dup2(fd_out, STDOUT_FILENO);
      close(fd_out);
    }

    int fd_err = open("/dev/null", O_WRONLY);
    if (fd_err != -1) {
      dup2(fd_err, STDERR_FILENO);
      close(fd_err);
    }

    execute_command(tokens);
    _exit(0);
  } else if (pid > 0) {
    bg_arr[bg_count].pid = pid;
    bg_arr[bg_count].job_id = bg_count + 1;
    char command_str[4097] = "";
    for (int i = 0; tokens[i] != NULL; i++) {
      strcat(command_str, tokens[i]);
      if (tokens[i + 1] != NULL) strcat(command_str, " ");
    }
    // Add & back to the command string for proper completion message
    strcat(command_str, " &");
    strcpy(bg_arr[bg_count].command, command_str);

    printf("[%d] %d\n", bg_arr[bg_count].job_id, pid);
    bg_count++;

    if (proc_count < 100) {
      procs[proc_count].pid = pid;
      strcpy(procs[proc_count].cmd, command_str);
      procs[proc_count].stopped = 0;
      procs[proc_count].bg = 1;
      proc_count++;
    }
  }
}
