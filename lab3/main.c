#define _POSIX_C_SOURCE 200809L
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct {
    double *matrix;
    double *result;
    double *kernel;
    int rows, cols, window;
    int start, end;
} ThreadData;

void *filter(void *arg) {
    ThreadData *data = arg;
    int half = data->window / 2;

    for (int i = data->start; i < data->end; i++) {
        for (int j = 0; j < data->cols; j++) {
            double sum = 0;
            for (int a = 0; a < data->window; a++) {
                for (int b = 0; b < data->window; b++) {
                    int row = i + half - a;
                    int col = j + half - b;
                    if (row >= 0 && row < data->rows && col >= 0 && col < data->cols) {
                        sum += data->matrix[(size_t)row * data->cols + col] *
                               data->kernel[(size_t)a * data->window + b];
                    }
                }
            }
            data->result[(size_t)i * data->cols + j] = sum;
        }
    }
    return NULL;
}

int main(int argc, char *argv[]) {
    int thread_count;
    char extra;
    if (argc != 3 || strcmp(argv[1], "-t") != 0 ||
        sscanf(argv[2], "%d%c", &thread_count, &extra) != 1 || thread_count < 1) {
        fprintf(stderr, "Запуск: %s -t число_потоков\n", argv[0]);
        return 1;
    }

    int rows, cols, k, window;
    if (scanf("%d%d%d%d", &rows, &cols, &k, &window) != 4 ||
        rows < 1 || cols < 1 || k < 0 || window < 1 || window % 2 == 0) {
        fprintf(stderr, "Введите строки, столбцы, K и нечётный размер окна.\n");
        return 1;
    }
    if (thread_count > rows) thread_count = rows;
    if (k == 0) thread_count = 1;

    size_t size = (size_t)rows * cols;
    size_t kernel_size = (size_t)window * window;
    double *matrix = calloc(size, sizeof(double));
    double *result = calloc(size, sizeof(double));
    double *kernel = calloc(kernel_size, sizeof(double));
    pthread_t *threads = calloc(thread_count, sizeof(pthread_t));
    ThreadData *data = calloc(thread_count, sizeof(ThreadData));
    int exit_code = 1;

    if (matrix == NULL || result == NULL || kernel == NULL || threads == NULL || data == NULL) {
        fprintf(stderr, "Не удалось выделить память.\n");
        goto cleanup;
    }
    for (size_t i = 0; i < size; i++) {
        if (scanf("%lf", &matrix[i]) != 1) {
            fprintf(stderr, "Ошибка ввода матрицы.\n");
            goto cleanup;
        }
    }
    for (size_t i = 0; i < kernel_size; i++) {
        if (scanf("%lf", &kernel[i]) != 1) {
            fprintf(stderr, "Ошибка ввода матрицы свёртки.\n");
            goto cleanup;
        }
    }

    struct timespec start, end;
    if (clock_gettime(CLOCK_MONOTONIC, &start) != 0) {
        perror("clock_gettime");
        goto cleanup;
    }
    for (int step = 0; step < k; step++) {
        for (int i = 0; i < thread_count; i++) {
            data[i].matrix = matrix;
            data[i].result = result;
            data[i].kernel = kernel;
            data[i].rows = rows;
            data[i].cols = cols;
            data[i].window = window;
            data[i].start = (size_t)rows * i / thread_count;
            data[i].end = (size_t)rows * (i + 1) / thread_count;
        }

        int created = 0;
        int error = 0;
        for (int i = 0; i < thread_count - 1; i++) {
            error = pthread_create(&threads[i], NULL, filter, &data[i]);
            if (error != 0) {
                fprintf(stderr, "pthread_create: %s\n", strerror(error));
                break;
            }
            created++;
        }

        if (error == 0) filter(&data[thread_count - 1]);
        for (int i = 0; i < created; i++) {
            int join_error = pthread_join(threads[i], NULL);
            if (join_error != 0) {
                fprintf(stderr, "pthread_join: %s\n", strerror(join_error));
                exit(1);
            }
        }
        if (error != 0) goto cleanup;

        double *temp = matrix;
        matrix = result;
        result = temp;
    }
    if (clock_gettime(CLOCK_MONOTONIC, &end) != 0) {
        perror("clock_gettime");
        goto cleanup;
    }
    double seconds = end.tv_sec - start.tv_sec + (end.tv_nsec - start.tv_nsec) / 1e9;
    fprintf(stderr, "Потоки: %d\nВремя: %.6f с\n", thread_count, seconds);

    for (int i = 0; i < rows; i++) {
        for (int j = 0; j < cols; j++) {
            printf("%.6f%c", matrix[(size_t)i * cols + j], j == cols - 1 ? '\n' : ' ');
        }
    }
    exit_code = 0;

cleanup:
    free(matrix);
    free(result);
    free(kernel);
    free(threads);
    free(data);
    return exit_code;
}
