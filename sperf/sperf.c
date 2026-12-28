#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define DEBUG 0
#define PRTNUM 5
#define REPORT_INTERVAL_MS 100

extern char **environ;

typedef struct sperf_ {
    char name[128];
    double time;
    struct sperf_ *next;
} sperf;

static sperf head = {{'\0'}, 0.0, NULL};

static void add_func(const char *name, double elapsed);
static void sort_funcs(void);
static void print_stats(double total);
static void free_funcs(void);

static long long now_ms(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0;
    }
    return (long long)ts.tv_sec * 1000LL + (long long)(ts.tv_nsec / 1000000L);
}

static bool parse_syscall_line(const char *line, char *name_out, size_t name_cap, double *elapsed_out)
{
    if (line == NULL || line[0] == '\0') return false;

    size_t len = strlen(line);
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r' ||
                       line[len - 1] == ' ' || line[len - 1] == '\t')) {
        len--;
    }
    if (len == 0 || line[len - 1] != '>') return false;

    /* Find the trailing "<elapsed>" duration at the end of the strace line. */
    size_t lt = len - 1;
    while (lt > 0 && line[lt] != '<') {
        lt--;
    }
    if (line[lt] != '<' || lt + 1 >= len - 1) return false;

    char *endptr = NULL;
    double elapsed = strtod(line + lt + 1, &endptr);
    if (endptr != line + (len - 1) || !(elapsed >= 0.0) || !__builtin_isfinite(elapsed)) {
        return false;
    }

    /* Extract syscall name from either "name(...)" or "<... name resumed>". */
    const char *start = NULL;
    size_t name_len = 0;
    if (strncmp(line, "<... ", 5) == 0) {
        start = line + 5;
        const char *sp = strchr(start, ' ');
        if (sp == NULL || strncmp(sp, " resumed>", 9) != 0) return false;
        name_len = (size_t)(sp - start);
    } else if (isalpha((unsigned char)line[0]) || line[0] == '_') {
        start = line;
        const char *lparen = strchr(start, '(');
        if (lparen == NULL) return false;
        name_len = (size_t)(lparen - start);
    } else {
        return false;
    }

    if (name_len == 0 || name_len >= name_cap) return false;
    for (size_t i = 0; i < name_len; i++) {
        unsigned char ch = (unsigned char)start[i];
        if (!isalnum(ch) && ch != '_') return false;
    }

    memcpy(name_out, start, name_len);
    name_out[name_len] = '\0';
    *elapsed_out = elapsed;
    return true;
}

int main(int argc, char *argv[])
{
    if (argc < 2) {
        fprintf(stderr, "Usage: %s COMMAND [ARG]...\n", argv[0]);
        return EXIT_FAILURE;
    }

    int fildes[2];
    if (pipe(fildes) != 0) {
        perror("pipe");
        return EXIT_FAILURE;
    }

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        close(fildes[0]);
        close(fildes[1]);
        return EXIT_FAILURE;
    }

    if (pid == 0) {
        char **exec_argv = malloc(((size_t)argc + 2) * sizeof(char *));
        if (exec_argv == NULL) {
            _exit(127);
        }
        exec_argv[0] = "strace";
        exec_argv[1] = "-T";
        for (int i = 1; i < argc; i++) {
            exec_argv[i + 1] = argv[i];
        }
        exec_argv[argc + 1] = NULL;

        if (!DEBUG) {
            if (dup2(fildes[1], STDERR_FILENO) < 0) {
                _exit(127);
            }
            close(fildes[0]);
            close(fildes[1]);

            int null_fd = open("/dev/null", O_WRONLY);
            if (null_fd >= 0) {
                dup2(null_fd, STDOUT_FILENO);
                if (null_fd > STDERR_FILENO) close(null_fd);
            }
        } else {
            close(fildes[0]);
            close(fildes[1]);
        }

        const char *sys_path = getenv("PATH");
        if (sys_path == NULL || sys_path[0] == '\0') {
            sys_path = "/usr/bin:/bin";
        }
        char *path_list = strdup(sys_path);
        if (path_list == NULL) {
            _exit(127);
        }

        char *p = path_list;
        while (p != NULL) {
            char *colon = strchr(p, ':');
            if (colon != NULL) *colon = '\0';

            const char *dir = (*p == '\0') ? "." : p;
            char abs_path[PATH_MAX];
            int n = snprintf(abs_path, sizeof(abs_path), "%s/strace", dir);
            if (n > 0 && (size_t)n < sizeof(abs_path)) {
                execve(abs_path, exec_argv, environ);
            }
            p = (colon != NULL) ? (colon + 1) : NULL;
        }

        free(path_list);
        free(exec_argv);
        _exit(127);
    }

    /* Parent: read strace timing stream from pipe and summarize top syscalls. */
    close(fildes[1]);
    FILE *fp = fdopen(fildes[0], "r");
    if (fp == NULL) {
        perror("fdopen");
        close(fildes[0]);
        waitpid(pid, NULL, 0);
        return EXIT_FAILURE;
    }

    char *line = NULL;
    size_t line_cap = 0;
    char name[128];
    double elapsed = 0.0;
    double total = 0.0;
    long long last_print = now_ms();

    while (getline(&line, &line_cap, fp) != -1) {
        if (!parse_syscall_line(line, name, sizeof(name), &elapsed)) {
            continue;
        }
        add_func(name, elapsed);
        total += elapsed;
        if (DEBUG) {
            printf("Get syscall name: %s, time: %lf, total: %lf\n", name, elapsed, total);
        }

        long long now = now_ms();
        if (now - last_print >= REPORT_INTERVAL_MS) {
            last_print = now;
            sort_funcs();
            print_stats(total);
        }
    }

    sort_funcs();
    print_stats(total);

    free(line);
    fclose(fp);
    int status = 0;
    waitpid(pid, &status, 0);
    free_funcs();
    return EXIT_SUCCESS;
}

static void add_func(const char *name, double elapsed)
{
    sperf *now = &head;
    while (now->next != NULL) {
        now = now->next;
        if (strcmp(now->name, name) == 0) {
            now->time += elapsed;
            return;
        }
    }

    sperf *node = malloc(sizeof(sperf));
    if (node == NULL) {
        perror("malloc");
        exit(EXIT_FAILURE);
    }
    snprintf(node->name, sizeof(node->name), "%s", name);
    node->time = elapsed;
    node->next = NULL;
    now->next = node;
}

static void sort_funcs(void)
{
    if (head.next == NULL || head.next->next == NULL) return;

    sperf *begin = &head;
    sperf *end = NULL;
    while (begin->next->next != end) {
        sperf *p = begin;
        sperf *q = begin->next;
        while (q->next != end) {
            if (q->time < q->next->time) {
                p->next = q->next;
                q->next = q->next->next;
                p->next->next = q;
                q = p->next;
            }
            q = q->next;
            p = p->next;
        }
        end = q;
    }
}

static void print_stats(double total)
{
    int prt_num = 0;
    sperf *prt = head.next;
    while (prt != NULL && prt_num < PRTNUM) {
        int pct = (total > 0.0) ? (int)((prt->time * 100.0) / total) : 0;
        printf("%s (%d%%)\n", prt->name, pct);
        prt = prt->next;
        prt_num++;
    }
    printf("====================\n");
    for (int i = 0; i < 80; i++) {
        putchar('\0');
    }
    fflush(stdout);
}

static void free_funcs(void)
{
    sperf *cur = head.next;
    while (cur != NULL) {
        sperf *next = cur->next;
        free(cur);
        cur = next;
    }
    head.next = NULL;
}
