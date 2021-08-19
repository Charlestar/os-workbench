#include <assert.h>
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

#define WHITE_SPACE "  "
#define MAX_PID 0x8000
#define DEBUGE TRUE

typedef enum { FALSE = 0, TRUE = !FALSE } bool;

typedef struct ProcessNode {
    char name[64];
    pid_t pid;
    pid_t ppid;
    int level;
    char state;
    struct ProcessNode *parent;
    struct ProcessNode *firstchild;
    struct ProcessNode *next;
} process;

bool show_pid = FALSE, sort_pid = FALSE, version = FALSE;
process root = {"systemd", 0, 0, 0, 'S', NULL, NULL, NULL};
process *unhandled_proc;
int uhd_num = 0;

void ReadProcDir();
void BuildTree(process *child, process *parent);
void FixTree();
process *AddProcess(char *);
void PrintProcess(process *);
void PrintTree(process *);
process *FindProcess(pid_t, process *);

int main(int argc, char *argv[])
{
    for (int i = 1; i < argc; i++) {
        assert(argv[i]);
        if ((strcmp(argv[i], "-p") == 0) || (strcmp(argv[i], "--show-pids") == 0)) {
            show_pid = TRUE;
        } else if ((strcmp(argv[i], "-n") == 0) || (strcmp(argv[i], "--numeric-sort") == 0)) {
            sort_pid = TRUE;
        } else if ((strcmp(argv[i], "-V") == 0) || (strcmp(argv[i], "--version") == 0)) {
            version = TRUE;
        } else {
            printf("pstree: invalid option %s\n", argv[i]);
            // assert(0);
        }
        assert(!argv[argc]);
    }
    if (version == TRUE) {
        char buf[] = "pstree made by ZZC (181850236).\n";
        write(2, (void *)buf, sizeof(buf));
        return 0;
    } else {
        ReadProcDir();
        FixTree();
        if (uhd_num != 0) {
            if (TRUE == DEBUGE)
                while (unhandled_proc != NULL) {
                    printf("%s (%d) %d\n", unhandled_proc->name, unhandled_proc->pid, unhandled_proc->ppid);
                    unhandled_proc = unhandled_proc->next;
                }
            printf("There are someting wrong!\n");
            assert(0);
        }
        PrintTree(&root);
        return 0;
    }
}

process *FindProcess(pid_t pid, process *source)
{
    if (source->pid == pid) return source;
    process *proc = NULL;
    if (source->next != NULL) {
        proc = FindProcess(pid, source->next);
        if (proc != NULL) return proc;
    }
    if (source->firstchild != NULL) {
        proc = FindProcess(pid, source->firstchild);
        if (proc != NULL) return proc;
    }
    return NULL;
}

void BuildTree(process *proc, process *parent)
{
    if (proc == NULL || parent == NULL) return;
    proc->level = parent->level + 1;
    proc->firstchild = NULL;
    proc->next = NULL;
    proc->parent = parent;
    if (parent->firstchild == NULL)
        parent->firstchild = proc;
    else {
        if (sort_pid == FALSE) {
            proc->next = parent->firstchild;
            parent->firstchild = proc;
        } else {
            process *peer = parent->firstchild;
            if (proc->pid < peer->pid) {
                proc->next = peer;
                parent->firstchild = proc;
            } else {
                while ((peer->next != NULL) && (peer->next->pid < proc->pid)) {
                    peer = peer->next;
                }
                proc->next = peer->next;
                peer->next = proc;
            }
            peer = NULL;
        }
    }
}

process *AddProcess(char *file_path)
{
    FILE *fp = fopen(file_path, "r");
    if (fp == NULL) return NULL;

    process *new_proc = (process *)malloc(sizeof(process));
    memset(new_proc, 0, sizeof(process));

    fscanf(fp, "%d %s %c %d", &new_proc->pid, new_proc->name, &new_proc->state, &new_proc->ppid);
    fclose(fp);
    for (int i = 1; i < 32; i++) {
        new_proc->name[i - 1] = new_proc->name[i];
        if (new_proc->name[i] == '\0') {
            new_proc->name[i - 2] = '\0';
            break;
        }
    }

    if (FindProcess(new_proc->pid, &root) != NULL) return NULL;
    return new_proc;
}

void ReadProcDir()
{
    DIR *dir = opendir("/proc");
    if (dir == NULL) {
        printf("Unable to access \"/proc\"");
        return;
    }
    char file_path[64] = "";
    // char task_path[64] = "";
    struct dirent *dptr = NULL;
    while ((dptr = readdir(dir)) != NULL) {
        if (!isdigit(dptr->d_name[0]) || (dptr->d_type != DT_DIR)) continue;
        sprintf(file_path, "/proc/%.20s/stat", dptr->d_name);
        process *proc = AddProcess(file_path);
        if (proc == NULL) continue;
        process *parent = FindProcess(proc->ppid, &root);
        if (parent == NULL) {
            if (unhandled_proc == NULL)
                unhandled_proc = proc;
            else {
                proc->next = unhandled_proc;
                unhandled_proc->parent = proc;
                unhandled_proc = proc;
            }
            uhd_num += 1;
        } else {
            BuildTree(proc, parent);
        }

        // sprintf(task_path, "/proc/%.20s/task", dptr->d_name);
        // DIR *tdir = opendir(task_path);
        // if (tdir == NULL) continue;
        // struct dirent *tptr = NULL;
        // while ((tptr = readdir(tdir)) != NULL) {
        //     if (!isdigit(tptr->d_name[0]) || (tptr->d_type != DT_DIR)) continue;
        //     sprintf(file_path, "%.30s/%.20s/stat", task_path, tptr->d_name);
        //     process *task = AddProcess(file_path);
        //     if (task == NULL) continue;
        //     char task_name[32] = "";
        //     sprintf(task_name, "{%.20s}", proc->name);
        //     strcpy(task->name, task_name);
        //     BuildTree(task, proc);
        //     task = NULL;
        // }
    }
    closedir(dir);
    return;
}

void FixTree()
{
    int now_num = uhd_num;
    process *uhd_ptr = unhandled_proc;
    while (uhd_ptr != NULL) {
        process *parent = FindProcess(uhd_ptr->ppid, &root);
        if (parent != NULL) {  // && FindProcess(unhandled_proc->pid, &root) == NULL
            process *proc = uhd_ptr;
            if (uhd_ptr->parent != NULL) {
                uhd_ptr->parent->next = uhd_ptr->next;
            }
            if (uhd_ptr->next != NULL) {
                uhd_ptr->next->parent = uhd_ptr->parent;
            }
            uhd_ptr = uhd_ptr->next;
            uhd_num -= 1;
            proc->next = NULL;
            proc->parent = NULL;
            BuildTree(proc, parent);
        } else {
            uhd_ptr = uhd_ptr->next;
        }
    }

    if (now_num != uhd_num) FixTree();
}

void PrintProcess(process *proc)
{
    for (int i = 0; i < proc->level; i++) {
        printf(WHITE_SPACE);
    }
    printf("%s", proc->name);
    if (show_pid) printf("(%d)", proc->pid);
    printf("\n");
}

void PrintTree(process *proc)
{
    if (proc == NULL) return;
    PrintProcess(proc);
    process *child = proc->firstchild;
    while (child != NULL) {
        PrintTree(child);
        child = child->next;
    }
}