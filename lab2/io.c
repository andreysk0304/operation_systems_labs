#include "io.h"

#include <errno.h>
#include <stdio.h>
#include <unistd.h>

int write_all(int fd, const char *data, size_t size) {
    while (size > 0) {
        ssize_t count = write(fd, data, size);
        if (count == -1 && errno == EINTR) continue;
        if (count <= 0) {
            if (count == 0) errno = EIO;
            return -1;
        }
        data += count;
        size -= (size_t)count;
    }
    return 0;
}

int close_fd(int *fd) {
    if (*fd == -1) return 0;
    int result = close(*fd);
    *fd = -1;
    if (result == -1) perror("close");
    return result;
}
