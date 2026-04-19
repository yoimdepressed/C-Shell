#define _GNU_SOURCE
#include "E.h"

#include <signal.h>
#include <sys/wait.h>

extern pid_t foreground_pgid;
extern pid_t foreground_pid;
extern char foreground_cmd[];

int cmd_cmp(const void *a, const void *b) {
  const Proc *pa = (const Proc *)a;
  const Proc *pb = (const Proc *)b;
  return strcmp(pa->cmd, pb->cmd);
}

void activities_cmd() {
  check_background_processes();
  typedef struct {
    pid_t pid;
    char cmd[4096];
    char state[16];
  } ProcInfo;

  ProcInfo infos[100];
  int n = 0;

//   printf("Debug: Checking %d processes\n", proc_count);

  for (int i = 0; i < proc_count; i++) {
    int status;
    pid_t res = waitpid(procs[i].pid, &status, WNOHANG);

    // printf("Debug: Process %d (pid %d) - waitpid returned %d\n", i,
    //        procs[i].pid, res);

    if (res == 0) {
      // Process is still running
    //   printf("Debug: Process %d is running\n", procs[i].pid);
      infos[n].pid = procs[i].pid;
      strncpy(infos[n].cmd, procs[i].cmd, sizeof(infos[n].cmd) - 1);
      infos[n].cmd[sizeof(infos[n].cmd) - 1] = '\0';
      strcpy(infos[n].state, "Running");
      n++;
    } else if (res == -1) {
    //   printf("Debug: Process %d error (removing)\n", procs[i].pid);
      // Remove from array
      for (int j = i; j < proc_count - 1; j++) {
        procs[j] = procs[j + 1];
      }
      proc_count--;
      i--;  // Adjust index
    } else {
      // Process changed state
      if (WIFSTOPPED(status)) {
        // printf("Debug: Process %d is stopped\n", procs[i].pid);
        infos[n].pid = procs[i].pid;
        strncpy(infos[n].cmd, procs[i].cmd, sizeof(infos[n].cmd) - 1);
        infos[n].cmd[sizeof(infos[n].cmd) - 1] = '\0';
        strcpy(infos[n].state, "Stopped");
        procs[i].stopped = 1;
        n++;
      } else if (WIFEXITED(status) || WIFSIGNALED(status)) {
        // printf("Debug: Process %d terminated (removing)\n", procs[i].pid);
        // Remove from array
        for (int j = i; j < proc_count - 1; j++) {
          procs[j] = procs[j + 1];
        }
        proc_count--;
        i--;  // Adjust index
      } else {
        // printf("Debug: Process %d continued or other state\n", procs[i].pid);
        infos[n].pid = procs[i].pid;
        strncpy(infos[n].cmd, procs[i].cmd, sizeof(infos[n].cmd) - 1);
        infos[n].cmd[sizeof(infos[n].cmd) - 1] = '\0';
        strcpy(infos[n].state, "Running");
        n++;
      }
    }
  }

  // Sort alphabetically by command
  for (int i = 0; i < n - 1; i++) {
    for (int j = i + 1; j < n; j++) {
      if (strcmp(infos[i].cmd, infos[j].cmd) > 0) {
        ProcInfo temp = infos[i];
        infos[i] = infos[j];
        infos[j] = temp;
      }
    }
  }

  // Print results
//   printf("Activities:\n");
  for (int i = 0; i < n; i++) {
    printf("[%d] : %s - %s\n", infos[i].pid, infos[i].cmd, infos[i].state);
  }
}

void ping_cmd(char *tokens[]) {
  // Check if we have enough arguments
  if (tokens[1] == NULL || tokens[2] == NULL) {
    printf("Invalid syntax!\n");
    return;
  }

  // Parse PID
  char *endptr;
  long pid = strtol(tokens[1], &endptr, 10);
  if (*endptr != '\0' || pid <= 0) {
    printf("Invalid syntax!\n");
    return;
  }

  // Parse signal number
  long signal_num = strtol(tokens[2], &endptr, 10);
  if (*endptr != '\0') {
    printf("Invalid syntax!\n");
    return;
  }

  // Take signal number modulo 32
  int actual_signal = (int)(signal_num % 32);

  // Send signal to process
  if (kill((pid_t)pid, actual_signal) == 0) {
    printf("Sent signal %d to process with pid %ld\n", actual_signal, pid);
  } else {
    if (errno == ESRCH) {
      printf("No such process found\n");
    } else {
      printf("Error sending signal\n");
    }
  }
}

void bg_cmd(char *tokens[]) {
  if (tokens[1] == NULL) {
    printf("Invalid syntax!\n");
    return;
  }

  int job_num = atoi(tokens[1]);
  if (job_num <= 0) {
    printf("Invalid job number\n");
    return;
  }

  // Find process with this job number
  pid_t target_pid = -1;
  for (int i = 0; i < proc_count; i++) {
    if (i + 1 == job_num) {
      target_pid = procs[i].pid;
      break;
    }
  }

  if (target_pid == -1) {
    printf("No such job\n");
    return;
  }

  // Check if job is already running
  int status;
  pid_t result = waitpid(target_pid, &status, WNOHANG);

  if (result == 0) {
    printf("Job already running\n");
    return;
  }

  if (result == -1) {
    printf("No such job\n");
    return;
  }

  if (WIFSTOPPED(status)) {
    // Send SIGCONT to continue stopped process
    if (kill(target_pid, SIGCONT) == 0) {
      // Find and update the process
      for (int i = 0; i < proc_count; i++) {
        if (procs[i].pid == target_pid) {
          procs[i].stopped = 0;
          printf("%s &\n", procs[i].cmd);
          break;
        }
      }
    } else {
      printf("No such job\n");
    }
  } else {
    printf("Job already running\n");
  }
}

void fg_cmd(char *tokens[]) {
  if (tokens[1] == NULL) {
    printf("Invalid syntax!\n");
    return;
  }

  int job_num = atoi(tokens[1]);
  if (job_num <= 0) {
    printf("Invalid job number\n");
    return;
  }

  // Find process with this job number
  pid_t target_pid = -1;
  int proc_idx = -1;
  for (int i = 0; i < proc_count; i++) {
    if (i + 1 == job_num) {
      target_pid = procs[i].pid;
      proc_idx = i;
      break;
    }
  }

  if (target_pid == -1) {
    printf("No such job\n");
    return;
  }

  // Set as foreground process
  foreground_pid = target_pid;
  foreground_pgid = target_pid;
  strcpy(foreground_cmd, procs[proc_idx].cmd);

  // Send SIGCONT if stopped
  kill(target_pid, SIGCONT);
  procs[proc_idx].stopped = 0;

  // Wait for process to finish or be stopped
  int status;
  waitpid(target_pid, &status, WUNTRACED);

  if (WIFSTOPPED(status)) {
    printf("Stopped %s\n", procs[proc_idx].cmd);
    procs[proc_idx].stopped = 1;
  } else if (WIFEXITED(status) || WIFSIGNALED(status)) {
    // Remove from process list
    for (int j = proc_idx; j < proc_count - 1; j++) {
      procs[j] = procs[j + 1];
    }
    proc_count--;
  }

  // Reset foreground tracking
  foreground_pid = -1;
  foreground_pgid = -1;
  foreground_cmd[0] = '\0';
}