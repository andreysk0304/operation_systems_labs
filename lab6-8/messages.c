#define _POSIX_C_SOURCE 200809L
#include "messages.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void *open_socket(void *context, int type) {
    void *socket = zmq_socket(context, type);
    if (socket == NULL) return NULL;

    int linger = 0;
    int timeout = REQUEST_TIMEOUT;
    if (zmq_setsockopt(socket, ZMQ_LINGER, &linger, sizeof(linger)) == -1 ||
        zmq_setsockopt(socket, ZMQ_SNDTIMEO, &timeout, sizeof(timeout)) == -1) {
        zmq_close(socket);
        return NULL;
    }
    return socket;
}

void *open_router(void *context, const char *directory, int id) {
    char address[96];
    snprintf(address, sizeof(address), "ipc://%s/%d", directory, id);
    void *router = open_socket(context, ZMQ_ROUTER);
    if (router == NULL) return NULL;

    int enabled = 1;
    if (zmq_setsockopt(router, ZMQ_ROUTER_MANDATORY, &enabled, sizeof(enabled)) == -1 ||
        zmq_setsockopt(router, ZMQ_ROUTER_HANDOVER, &enabled, sizeof(enabled)) == -1 ||
        zmq_bind(router, address) == -1) {
        zmq_close(router);
        return NULL;
    }
    return router;
}

void *open_parent(void *context, const char *directory, int id, int parent) {
    char address[96];
    snprintf(address, sizeof(address), "ipc://%s/%d", directory, parent);
    void *socket = open_socket(context, ZMQ_DEALER);
    if (socket == NULL) return NULL;

    unsigned char identity[1 + sizeof(id)] = {1};
    memcpy(identity + 1, &id, sizeof(id));
    if (zmq_setsockopt(socket, ZMQ_ROUTING_ID, identity, sizeof(identity)) == -1 ||
        zmq_connect(socket, address) == -1) {
        zmq_close(socket);
        return NULL;
    }
    return socket;
}

int send_to_child(void *router, int id, const void *data, size_t size) {
    unsigned char identity[1 + sizeof(id)] = {1};
    memcpy(identity + 1, &id, sizeof(id));
    if (zmq_send(router, identity, sizeof(identity), ZMQ_SNDMORE) == -1) return -1;
    return zmq_send(router, data, size, 0) == -1 ? -1 : 0;
}

int receive_child_message(void *router, Message *message) {
    unsigned char identity[1 + sizeof(int)];
    if (zmq_recv(router, identity, sizeof(identity), 0) == -1) return 0;
    return zmq_recv(router, message, sizeof(*message), 0) == (int)sizeof(*message);
}

void unlink_endpoint(const char *directory, int id) {
    char path[96];
    snprintf(path, sizeof(path), "%s/%d", directory, id);
    unlink(path);
}
