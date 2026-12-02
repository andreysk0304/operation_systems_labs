#include "messages.h"

#include <errno.h>
#include <string.h>

static void reply(void *parent, uint64_t serial, int kind, int64_t value) {
    Message message = {.serial = serial, .kind = kind, .value = value};
    zmq_send(parent, &message, sizeof(message), 0);
}

int worker(int id, int parent_id, const char *directory, uint64_t serial) {
    void *context = zmq_ctx_new();
    if (context == NULL) return 1;
    void *router = open_router(context, directory, id);
    void *parent = router == NULL ? NULL : open_parent(context, directory, id, parent_id);
    if (parent == NULL) {
        if (router != NULL) zmq_close(router);
        zmq_ctx_term(context);
        return 1;
    }

    reply(parent, serial, READY, 0);
    uint64_t sum_serial = 0;
    int64_t sum = 0;
    int64_t count = 0;

    zmq_pollitem_t sockets[] = {{parent, 0, ZMQ_POLLIN, 0}, {router, 0, ZMQ_POLLIN, 0}};
    for (;;) {
        if (zmq_poll(sockets, 2, -1) == -1) {
            if (errno == EINTR) continue;
            break;
        }

        if (sockets[1].revents & ZMQ_POLLIN) {
            Message message;
            if (receive_child_message(router, &message)) {
                zmq_send(parent, &message, sizeof(message), 0);
            }
        }
        if (!(sockets[0].revents & ZMQ_POLLIN)) continue;

        zmq_msg_t frame;
        zmq_msg_init(&frame);
        if (zmq_msg_recv(&frame, parent, 0) < (int)sizeof(Message)) {
            zmq_msg_close(&frame);
            continue;
        }
        unsigned char *data = zmq_msg_data(&frame);
        size_t size = zmq_msg_size(&frame);
        Message message;
        memcpy(&message, data, sizeof(message));

        if (message.hops > 0) {
            int next;
            memcpy(&next, data + sizeof(message), sizeof(next));
            message.hops--;
            // Сдвигаем заголовок на место уже пройденного шага.
            memcpy(data + sizeof(next), &message, sizeof(message));
            if (send_to_child(router, next, data + sizeof(next), size - sizeof(next)) == -1 &&
                message.kind != SUM_PART) {
                reply(parent, message.serial, UNAVAILABLE, 0);
            }
        } else if (message.kind == SUM_PART) {
            if (sum_serial != message.serial) {
                sum_serial = message.serial;
                sum = count = 0;
            }
            for (size_t offset = sizeof(message); offset < size; offset += sizeof(int)) {
                int number;
                memcpy(&number, data + offset, sizeof(number));
                sum += number;
                count++;
            }
        } else if (message.kind == SUM_END) {
            if (sum_serial == message.serial && count == message.value) {
                reply(parent, message.serial, SUM_RESULT, sum);
            } else {
                reply(parent, message.serial, UNAVAILABLE, 0);
            }
        } else if (message.kind == PING) {
            reply(parent, message.serial, PONG, 0);
        } else if (message.kind == MOVE) {
            void *new_parent = open_parent(context, directory, id, (int)message.value);
            if (new_parent == NULL) {
                reply(parent, message.serial, UNAVAILABLE, 0);
            } else {
                zmq_close(parent);
                parent = new_parent;
                sockets[0].socket = parent;
                reply(parent, message.serial, MOVED, 0);
            }
        }
        zmq_msg_close(&frame);
    }

    zmq_close(parent);
    zmq_close(router);
    zmq_ctx_term(context);
    return 1;
}
