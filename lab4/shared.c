#define _POSIX_C_SOURCE 200809L
#include "shared.h"

#include <errno.h>
#include <limits.h>
#include <locale.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

int shared_close(SharedFile *file) {
    int result = 0;
    if (file->text != NULL) {
        if (munmap(file->text, file->size) == -1) {
            perror("munmap");
            result = -1;
        }
        file->text = NULL;
    }
    if (file->fd != -1) {
        if (close(file->fd) == -1) {
            perror("close");
            result = -1;
        }
        file->fd = -1;
    }
    return result;
}

int shared_create(SharedFile *file, const char *data) {
    size_t length = mbstowcs(NULL, data, 0);
    if (length == (size_t)-1) {
        fprintf(stderr, "Некорректная строка UTF-8.\n");
        return -1;
    }
    if (length > SIZE_MAX / sizeof(wchar_t) - 1) {
        fprintf(stderr, "Строка слишком длинная.\n");
        return -1;
    }
    file->size = (length + 1) * sizeof(wchar_t);
    off_t size = (off_t)file->size;
    if (size < 0 || (size_t)size != file->size) {
        fprintf(stderr, "Строка слишком длинная.\n");
        return -1;
    }

    char path[] = "/tmp/osi_lab4_XXXXXX";
    file->fd = mkstemp(path);
    if (file->fd == -1) {
        perror("mkstemp");
        return -1;
    }
    if (unlink(path) == -1) {
        perror("unlink");
        shared_close(file);
        return -1;
    }
    if (ftruncate(file->fd, size) == -1) {
        perror("ftruncate");
        shared_close(file);
        return -1;
    }
    file->text = mmap(NULL, file->size, PROT_READ | PROT_WRITE,
                      MAP_SHARED, file->fd, 0);
    if (file->text == MAP_FAILED) {
        file->text = NULL;
        perror("mmap");
        shared_close(file);
        return -1;
    }
    if (mbstowcs(file->text, data, length + 1) == (size_t)-1) {
        fprintf(stderr, "Некорректная строка UTF-8.\n");
        shared_close(file);
        return -1;
    }
    return 0;
}

int shared_open(SharedFile *file, const char *argument) {
    char *end;
    errno = 0;
    long fd = strtol(argument, &end, 10);
    if (errno != 0 || end == argument || *end != '\0' || fd < 0 || fd > INT_MAX) {
        fprintf(stderr, "Некорректный дескриптор отображаемого файла.\n");
        return -1;
    }
    file->fd = (int)fd;
    struct stat info;
    if (fstat(file->fd, &info) == -1) {
        perror("fstat");
        shared_close(file);
        return -1;
    }
    if (info.st_size < (off_t)sizeof(wchar_t) ||
        (uintmax_t)info.st_size > SIZE_MAX || info.st_size % sizeof(wchar_t) != 0) {
        fprintf(stderr, "Некорректный размер отображаемого файла.\n");
        shared_close(file);
        return -1;
    }
    file->size = (size_t)info.st_size;
    file->text = mmap(NULL, file->size, PROT_READ | PROT_WRITE,
                      MAP_SHARED, file->fd, 0);
    if (file->text == MAP_FAILED) {
        file->text = NULL;
        perror("mmap");
        shared_close(file);
        return -1;
    }
    if (file->text[file->size / sizeof(wchar_t) - 1] != L'\0') {
        fprintf(stderr, "В строке нет завершающего нуля.\n");
        shared_close(file);
        return -1;
    }
    return 0;
}

int block_start_signal(void) {
    sigset_t signals;
    if (sigemptyset(&signals) == -1 || sigaddset(&signals, SIGUSR1) == -1) {
        perror("sigset");
        return -1;
    }
    if (sigprocmask(SIG_BLOCK, &signals, NULL) == -1) {
        perror("sigprocmask");
        return -1;
    }
    return 0;
}

int wait_for_start(void) {
    sigset_t signals;
    if (sigemptyset(&signals) == -1 || sigaddset(&signals, SIGUSR1) == -1) {
        perror("sigset");
        return -1;
    }
    int received;
    int error = sigwait(&signals, &received);
    if (error != 0) {
        fprintf(stderr, "sigwait: %s\n", strerror(error));
        return -1;
    }
    return 0;
}

int use_utf8_locale(void) {
    if (setlocale(LC_CTYPE, "C.UTF-8") == NULL &&
        setlocale(LC_CTYPE, "en_US.UTF-8") == NULL) {
        fprintf(stderr, "Локаль UTF-8 недоступна.\n");
        return -1;
    }
    return 0;
}
