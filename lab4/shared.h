#ifndef LAB4_SHARED_H
#define LAB4_SHARED_H

#include <signal.h>
#include <stddef.h>
#include <wchar.h>

typedef struct {
    int fd;
    size_t size;
    wchar_t *text;
} SharedFile;

int shared_create(SharedFile *file, const char *data);
int shared_open(SharedFile *file, const char *argument);
int shared_close(SharedFile *file);
int block_start_signal(void);
int wait_for_start(void);
int use_utf8_locale(void);

#endif
