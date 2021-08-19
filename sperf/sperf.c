#include <assert.h>
#include <fcntl.h>
#include <regex.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define DEBUG 0
#define PRTNUM 5

extern char **environ;
/*
Time #1
lstat (50%)
getdents (20%)
...
====================
Time #2
lstat (50%)
getdents (20%)
...
*/

typedef struct sperf_ {
    char name[128];
    double time;
    struct sperf_ *next;
} sperf;

sperf head = {{'\0'}, 0.0, NULL};

void addFunc(char *name, double time);
void sort();
void prtTime(double total);

int main(int argc, char *argv[])
{
    // fildes[0]: read end
    // fileds[1]: write end
    int fildes[2];
    if (pipe(fildes) != 0) {
        // 出错处理
        printf("can't build pipe\n");
        exit(1);
    }
    pid_t pid = fork();
    if (pid == 0) {
        // 子进程，执行strace命令

        // 准备参数
        char *exec_argv[argc + 2];
        exec_argv[0] = "strace";
        exec_argv[1] = "-T";
        for (int i = 1; i < argc; i++) {
            exec_argv[i + 1] = argv[i];
        }
        exec_argv[argc + 1] = NULL;
        // exec_argv[argc + 1] = ">";
        // exec_argv[argc + 2] = "/dev/null";
        // exec_argv[argc + 3] = NULL;

        // 重定向
        if (DEBUG) {
        } else {
            dup2(fildes[1], STDERR_FILENO);
            close(fildes[0]);
            int null = open("/dev/null", O_WRONLY);
            dup2(null, STDOUT_FILENO);
        }

        // execve("/usr/bin/strace", exec_argv, exec_envp);
        // 尝试环境变量
        char *sys_path_list = getenv("PATH");
        char path_list[strlen(sys_path_list) + 1];
        strcpy(path_list, sys_path_list);

        if (DEBUG) printf("path list: %s\n", path_list);

        char *path = strtok(path_list, ":");
        while (path != NULL) {
            char abs_path[128];
            memset(abs_path, 0, sizeof(abs_path));
            strcpy(abs_path, path);
            strcat(abs_path, "/strace");
            execve(abs_path, exec_argv, environ);
            if (DEBUG) printf("Not find strace in: %s\n", abs_path);
            path = strtok(NULL, ":");
        }

        // 不应该执行此处代码，否则execve失败，出错处理
        printf("execve failed\n");
        exit(1);
    } else {
        // 父进程，读取strace输出并统计
        dup2(fildes[0], STDIN_FILENO);
        close(fildes[1]);
        char buf[1024] = "";

        char name[128] = "", str_time[64] = "";
        double time = 0, total = 0;
        clock_t begin = clock();

        while (NULL != fgets(buf, sizeof(buf), stdin)) {
            // sscanf(buf, "%[^()]%*[^<]<%lf>", name, &time);
            int id = 0;
            if (buf[id] < 'a' || buf[id] > 'z') continue;
            while (buf[id] != '(') id++;
            strncpy(name, buf, id);
            name[id] = '\0';
            if (strcmp(name, "exit_group") == 0) continue;

            for (id = strlen(buf) - 1; id != 0; id--) {
                if (buf[id] == '<') break;
            }
            while (id == 0) {
                fgets(buf, sizeof(buf), stdin);
                for (id = strlen(buf) - 1; id != 0; id--) {
                    if (buf[id] == '<') break;
                }
            }
            strncpy(str_time, &buf[id + 1], 8);
            str_time[8] = '\0';
            sscanf(str_time, "%lf", &time);

            addFunc(name, time);
            total += time;
            if (DEBUG) {
                printf("Get syscall name: %s, time: %lf, total: %lf\n", name, time, total);
            }
            clock_t now = clock();
            if (now - begin > CLOCKS_PER_SEC / 10) {
                begin = now;
                sort();
                prtTime(total);
            }
        }
        sort();
        prtTime(total);

        // sperf *del = &head;
        // sperf *deleted = del;
        // while (del != NULL) {
        //     del = del->next;
        //     free(deleted);
        //     deleted = del;
        // }

        return 0;
    }

    perror(argv[0]);
    exit(EXIT_FAILURE);
}

void addFunc(char *name, double time)
{
    sperf *now = &head;
    while (now->next != NULL) {
        now = now->next;
        if (strcmp(now->name, name) == 0) {
            if (DEBUG) {
                printf("Find exist func: %s\n", now->name);
            }
            now->time += time;
            return;
        }
    }
    sperf *new = (sperf *)malloc(sizeof(sperf));
    strcpy(new->name, name);
    new->time = time;
    new->next = NULL;
    now->next = new;
    if (DEBUG) {
        printf("Success add func, name: %s\n", new->name);
    }
}

void sort()
{
    sperf *p, *q;
    sperf *begin = &head, *end = NULL;
    while ((begin->next->next) != end) {
        p = begin;
        q = begin->next;
        while (q->next != end) {
            if ((q->time) < (q->next->time)) {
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

void prtTime(double total)
{
    int prt_num = 0;
    sperf *prt = &head;
    while (prt->next != NULL) {
        prt = prt->next;
        printf("%s (%d%%)\n", prt->name, (int)((prt->time * 100) / total));
        if (prt_num++ >= PRTNUM) break;
    }
    printf("====================\n");
    for (int i = 0; i < 80; i++) {
        printf("%c", '\0');
    }
    fflush(stdout);
}