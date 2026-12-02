#define _POSIX_C_SOURCE 200809L
#include "contracts.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef LOAD_AT_RUNTIME
#include <dlfcn.h>
#endif

typedef float (*Operation)(float, float);

typedef struct {
    Operation derivative;
    Operation square;
#ifdef LOAD_AT_RUNTIME
    void *handle;
    int index;
#endif
} Library;

#ifdef LOAD_AT_RUNTIME
static Operation find_operation(void *handle, const char *name) {
    void *symbol = dlsym(handle, name);
    if (symbol == NULL) {
        const char *error = dlerror();
        fprintf(stderr, "%s: %s\n", name, error ? error : "символ недоступен");
        return NULL;
    }

    // POSIX разрешает использовать адрес из dlsym для вызова функции.
    Operation operation;
    _Static_assert(sizeof(operation) == sizeof(symbol), "dlsym pointer size");
    memcpy(&operation, &symbol, sizeof(operation));
    return operation;
}

static int load_library(Library *library, int index) {
    const char *path = index == 0 ? "./" LIBRARY1 : "./" LIBRARY2;
    void *handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (handle == NULL) {
        fprintf(stderr, "%s\n", dlerror());
        return 0;
    }

    Operation derivative = find_operation(handle, "Derivative");
    Operation square = find_operation(handle, "Square");
    if (derivative == NULL || square == NULL) {
        dlclose(handle);
        return 0;
    }

    if (library->handle != NULL) dlclose(library->handle);
    *library = (Library){derivative, square, handle, index};
    return 1;
}
#endif

static int read_number(const char *token, float *number) {
    if (token == NULL) return 0;
    char *end;
    *number = strtof(token, &end);
    return end != token && *end == '\0' && isfinite(*number);
}

int main(void) {
#ifdef LOAD_AT_RUNTIME
    Library library = {0};
    if (!load_library(&library, 0)) return 1;
#else
    const Library library = {Derivative, Square};
#endif

    const char spaces[] = " \t\r\n\v\f";
    char *line = NULL;
    size_t capacity = 0;
    while (getline(&line, &capacity, stdin) != -1) {
        const char *command = strtok(line, spaces);
        if (command == NULL) continue;

        const char *first = strtok(NULL, spaces);
        if (strcmp(command, "0") == 0 && first == NULL) {
#ifdef LOAD_AT_RUNTIME
            if (load_library(&library, 1 - library.index)) {
                fprintf(stderr, "Реализация %d\n", library.index + 1);
            }
#else
            fprintf(stderr, "Переключение доступно в lab5_dynamic.\n");
#endif
            continue;
        }

        float a, b;
        if (command[1] == '\0' && read_number(first, &a) &&
            read_number(strtok(NULL, spaces), &b) && strtok(NULL, spaces) == NULL) {
            if (*command == '1' && b != 0.0f) {
                printf("%.9g\n", library.derivative(a, b));
                continue;
            }
            if (*command == '2' && a >= 0.0f && b >= 0.0f) {
                printf("%.9g\n", library.square(a, b));
                continue;
            }
        }
        fprintf(stderr, "Введите 1 A deltaX (deltaX != 0), 2 A B (A, B >= 0) или 0.\n");
    }

    int failed = !feof(stdin);
    if (failed) perror("getline");
    free(line);
#ifdef LOAD_AT_RUNTIME
    dlclose(library.handle);
#endif
    return failed;
}
