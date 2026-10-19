#include <locale.h>
#include <stdio.h>
#include <wchar.h>
#include <wctype.h>

int main(void) {
    if (setlocale(LC_CTYPE, "C.UTF-8") == NULL &&
        setlocale(LC_CTYPE, "en_US.UTF-8") == NULL) {
        fprintf(stderr, "child1: локаль UTF-8 недоступна\n");
        return 1;
    }

    wint_t c;
    while ((c = fgetwc(stdin)) != WEOF) {
        if (fputwc(towlower(c), stdout) == WEOF) {
            perror("child1: fputwc");
            return 1;
        }
    }
    if (ferror(stdin)) {
        perror("child1: fgetwc");
        return 1;
    }
    if (fflush(stdout) == EOF) {
        perror("child1: fflush");
        return 1;
    }
    return 0;
}
