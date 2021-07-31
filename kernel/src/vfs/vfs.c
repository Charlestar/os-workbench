#include <common.h>
#include <devices.h>
#include <fs.h>

#define current currents[cpu_current()]
#define last lasts[cpu_current()]
#define idle idles[cpu_current()]

extern task_t *currents[MAX_CPU];
extern task_t *lasts[MAX_CPU];
extern task_t *idles[MAX_CPU];

sem_t fs_lock;

static void mutex_init(sem_t *lk, const char *name) { kmt->sem_init(lk, name, 1); }

static void mutex_lock(sem_t *lk) { kmt->sem_wait(lk); }

static void mutex_unlock(sem_t *lk) { kmt->sem_signal(lk); }

// ! 除了模块的初始化 (init)之外，系统中创建的线程都可以并发地访问操作系统中的对象
// ! 但注意每个线程都有一份文件描述符的副本

// 完成 /proc 和 /dev 的挂载
static void vfs_init() { mutex_init(&fs_lock, "fs_lock"); }

//=================== 路径与文件描述符 ============================
// 关闭一个文件描述符
static int vfs_close(int fd)
{
    assert(fd >= 0 && fd < MAX_FD);
    mutex_lock(&fs_lock);

    mutex_unlock(&fs_lock);
    return 0;
}

// open 打开 path, 允许的打开方式 flags 定义在 user.h
// 打开成功，返回一个非负整数编号的文件描述符 (最小的未使用的文件描述符)
// 打开失败，返回负数
// 允许 open 以只读的方式打开目录文件，目录文件以二进制形式存储 struct ufs_dirent 的数组，从而可以获得目录中文件的列表
static int vfs_open(const char *pathname, int flags) { return 0; }

// 改变当前线程的当前路径为 path; 成功返回 0
static int vfs_chdir(const char *path) { return 0; }

//=================== 目录和文件操作 ============================
// 路径名如果不是以 / 开头需要以当前线程的工作目录进行相对解析
// 只有磁盘上持久的文件系统支持链接，不需要为 procfs 和 devfs 支持链接
static int vfs_link(const char *oldpath, const char *newpath) { return 0; }
static int vfs_unlink(const char *pathname) { return 0; }
static int vfs_fstat(int fd, struct ufs_stat *buf) { return 0; }
static int vfs_mkdir(const char *pathname) { return 0; }

//=================== 文件描述符操作 ============================
static int vfs_write(int fd, void *buf, int count) { return 0; }
static int vfs_read(int fd, void *buf, int count) { return 0; }
static int vfs_lseek(int fd, int offset, int whence) { return 0; }

// 复制一份共享 offset 的文件描述符，返回最小可用的文件描述符
static int vfs_dup(int fd) { return 0; }

MODULE_DEF(vfs) = {
    .init = vfs_init,
    .write = vfs_write,
    .read = vfs_read,
    .close = vfs_close,
    .open = vfs_open,
    .lseek = vfs_lseek,
    .link = vfs_link,
    .unlink = vfs_unlink,
    .fstat = vfs_fstat,
    .mkdir = vfs_mkdir,
    .chdir = vfs_chdir,
    .dup = vfs_dup,
};