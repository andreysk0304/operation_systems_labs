#ifndef LAB6_8_MESSAGES_H
#define LAB6_8_MESSAGES_H

#include <stddef.h>
#include <stdint.h>
#include <zmq.h>

enum {
    ROOT_ID = -1,
    BATCH_SIZE = 4096,
    MAX_NUMBERS = 100000000,
    REQUEST_TIMEOUT = 1500
};

enum {
    READY,
    PING,
    PONG,
    SUM_PART,
    SUM_END,
    SUM_RESULT,
    MOVE,
    MOVED,
    UNAVAILABLE
};

// Запрос содержит заголовок, оставшиеся ID маршрута и числа для сложения.
// Ответ состоит только из заголовка.
typedef struct {
    uint64_t serial;
    int64_t value;
    int kind;
    int hops;
} Message;

void *open_router(void *context, const char *directory, int id);
void *open_parent(void *context, const char *directory, int id, int parent);
int send_to_child(void *router, int id, const void *data, size_t size);
int receive_child_message(void *router, Message *message);
void unlink_endpoint(const char *directory, int id);
int worker(int id, int parent, const char *directory, uint64_t serial);

#endif
