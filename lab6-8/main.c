#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include "messages.h"

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

enum { UNUSED = -2, WORD_SIZE = 32 };

typedef struct {
    int id;
    int parent;
    pid_t pid;
} Node;

typedef struct Pending {
    uint64_t serial;
    int node;
    int64_t deadline;
    struct Pending *next;
} Pending;

typedef struct {
    void *router;
    const char *program;
    const char *directory;
    Node *nodes;
    int count;
    int capacity;
    unsigned char *frame;
    uint64_t serial;
    Pending *pending;
} Control;

typedef struct {
    unsigned char buffer[16384];
    size_t position;
    size_t size;
    int line_end;
    int eof;
    int failed;
} Input;

typedef struct {
    int first;
    int hops;
} Route;

static volatile sig_atomic_t interrupted;

static void handle_signal(int number) {
    interrupted = number;
}

static int64_t now_ms(void) {
    struct timespec time;
    clock_gettime(CLOCK_MONOTONIC, &time);
    return (int64_t)time.tv_sec * 1000 + time.tv_nsec / 1000000;
}

static int parse_int(const char *text, int *value) {
    char *end;
    errno = 0;
    long number = strtol(text, &end, 10);
    if (errno != 0 || text == end || *end != '\0' ||
        number < INT_MIN || number > INT_MAX) return 0;
    *value = (int)number;
    return 1;
}

static int find_node(const Control *control, int id) {
    for (int i = 0; i < control->count; i++) {
        if (control->nodes[i].parent != UNUSED && control->nodes[i].id == id) return i;
    }
    return -1;
}

static int reserve_node(Control *control) {
    for (int i = 0; i < control->count; i++) {
        if (control->nodes[i].parent == UNUSED) return i;
    }
    if (control->count == control->capacity) {
        if (control->capacity > INT_MAX / 2) return -1;
        int capacity = control->capacity ? 2 * control->capacity : 16;
        Node *nodes = realloc(control->nodes, (size_t)capacity * sizeof(*nodes));
        if (nodes == NULL) return -1;
        control->nodes = nodes;

        size_t size = sizeof(Message) + ((size_t)capacity + BATCH_SIZE) * sizeof(int);
        unsigned char *frame = realloc(control->frame, size);
        if (frame == NULL) return -1;
        control->frame = frame;
        control->capacity = capacity;
    }
    return control->count++;
}

static void reap_workers(Control *control) {
    pid_t pid;
    while ((pid = waitpid(-1, NULL, WNOHANG)) > 0) {
        for (int i = 0; i < control->count; i++) {
            Node *node = &control->nodes[i];
            if (node->pid != pid) continue;
            node->pid = 0;
            unlink_endpoint(control->directory, node->id);
            break;
        }
    }
}

static void stop_worker(Control *control, int index) {
    Node *node = &control->nodes[index];
    if (node->pid == 0) return;
    kill(node->pid, SIGKILL);
    while (waitpid(node->pid, NULL, 0) == -1 && errno == EINTR) {}
    node->pid = 0;
    unlink_endpoint(control->directory, node->id);
}

static int branch_depth(const Control *control, int index) {
    int depth = 0;
    for (; index >= 0; index = control->nodes[index].parent) {
        if (control->nodes[index].pid == 0) return -1;
        depth++;
    }
    return depth;
}

static Route route_to(Control *control, int index) {
    int depth = branch_depth(control, index);
    if (depth < 1) return (Route){.first = ROOT_ID};

    // Маршрут идёт от корня к цели, а в таблице хранятся ссылки на родителей.
    for (int hop = depth - 1; hop > 0; hop--) {
        Node *node = &control->nodes[index];
        size_t offset = sizeof(Message) + (size_t)(hop - 1) * sizeof(int);
        memcpy(control->frame + offset, &node->id, sizeof(node->id));
        index = node->parent;
    }
    return (Route){.first = control->nodes[index].id, .hops = depth - 1};
}

static int send_request(Control *control, Route route, Message message,
                        const int *numbers, size_t count) {
    if (route.first == ROOT_ID) return 0;
    message.hops = route.hops;
    size_t header_size = sizeof(message) + (size_t)route.hops * sizeof(int);
    memcpy(control->frame, &message, sizeof(message));
    if (count != 0) memcpy(control->frame + header_size, numbers, count * sizeof(int));
    return send_to_child(control->router, route.first, control->frame,
                         header_size + count * sizeof(int)) == 0;
}

