#define _POSIX_C_SOURCE 200809L
#include "io.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>

int close_pipes(int pipes[3][2], int keep_read, int keep_write) {
    int result = 0;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 2; j++) {
            if (pipes[i][j] != keep_read && pipes[i][j] != keep_write) {
                if (close_fd(&pipes[i][j]) == -1) result = -1;
            }
        }
    }
    return result;
}

pid_t start_child(const char *program, int pipes[3][2], int index) {
    pid_t pid = fork();
    if (pid == -1) {
        perror("fork");
    } else if (pid == 0) {
        if (dup2(pipes[index][0], STDIN_FILENO) == -1 ||
            dup2(pipes[index + 1][1], STDOUT_FILENO) == -1) {
            perror("dup2");
            _exit(1);
        }
        if (close_pipes(pipes, STDIN_FILENO, STDOUT_FILENO) == -1) _exit(1);

        execl(program, program, (char *)NULL);
        perror(program);
        _exit(1);
    }
    return pid;
}

int wait_children(pid_t children[2]) {
    int result = 0;
    for (int i = 0; i < 2; i++) {
        if (children[i] == -1) continue;
        int status;
        pid_t pid;
        do {
            pid = waitpid(children[i], &status, 0);
        } while (pid == -1 && errno == EINTR);

        if (pid == -1) {
            perror("waitpid");
            result = -1;
        } else if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
            fprintf(stderr, "child%d завершился с ошибкой\n", i + 1);
            result = -1;
        }
    }
    return result;
}

ssize_t process_line(int pipes[3][2], pid_t children[2], const char *input, size_t size, char **output) {
    for (int i = 0; i < 3; i++) {
        if (pipe(pipes[i]) == -1) {
            perror("pipe");
            return -1;
        }
    }
    children[0] = start_child(CHILD1_PATH, pipes, 0);
    if (children[0] == -1) return -1;
    children[1] = start_child(CHILD2_PATH, pipes, 1);
    if (children[1] == -1) return -1;

    if (close_pipes(pipes, pipes[2][0], pipes[0][1]) == -1) return -1;
    if (write_all(pipes[0][1], input, size) == -1) {
        perror("write input");
        return -1;
    }
    if (close_fd(&pipes[0][1]) == -1) return -1;

    FILE *stream = fdopen(pipes[2][0], "r");
    if (stream == NULL) {
        perror("fdopen");
        return -1;
    }
    pipes[2][0] = -1;
    size_t capacity = 0;
    ssize_t length = getline(output, &capacity, stream);
    if (length == -1) {
        if (ferror(stream)) perror("getline result");
        else fprintf(stderr, "Результат не получен\n");
    }
    if (fclose(stream) == EOF) {
        perror("fclose");
        return -1;
    }
    return length;
}

int main(void) {
    char *input = NULL;
    size_t capacity = 0;
    int result = 0;

    if (signal(SIGPIPE, SIG_IGN) == SIG_ERR) {
        perror("signal");
        return 1;
    }
    while (1) {
        if (isatty(STDIN_FILENO)) {
            const char prompt[] = "Введите строку: ";
            if (write_all(STDOUT_FILENO, prompt, sizeof(prompt) - 1) == -1) {
                perror("write prompt");
                result = 1;
                break;
            }
        }
        ssize_t size = getline(&input, &capacity, stdin);
        if (size == -1) {
            if (ferror(stdin)) {
                perror("getline input");
                result = 1;
            }
            break;
        }

        int pipes[3][2] = {{-1, -1}, {-1, -1}, {-1, -1}};
        pid_t children[2] = {-1, -1};
        char *output = NULL;
        ssize_t length = process_line(pipes, children, input, (size_t)size, &output);

        int closed = close_pipes(pipes, -1, -1);
        int waited = wait_children(children);
        if (length == -1 || closed == -1 || waited == -1) {
            free(output);
            result = 1;
            break;
        }
        const char prefix[] = "Результат: ";
        if (write_all(STDOUT_FILENO, prefix, sizeof(prefix) - 1) == -1 ||
            write_all(STDOUT_FILENO, output, (size_t)length) == -1) {
            perror("write result");
            result = 1;
        }
        free(output);
        if (result != 0) break;
    }
    free(input);
    return result;
}
