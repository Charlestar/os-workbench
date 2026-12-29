#define _DEFAULT_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <getopt.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#define WHITE_SPACE "  "

typedef struct ProcessNode {
    char name[256];
    pid_t pid;
    pid_t ppid;
    char state;
    struct ProcessNode *firstchild;
    struct ProcessNode *next;
} process;

static bool show_pid = false;
static bool sort_pid = false;
static bool show_version = false;

static process **procs = NULL;
static size_t proc_cnt = 0;
static size_t proc_cap = 0;

static bool is_numeric(const char *s)
{
    if (s == NULL || *s == '\0') return false;
    for (; *s != '\0'; s++) {
        if (!isdigit((unsigned char)*s)) return false;
    }
    return true;
}

static process *find_in_list(pid_t pid)
{
    for (size_t i = 0; i < proc_cnt; i++) {
        if (procs[i]->pid == pid) return procs[i];
    }
    return NULL;
}

static int compare_proc(const process *a, const process *b)
{
    if (sort_pid) {
        if (a->pid != b->pid) return (a->pid < b->pid) ? -1 : 1;
        return strcmp(a->name, b->name);
    }
    int cmp = strcmp(a->name, b->name);
    if (cmp != 0) return cmp;
    if (a->pid != b->pid) return (a->pid < b->pid) ? -1 : 1;
    return 0;
}

static void attach_child(process *parent, process *child)
{
    if (parent == NULL || child == NULL) return;
    child->next = NULL;

    if (parent->firstchild == NULL || compare_proc(child, parent->firstchild) < 0) {
        child->next = parent->firstchild;
        parent->firstchild = child;
        return;
    }

    process *peer = parent->firstchild;
    while (peer->next != NULL && compare_proc(peer->next, child) <= 0) {
        peer = peer->next;
    }
    child->next = peer->next;
    peer->next = child;
}

static process *parse_stat_file(const char *file_path)
{
    FILE *fp = fopen(file_path, "r");
    if (fp == NULL) return NULL;

    char line[4096];
    if (fgets(line, sizeof(line), fp) == NULL) {
        fclose(fp);
        return NULL;
    }
    fclose(fp);

    /* /proc/<pid>/stat format: pid (comm) state ppid ...
     * comm may contain spaces and parentheses, so match first '(' and last ')'. */
    char *lparen = strchr(line, '(');
    char *rparen = strrchr(line, ')');
    if (lparen == NULL || rparen == NULL || rparen <= lparen) {
        return NULL;
    }

    long pid_val = 0;
    if (sscanf(line, "%ld", &pid_val) != 1 || pid_val <= 0) {
        return NULL;
    }
    pid_t pid = (pid_t)pid_val;

    char state = '?';
    long ppid_val = 0;
    if (sscanf(rparen + 1, " %c %ld", &state, &ppid_val) != 2) {
        return NULL;
    }
    pid_t ppid = (pid_t)ppid_val;

    if (find_in_list(pid) != NULL) {
        return NULL;
    }

    process *proc = calloc(1, sizeof(process));
    if (proc == NULL) {
        perror("calloc");
        exit(EXIT_FAILURE);
    }

    size_t name_len = (size_t)(rparen - lparen - 1);
    if (name_len >= sizeof(proc->name)) {
        name_len = sizeof(proc->name) - 1;
    }
    memcpy(proc->name, lparen + 1, name_len);
    proc->name[name_len] = '\0';
    proc->pid = pid;
    proc->ppid = ppid;
    proc->state = state;
    return proc;
}

static void push_process(process *proc)
{
    if (proc_cnt == proc_cap) {
        size_t new_cap = (proc_cap == 0) ? 128 : proc_cap * 2;
        process **new_procs = realloc(procs, new_cap * sizeof(process *));
        if (new_procs == NULL) {
            perror("realloc");
            free(proc);
            exit(EXIT_FAILURE);
        }
        procs = new_procs;
        proc_cap = new_cap;
    }
    procs[proc_cnt++] = proc;
}

static bool read_proc_dir(void)
{
    DIR *dir = opendir("/proc");
    if (dir == NULL) {
        perror("opendir /proc");
        return false;
    }

    char file_path[64];
    struct dirent *dptr = NULL;
    while ((dptr = readdir(dir)) != NULL) {
        if (!is_numeric(dptr->d_name)) continue;
        if (dptr->d_type != DT_DIR && dptr->d_type != DT_UNKNOWN) continue;

        int n = snprintf(file_path, sizeof(file_path), "/proc/%s/stat", dptr->d_name);
        if (n < 0 || (size_t)n >= sizeof(file_path)) continue;

        process *proc = parse_stat_file(file_path);
        if (proc != NULL) {
            push_process(proc);
        }
    }
    closedir(dir);
    return true;
}

static void build_tree(process *vroot)
{
    process *init_proc = find_in_list(1);

    for (size_t i = 0; i < proc_cnt; i++) {
        process *proc = procs[i];
        process *parent = NULL;

        if (proc->ppid > 0 && proc->ppid != proc->pid) {
            parent = find_in_list(proc->ppid);
            if (parent == NULL && init_proc != NULL && proc != init_proc) {
                parent = init_proc;
            }
        }
        if (parent == NULL) {
            parent = vroot;
        }
        attach_child(parent, proc);
    }
}

static void print_tree(const process *proc, int level)
{
    if (proc == NULL) return;
    for (int i = 0; i < level; i++) {
        fputs(WHITE_SPACE, stdout);
    }
    fputs(proc->name, stdout);
    if (show_pid) {
        printf("(%ld)", (long)proc->pid);
    }
    putchar('\n');

    for (const process *child = proc->firstchild; child != NULL; child = child->next) {
        print_tree(child, level + 1);
    }
}

static void free_all_procs(void)
{
    for (size_t i = 0; i < proc_cnt; i++) {
        free(procs[i]);
    }
    free(procs);
    procs = NULL;
    proc_cnt = 0;
    proc_cap = 0;
}

int main(int argc, char *argv[])
{
    static const struct option long_opts[] = {
        {"show-pids", no_argument, NULL, 'p'},
        {"numeric-sort", no_argument, NULL, 'n'},
        {"version", no_argument, NULL, 'V'},
        {NULL, 0, NULL, 0},
    };

    int opt;
    while ((opt = getopt_long(argc, argv, "pnV", long_opts, NULL)) != -1) {
        switch (opt) {
        case 'p':
            show_pid = true;
            break;
        case 'n':
            sort_pid = true;
            break;
        case 'V':
            show_version = true;
            break;
        default:
            fprintf(stderr, "Usage: %s [-p|--show-pids] [-n|--numeric-sort] [-V|--version]\n", argv[0]);
            return EXIT_FAILURE;
        }
    }

    if (optind < argc) {
        fprintf(stderr, "%s: unexpected argument '%s'\n", argv[0], argv[optind]);
        return EXIT_FAILURE;
    }

    if (show_version) {
        fputs("pstree made by ZZC (181850236).\n", stderr);
        return EXIT_SUCCESS;
    }

    if (!read_proc_dir()) {
        free_all_procs();
        return EXIT_FAILURE;
    }

    process vroot = {.name = "", .pid = 0, .ppid = 0, .state = 'S', .firstchild = NULL, .next = NULL};
    build_tree(&vroot);

    for (const process *top = vroot.firstchild; top != NULL; top = top->next) {
        print_tree(top, 0);
    }

    free_all_procs();
    return EXIT_SUCCESS;
}