static void finish_request(Control *control, Pending **link, int success, int64_t sum) {
    Pending *request = *link;
    int id = control->nodes[request->node].id;
    if (success) {
        printf("Ok:%d: %" PRId64 "\n", id, sum);
    } else {
        printf("Error:%d: Node is unavailable\n", id);
    }
    *link = request->next;
    free(request);
}

static void report_result(Control *control, Message message) {
    if (message.kind != SUM_RESULT && message.kind != UNAVAILABLE) return;
    for (Pending **link = &control->pending; *link != NULL; link = &(*link)->next) {
        if ((*link)->serial != message.serial) continue;
        finish_request(control, link, message.kind == SUM_RESULT, message.value);
        return;
    }
}

static void check_pending(Control *control) {
    reap_workers(control);
    int64_t now = now_ms();
    Pending **link = &control->pending;
    while (*link != NULL) {
        Pending *request = *link;
        if (request->deadline <= now || branch_depth(control, request->node) < 0) {
            finish_request(control, link, 0, 0);
        } else {
            link = &request->next;
        }
    }
}

static int wait_for_reply(Control *control, uint64_t serial, int kind) {
    int64_t deadline = now_ms() + REQUEST_TIMEOUT;
    zmq_pollitem_t socket = {control->router, 0, ZMQ_POLLIN, 0};
    while (!interrupted) {
        long remaining = (long)(deadline - now_ms());
        if (remaining <= 0) break;
        int ready = zmq_poll(&socket, 1, remaining);
        if (ready == -1 && errno == EINTR) continue;
        if (ready <= 0) break;
        Message reply;
        if (receive_child_message(control->router, &reply)) {
            if (reply.serial == serial) return reply.kind == kind;
            report_result(control, reply);
        }
    }
    return 0;
}

static int ask_node(Control *control, int node, int command, int64_t value, int answer) {
    Message message = {.serial = ++control->serial, .kind = command, .value = value};
    return send_request(control, route_to(control, node), message, NULL, 0) &&
           wait_for_reply(control, message.serial, answer);
}

static void drain_requests(Control *control) {
    zmq_pollitem_t socket = {control->router, 0, ZMQ_POLLIN, 0};
    while (control->pending != NULL && !interrupted) {
        while (zmq_poll(&socket, 1, 0) > 0) {
            Message reply;
            if (receive_child_message(control->router, &reply)) report_result(control, reply);
        }
        check_pending(control);
        if (control->pending == NULL) break;
        if (zmq_poll(&socket, 1, 100) == -1 && errno != EINTR) break;
    }
}

static void create_node(Control *control, int id, int parent_id) {
    if (id == ROOT_ID || find_node(control, id) >= 0) {
        puts("Error: Already exists");
        return;
    }
    int parent = find_node(control, parent_id);
    if (parent_id != ROOT_ID && parent < 0) {
        puts("Error: Parent not found");
        return;
    }
    if (parent >= 0 && !ask_node(control, parent, PING, 0, PONG)) {
        puts("Error: Parent is unavailable");
        return;
    }

    int slot = reserve_node(control);
    if (slot < 0) {
        puts("Error: Out of memory");
        return;
    }
    Node *node = &control->nodes[slot];
    *node = (Node){.id = id, .parent = UNUSED};
    uint64_t serial = ++control->serial;
    char id_text[WORD_SIZE], parent_text[WORD_SIZE], serial_text[WORD_SIZE];
    snprintf(id_text, sizeof(id_text), "%d", id);
    snprintf(parent_text, sizeof(parent_text), "%d", parent_id);
    snprintf(serial_text, sizeof(serial_text), "%" PRIu64, serial);
    char *args[] = {(char *)control->program, "--worker", id_text, parent_text,
                    (char *)control->directory, serial_text, NULL};
    int error = posix_spawnp(&node->pid, control->program, NULL, NULL, args, environ);
    if (error != 0) {
        node->pid = 0;
        printf("Error: %s\n", strerror(error));
        return;
    }
    if (!wait_for_reply(control, serial, READY)) {
        stop_worker(control, slot);
        puts("Error: Worker did not start");
        return;
    }
    node->parent = parent;
    printf("Ok: %ld\n", (long)node->pid);
}

