#include <assert.h>
#include <dlfcn.h>
#include <fcntl.h>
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
#endif

enum { FUNC = 1, EXPR } kind;
int exp_num = 0;

void ALU(char* file, int type);

int main(int argc, char* argv[])
{
    static char line[4096];
    while (1) {
        printf("crepl> ");
        fflush(stdout);
        if (!fgets(line, sizeof(line), stdin)) {
            break;
        }
        // printf("Got %zu chars.\n", strlen(line));  // ??
        int type = 0;
        if (strncmp(line, "int", 3) == 0) {
            type = FUNC;
        } else {
            type = EXPR;
        }

        char tmp_file[] = "/tmp/XXXXXX";
        int tmp_fd = mkstemp(tmp_file);

        if (DEBUG) printf("file name: %s\n", tmp_file);

        if (FUNC == type) {
            dprintf(tmp_fd, "%s", line);
        } else if (EXPR == type) {
            dprintf(tmp_fd, "int __expr_wrapper_%d() {return %s;}", exp_num++, line);
        } else {
            exit(1);
        }
        memset(line, 0, sizeof(line));
        close(tmp_fd);

        ALU(tmp_file, type);
    }
}

void ALU(char* file, int type)
{
    char dy_file[strlen(file) + 8];
    sprintf(dy_file, "%s.so", file);

    char* exec_argv[] = {"gcc", "-fPIC", MACHINE_OPTION, "-x", "c", "-shared",
                         "-o",  dy_file, "-w",           file, NULL

    };
    if (DEBUG) printf("dynamic file name: %s\n", dy_file);

    int pid = fork();
    if (pid == 0) {  // child process
        execvp("gcc", exec_argv);
        assert(0);
    } else {  // parent process
        int status;
        wait(&status);
        if (status != 0) return;

        void* handler = dlopen(dy_file, RTLD_LAZY | RTLD_GLOBAL);
        if (FUNC == type) {
            printf("OK\n");
        } else {
            char exp_func[64];
            sprintf(exp_func, "__expr_wrapper_%d", exp_num - 1);

            int (*func)(void) = dlsym(handler, exp_func);
            printf("= %d\n", func());
        }
        unlink(file);
        unlink(dy_file);
    }
}
