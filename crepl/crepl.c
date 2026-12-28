#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <dlfcn.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define DEBUG 0

#if defined(__i386__)
#define MACHINE_OPTION "-m32"
#elif defined(__x86_64__)
#define MACHINE_OPTION "-m64"
#else
#define MACHINE_OPTION NULL
#endif

enum input_kind { FUNC = 1, EXPR };

static int exp_num = 0;
static char *decls = NULL;
static size_t decls_len = 0;
static size_t decls_cap = 0;

static void **func_handles = NULL;
static size_t handle_cnt = 0;
static size_t handle_cap = 0;

static bool append_decl(const char *func_def)
{
    const char *brace = strchr(func_def, '{');
    if (brace == NULL || brace == func_def) return true;

    size_t sig_len = (size_t)(brace - func_def);
    while (sig_len > 0 && isspace((unsigned char)func_def[sig_len - 1])) {
        sig_len--;
    }
    if (sig_len == 0) return true;

    size_t need = decls_len + sig_len + 3;  // ";\n\0"
    if (need > decls_cap) {
        size_t new_cap = (decls_cap == 0) ? 256 : decls_cap;
        while (new_cap < need) new_cap *= 2;
        char *new_buf = realloc(decls, new_cap);
        if (new_buf == NULL) return false;
        decls = new_buf;
        decls_cap = new_cap;
    }

    memcpy(decls + decls_len, func_def, sig_len);
    decls_len += sig_len;
    decls[decls_len++] = ';';
    decls[decls_len++] = '\n';
    decls[decls_len] = '\0';
    return true;
}

static void track_handle(void *handler)
{
    if (handle_cnt == handle_cap) {
        size_t new_cap = (handle_cap == 0) ? 16 : handle_cap * 2;
        void **new_handles = realloc(func_handles, new_cap * sizeof(void *));
        if (new_handles == NULL) return;
        func_handles = new_handles;
        handle_cap = new_cap;
    }
    func_handles[handle_cnt++] = handler;
}

static void cleanup_all(void)
{
    for (size_t i = 0; i < handle_cnt; i++) {
        if (func_handles[i] != NULL) {
            dlclose(func_handles[i]);
        }
    }
    free(func_handles);
    func_handles = NULL;
    handle_cnt = 0;
    handle_cap = 0;

    free(decls);
    decls = NULL;
    decls_len = 0;
    decls_cap = 0;
}

static void eval_unit(const char *src_file, enum input_kind type, const char *orig_line, int wrapper_id)
{
    char dy_file[64];
    int n = snprintf(dy_file, sizeof(dy_file), "%s.so", src_file);
    if (n < 0 || (size_t)n >= sizeof(dy_file)) {
        unlink(src_file);
        return;
    }

    char *exec_argv[16];
    int idx = 0;
    exec_argv[idx++] = "gcc";
    exec_argv[idx++] = "-fPIC";
    if (MACHINE_OPTION != NULL) {
        exec_argv[idx++] = MACHINE_OPTION;
    }
    exec_argv[idx++] = "-x";
    exec_argv[idx++] = "c";
    exec_argv[idx++] = "-shared";
    exec_argv[idx++] = "-w";
    exec_argv[idx++] = "-o";
    exec_argv[idx++] = dy_file;
    exec_argv[idx++] = (char *)src_file;
    exec_argv[idx] = NULL;

    if (DEBUG) printf("dynamic file name: %s\n", dy_file);

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        unlink(src_file);
        return;
    }

    if (pid == 0) {
        execvp("gcc", exec_argv);
        perror("execvp gcc");
        _exit(127);
    }

    int status = 0;
    if (waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        unlink(src_file);
        unlink(dy_file);
        return;
    }

    void *handler = dlopen(dy_file, RTLD_LAZY | RTLD_GLOBAL);
    unlink(src_file);
    unlink(dy_file);

    if (handler == NULL) {
        fprintf(stderr, "dlopen error: %s\n", dlerror());
        return;
    }

    if (type == FUNC) {
        append_decl(orig_line);
        track_handle(handler);
        printf("OK\n");
    } else {
        char exp_func[64];
        snprintf(exp_func, sizeof(exp_func), "__expr_wrapper_%d", wrapper_id);

        dlerror();
        void *sym = dlsym(handler, exp_func);
        const char *err = dlerror();
        if (err != NULL || sym == NULL) {
            fprintf(stderr, "dlsym error: %s\n", err ? err : "symbol not found");
        } else {
            int (*func)(void) = NULL;
            memcpy(&func, &sym, sizeof(func));
            printf("= %d\n", func());
        }
        dlclose(handler);
    }
}

int main(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    static char line[4096];

    while (1) {
        printf("crepl> ");
        fflush(stdout);
        if (!fgets(line, sizeof(line), stdin)) {
            break;
        }

        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
            line[--len] = '\0';
        }

        char *p = line;
        while (*p != '\0' && isspace((unsigned char)*p)) p++;
        if (*p == '\0') continue;

        enum input_kind type = EXPR;
        if (strncmp(p, "int", 3) == 0 && isspace((unsigned char)p[3])) {
            type = FUNC;
        }

        char tmp_file[] = "/tmp/crepl-XXXXXX";
        int tmp_fd = mkstemp(tmp_file);
        if (tmp_fd < 0) {
            perror("mkstemp");
            continue;
        }

        FILE *fp = fdopen(tmp_fd, "w");
        if (fp == NULL) {
            perror("fdopen");
            close(tmp_fd);
            unlink(tmp_file);
            continue;
        }

        if (decls != NULL && decls_len > 0) {
            fputs(decls, fp);
        }

        int wrapper_id = -1;
        if (type == FUNC) {
            fprintf(fp, "%s\n", p);
        } else {
            wrapper_id = exp_num++;
            fprintf(fp, "int __expr_wrapper_%d(void) { return (%s); }\n", wrapper_id, p);
        }

        if (fclose(fp) != 0) {
            perror("fclose");
            unlink(tmp_file);
            continue;
        }

        eval_unit(tmp_file, type, p, wrapper_id);
    }

    cleanup_all();
    return EXIT_SUCCESS;
}