static void remove_node(Control *control, int id) {
    int index = find_node(control, id);
    if (index < 0) {
        puts("Error: Not found");
        return;
    }
    if (!ask_node(control, index, PING, 0, PONG)) {
        puts("Error: Node is unavailable");
        return;
    }
    drain_requests(control);
    int parent = control->nodes[index].parent;
    int parent_id = parent < 0 ? ROOT_ID : control->nodes[parent].id;
    for (int i = 0; i < control->count; i++) {
        Node *child = &control->nodes[i];
        if (child->parent != index) continue;
        if (child->pid != 0 && !ask_node(control, i, MOVE, parent_id, MOVED)) {
            reap_workers(control);
            if (child->pid != 0) {
                puts("Error: Could not move child");
                return;
            }
        }
        child->parent = parent;
    }
    stop_worker(control, index);
    control->nodes[index].parent = UNUSED;
    puts("Ok");
}

static void ping_all(Control *control) {
    if (control->count == 0) {
        puts("Ok: -1");
        return;
    }
    int *unavailable = malloc((size_t)control->count * sizeof(*unavailable));
    if (unavailable == NULL) {
        puts("Error: Out of memory");
        return;
    }
    int count = 0;
    for (int i = 0; i < control->count; i++) {
        reap_workers(control);
        Node *node = &control->nodes[i];
        if (node->parent == UNUSED || ask_node(control, i, PING, 0, PONG)) continue;
        unavailable[count++] = node->id;
    }
    for (int i = 0; i < count; i++) {
        printf("%s%d", i ? ";" : "Ok: ", unavailable[i]);
    }
    puts(count != 0 ? "" : "Ok: -1");
    free(unavailable);
}

static int peek_input(Control *control, Input *input) {
    zmq_pollitem_t sockets[] = {{control->router, 0, ZMQ_POLLIN, 0},
                                {NULL, STDIN_FILENO, ZMQ_POLLIN, 0}};
    while (input->position == input->size && !input->eof && !interrupted) {
        int ready = zmq_poll(sockets, 2, control->pending != NULL ? 100 : -1);
        if (ready == -1) {
            if (errno == EINTR) continue;
            perror("zmq_poll");
            input->eof = input->failed = 1;
            break;
        }
        if (sockets[0].revents & ZMQ_POLLIN) {
            Message reply;
            if (receive_child_message(control->router, &reply)) report_result(control, reply);
        } else if (control->pending != NULL) {
            check_pending(control);
        }
        if (sockets[1].revents & (ZMQ_POLLIN | ZMQ_POLLERR)) {
            ssize_t count = read(STDIN_FILENO, input->buffer, sizeof(input->buffer));
            if (count == -1 && errno == EINTR) continue;
            if (count <= 0) {
                input->eof = 1;
                if (count < 0) {
                    perror("read");
                    input->failed = 1;
                }
                break;
            }
            input->position = 0;
            input->size = (size_t)count;
        }
    }
    return input->eof || interrupted ? EOF : input->buffer[input->position];
}

static int read_word(Control *control, Input *input, char word[WORD_SIZE]) {
    if (input->line_end) return 0;
    int character = peek_input(control, input);
    while (character != EOF && character != '\n' && isspace(character)) {
        input->position++;
        character = peek_input(control, input);
    }
    if (character == EOF || character == '\n') {
        if (character == '\n') input->position++;
        input->line_end = 1;
        return 0;
    }

    size_t length = 0;
    int invalid = 0;
    while (character != EOF && !isspace(character)) {
        if (length + 1 == WORD_SIZE || character == '\0') {
            invalid = 1;
        } else {
            word[length++] = (char)character;
        }
        input->position++;
        character = peek_input(control, input);
    }
    word[invalid ? 0 : length] = '\0';
    return 1;
}

static int read_int(Control *control, Input *input, int *value) {
    char word[WORD_SIZE];
    return read_word(control, input, word) && parse_int(word, value);
}

