#define _POSIX_C_SOURCE 200809L
#include "shared.h"

#include <stdio.h>
#include <wctype.h>

int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Запуск: %s дескриптор_файла (из lab4)\n", argv[0]);
        return 1;
    }
    SharedFile file = {-1, 0, NULL};
    if (use_utf8_locale() == -1 || shared_open(&file, argv[1]) == -1) return 1;
    int result = wait_for_start();
    if (result == 0) {
        for (size_t i = 0; file.text[i] != L'\0'; i++) {
            if (iswspace((wint_t)file.text[i])) file.text[i] = L'_';
        }
    }
    if (shared_close(&file) == -1) result = -1;
    return result == -1;
}
