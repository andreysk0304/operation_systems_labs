#define _POSIX_C_SOURCE 200809L
#include "shared.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef CHILD1_PATH
#define CHILD1_PATH "./child1"
#endif
#ifndef CHILD2_PATH
#define CHILD2_PATH "./child2"
#endif

static volatile sig_atomic_t interrupted = 0;

static void handle_interrupt(int number) {
    interrupted = number;
}

static pid_t start_child(const char *program, int fd) {
    char argument[32];
    snprintf(argument, sizeof(argument), "%d", fd);
    pid_t pid = fork();
    if (pid == -1) {
        perror("fork");
    } else if (pid == 0) {
        execl(program, program, argument, (char *)NULL);
        perror(program);
        _exit(1);
    }
    return pid;
}

static int wait_child(pid_t *child, int number) {
    int status;
    pid_t pid;
    do {
        pid = waitpid(*child, &status, 0);
    } while (pid == -1 && errno == EINTR && interrupted == 0);

    if (pid == -1) {
        if (errno == ECHILD) *child = -1;
        if (interrupted == 0) perror("waitpid");
        return -1;
    }
    *child = -1;
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        fprintf(stderr, "child%d завершился с ошибкой.\n", number);
        return -1;
    }
    return 0;
}

static int stop_children(pid_t children[2]) {
    int result = 0;
    for (int i = 0; i < 2; i++) {
        if (children[i] == -1) continue;
        if (kill(children[i], SIGKILL) == -1 && errno != ESRCH) {
            perror("kill cleanup");
            result = -1;
        }
        pid_t pid;
        do {
            pid = waitpid(children[i], NULL, 0);
        } while (pid == -1 && errno == EINTR);
        if (pid == -1 && errno != ECHILD) {
            perror("waitpid cleanup");
            result = -1;
        }
        children[i] = -1;
    }
    return result;
}

static int process_line(const char *data, int newline) {
    SharedFile file = {-1, 0, NULL};
    pid_t children[2] = {-1, -1};
    int result = -1;
    if (shared_create(&file, data) == -1) return -1;

    children[0] = start_child(CHILD1_PATH, file.fd);
    if (children[0] == -1) goto cleanup;
    children[1] = start_child(CHILD2_PATH, file.fd);
    if (children[1] == -1) goto cleanup;

    for (int i = 0; i < 2; i++) {
        if (interrupted != 0) goto cleanup;
        if (kill(children[i], SIGUSR1) == -1) {
            perror("kill SIGUSR1");
            goto cleanup;
        }
        if (wait_child(&children[i], i + 1) == -1) goto cleanup;
    }

    if (printf("Результат: %ls%s", file.text, newline ? "\n" : "") < 0 ||
        fflush(stdout) == EOF) {
        perror("Вывод результата");
        goto cleanup;
    }
    result = 0;

cleanup:
    if (stop_children(children) == -1) result = -1;
    if (shared_close(&file) == -1) result = -1;
    return result;
}

int main(void) {
    if (use_utf8_locale() == -1 || block_start_signal() == -1) return 1;
    struct sigaction action = {0};
    action.sa_handler = handle_interrupt;
    if (sigemptyset(&action.sa_mask) == -1 ||
        sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1 ||
        signal(SIGPIPE, SIG_IGN) == SIG_ERR) {
        perror("Настройка сигналов");
        return 1;
    }

    char *input = NULL;
    size_t capacity = 0;
    int result = 0;
    while (interrupted == 0) {
        if (isatty(STDIN_FILENO)) {
            if (printf("Введите строку: ") < 0 || fflush(stdout) == EOF) {
                perror("Вывод приглашения");
                result = 1;
                break;
            }
        }
        ssize_t size = getline(&input, &capacity, stdin);
        if (size == -1) {
            if (interrupted == 0 && ferror(stdin)) {
                perror("getline");
                result = 1;
            }
            break;
        }
        if (memchr(input, '\0', (size_t)size) != NULL) {
            fprintf(stderr, "Во входной строке есть нулевой байт.\n");
            result = 1;
            break;
        }
        int newline = size > 0 && input[size - 1] == '\n';
        if (newline) input[size - 1] = '\0';
        if (process_line(input, newline) == -1) {
            result = 1;
            break;
        }
    }
    free(input);
    return interrupted != 0 ? 128 + interrupted : result;
}