static void execute(Control *control, Input *input, int id) {
    int index = find_node(control, id);
    if (index < 0) {
        printf("Error:%d: Not found\n", id);
        return;
    }
    Route route = route_to(control, index);
    if (route.first == ROOT_ID) {
        printf("Error:%d: Node is unavailable\n", id);
        return;
    }

    int count;
    if (!read_int(control, input, &count) || count < 1 || count > MAX_NUMBERS) {
        printf("Error:%d: Invalid arguments\n", id);
        return;
    }
    Message message = {.serial = ++control->serial, .kind = SUM_PART};
    int numbers[BATCH_SIZE];
    size_t used = 0;
    for (int i = 0; i < count; i++) {
        if (!read_int(control, input, &numbers[used])) {
            printf("Error:%d: Invalid arguments\n", id);
            return;
        }
        used++;
        if (used == BATCH_SIZE) {
            if (!send_request(control, route, message, numbers, used)) {
                printf("Error:%d: Node is unavailable\n", id);
                return;
            }
            used = 0;
        }
    }

    char extra[WORD_SIZE];
    if (read_word(control, input, extra)) {
        printf("Error:%d: Invalid arguments\n", id);
        return;
    }
    if (used != 0 && !send_request(control, route, message, numbers, used)) {
        printf("Error:%d: Node is unavailable\n", id);
        return;
    }
    Pending *request = malloc(sizeof(*request));
    if (request == NULL) {
        printf("Error:%d: Out of memory\n", id);
        return;
    }
    message.kind = SUM_END;
    message.value = count;
    if (!send_request(control, route, message, NULL, 0)) {
        free(request);
        printf("Error:%d: Node is unavailable\n", id);
        return;
    }
    *request = (Pending){message.serial, index, now_ms() + REQUEST_TIMEOUT, control->pending};
    control->pending = request;
}

static void read_commands(Control *control, Input *input) {
    while (!input->eof && !interrupted) {
        input->line_end = 0;
        char command[WORD_SIZE], word[WORD_SIZE];
        int id, parent = ROOT_ID;
        if (!read_word(control, input, command)) continue;
        reap_workers(control);

        if (strcmp(command, "create") == 0 && read_int(control, input, &id) &&
            (!read_word(control, input, word) ||
             (parse_int(word, &parent) && !read_word(control, input, word)))) {
            create_node(control, id, parent);
        } else if (strcmp(command, "remove") == 0 && read_int(control, input, &id) &&
                   !read_word(control, input, word)) {
            remove_node(control, id);
        } else if (strcmp(command, "exec") == 0 && read_int(control, input, &id)) {
            execute(control, input, id);
        } else if (strcmp(command, "pingall") == 0 && !read_word(control, input, word)) {
            ping_all(control);
        } else {
            puts("Error: Invalid command");
        }
        while (read_word(control, input, word)) {}
    }
}

int main(int argc, char **argv) {
    if (argc == 6 && strcmp(argv[1], "--worker") == 0) {
        int id, parent;
        if (!parse_int(argv[2], &id) || !parse_int(argv[3], &parent)) return 1;
        return worker(id, parent, argv[4], strtoull(argv[5], NULL, 10));
    }
    if (argc != 1) {
        fprintf(stderr, "Запуск: %s\n", argv[0]);
        return 1;
    }

    struct sigaction action = {.sa_handler = handle_signal};
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGINT, &action, NULL) == -1 || sigaction(SIGTERM, &action, NULL) == -1) {
        perror("sigaction");
        return 1;
    }
    char directory[] = "/tmp/osi678.XXXXXX";
    if (mkdtemp(directory) == NULL) {
        perror("mkdtemp");
        return 1;
    }

    void *context = zmq_ctx_new();
    void *router = context == NULL ? NULL : open_router(context, directory, ROOT_ID);
    Input input = {0};
    if (router != NULL) {
        setvbuf(stdout, NULL, _IOLBF, 0);
        Control control = {.router = router, .directory = directory, .program = argv[0]};
        read_commands(&control, &input);
        drain_requests(&control);
        for (int i = control.count - 1; i >= 0; i--) stop_worker(&control, i);
        while (control.pending != NULL) {
            Pending *next = control.pending->next;
            free(control.pending);
            control.pending = next;
        }
        free(control.nodes);
        free(control.frame);
        zmq_close(router);
    } else {
        fprintf(stderr, "ZeroMQ: %s\n", zmq_strerror(zmq_errno()));
        input.failed = 1;
    }
    if (context != NULL) zmq_ctx_term(context);
    unlink_endpoint(directory, ROOT_ID);
    rmdir(directory);
    return interrupted ? 128 + interrupted : input.failed;
}
