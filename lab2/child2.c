#define _POSIX_C_SOURCE 200809L
#include "io.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(void) {
    char *line = NULL;
    size_t capacity = 0;
    ssize_t size = getline(&line, &capacity, stdin);
    if (size == -1) {
        if (ferror(stdin)) perror("child2: getline");
        else fprintf(stderr, "child2: нет входных данных\n");
        free(line);
        return 1;
    }

    for (ssize_t i = 0; i < size; i++) {
        if (line[i] != '\n' && isspace((unsigned char)line[i])) line[i] = '_';
    }
    int result = write_all(STDOUT_FILENO, line, (size_t)size);
    if (result == -1) perror("child2: write");
    free(line);
    return result == -1;
}
