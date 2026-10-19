#ifndef LAB2_IO_H
#define LAB2_IO_H

#include <stddef.h>

int write_all(int fd, const char *data, size_t size);
int close_fd(int *fd);

#endif
