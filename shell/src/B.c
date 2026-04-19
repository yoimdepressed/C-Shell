#include "B.h"

static char prev_dir[4097] = "";

int cmp(const void *a, const void *b) {
  return strcmp(*(const char **)a, *(const char **)b);
}

void hop_cmd(char *tokens[]) {
  static char curr_dir[4097];

  if (tokens[1] == NULL) {
    getcwd(curr_dir, sizeof(curr_dir));
    if (chdir(home) != 0)
      perror("");
    else
      realpath(curr_dir, prev_dir);
    return;
  }

  for (int i = 1; tokens[i] != NULL; i++) {
    if (strcmp(tokens[i], "~") == 0) {
      getcwd(curr_dir, sizeof(curr_dir));
      if (chdir(home) != 0)
        perror("");
      else
        realpath(curr_dir, prev_dir);
    } else if (strcmp(tokens[i], ".") == 0) {
      // do nothing
    } else if (strcmp(tokens[i], "..") == 0) {
      getcwd(curr_dir, sizeof(curr_dir));
      if (chdir("..") != 0)
        perror("");
      else
        realpath(curr_dir, prev_dir);
    } else if (strcmp(tokens[i], "-") == 0) {
      if (prev_dir[0] != '\0') {
        char temp_dir[4097];
        getcwd(temp_dir, sizeof(temp_dir));
        if (chdir(prev_dir) != 0)
          perror("");
        else
          realpath(temp_dir, prev_dir);
      }
    } else {
      getcwd(curr_dir, sizeof(curr_dir));
      if (chdir(tokens[i]) != 0)
        printf("No such directory!\n");
      else
        realpath(curr_dir, prev_dir);
    }
  }
}

void reveal_cmd(char *tokens[]) {
  int flaga = 0;
  int flagl = 0;
  char *target_dir = NULL;
  int has_dir_arg = 0;  // to check if directory argument is passed

  for (int i = 1; tokens[i] != NULL; i++) {
    if (tokens[i][0] == '-' && tokens[i][1] != '\0') {
      // This is a flag like -a, -l, -al, etc.
      for (int j = 1; tokens[i][j] != '\0'; j++) {
        if (tokens[i][j] == 'a')
          flaga = 1;
        else if (tokens[i][j] == 'l')
          flagl = 1;
      }
    } else {
      if (has_dir_arg) {
        printf("reveal: Invalid Syntax!\n");  // handles too many arguments.
        return;
      }
      target_dir = tokens[i];
      has_dir_arg = 1;
    }
  }
  if (target_dir == NULL) target_dir = ".";
  if (strcmp(target_dir, "~") == 0) {
    target_dir = home;
  } else if (strcmp(target_dir, "-") == 0) {
    if (prev_dir[0] == '\0') {
      printf("No such directory!\n");
      return;
    }
    target_dir = prev_dir;
  }

  DIR *dir = opendir(target_dir);
  if (dir == NULL) {
    printf("No such directory!\n");
    return;
  }

  struct dirent *entry;
  char *lex[4097];
  int count = 0;
  while ((entry = readdir(dir)) != NULL) {
    if (flaga == 0 && entry->d_name[0] == '.') continue;

    lex[count] = strdup(entry->d_name);
    count++;
  }
  closedir(dir);

  qsort(lex, count, sizeof(char *), cmp);
  if (flagl == 1) {
    for (int i = 0; i < count; i++) printf("%s\n", lex[i]);
  } else {
    if (count > 0) {
      for (int i = 0; i < count - 1; i++) printf("%s ", lex[i]);
      printf("%s", lex[count - 1]);
    }
    printf("\n");
  }
  for (int i = 0; i < count; i++) free(lex[i]);
}

void log_cmd(char *tokens[]) {
  // printf("executung\n");
  // log
  if (tokens[1] == NULL) {
    for (int i = 0; i < history_count; i++) printf("%s\n", history[i]);
    return;
  }
  // log purge
  if (strcmp(tokens[1], "purge") == 0) {
    for (int i = 0; i < history_count; i++) {
      free(history[i]);
      history[i] = NULL;
    }
    history_count = 0;
    save_history();
    return;
  }
  // log execute index
  if (strcmp(tokens[1], "execute") == 0 && tokens[2] != NULL) {
    // printf("qoho\n");
    int index = atoi(tokens[2]);
    if (index < 1 || index > history_count) {
      // printf("%d %d\n",index,history_count);
      return;
    }
    // printf("%d\n",history_count-index);
    char *command = strdup(history[history_count - index]);
    char *new_tokens[4097];
    tokenize(command, new_tokens);
    if (new_tokens[0] != NULL) {
      if (strcmp(new_tokens[0], "hop") == 0) {
        hop_cmd(new_tokens);
      } else if (strcmp(new_tokens[0], "reveal") == 0) {
        reveal_cmd(new_tokens);
      } else if (strcmp(new_tokens[0], "log") == 0) {
        log_cmd(new_tokens);
      } else {
        execvp(new_tokens[0], new_tokens);
        fprintf(stderr, "Command not found!\n");
        _exit(1);
      }
    }
    free(command);
    for (int i = 0; new_tokens[i] != NULL; i++) {
      free(new_tokens[i]);
    }
    return;
  }
}

void save_history() {
  FILE *f = fopen(".shell_history", "w");
  if (f == NULL) {
    return;
  }
  for (int i = 0; i < history_count; i++) {
    if (history[i] != NULL) {
      fputs(history[i], f);
      fputs("\n", f);
    }
  }
  fclose(f);
}

void load_history() {
  FILE *f = fopen(".shell_history", "r");
  if (f == NULL) {
    return;
  }
  char line[4097];
  while (fgets(line, sizeof(line), f) != NULL) {
    line[strcspn(line, "\n")] = 0;
    if (history_count < 15) {
      history[history_count++] = strdup(line);
    } else {
      free(history[0]);
      for (int i = 1; i < 15; i++) {
        history[i - 1] = history[i];
      }
      history[14] = strdup(line);
    }
  }
  fclose(f);
}
