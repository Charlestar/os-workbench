#include <common.h>
#include <devices.h>

// static void vfs_init();
// static int vfs_write(int fd, void *buf, int count);
// static int vfs_read(int fd, void *buf, int count);
// static int vfs_close(int fd);
// static int vfs_open(const char *pathname, int flags);
// static int vfs_lseek(int fd, int offset, int whence);
// static int vfs_link(const char *oldpath, const char *newpath);
// static int vfs_unlink(const char *pathname);
// static int vfs_fstat(int fd, struct ufs_stat *buf);
// static int vfs_mkdir(const char *pathname);
// static int vfs_chdir(const char *path);
// static int vfs_dup(int fd);

// MODULE_DEF(vfs) = {
//     .init = vfs_init,
//     .write = vfs_write,
//     .read = vfs_read,
//     .close = vfs_close,
//     .open = vfs_open,
//     .lseek = vfs_lseek,
//     .link = vfs_link,
//     .unlink = vfs_unlink,
//     .fstat = vfs_fstat,
//     .mkdir = vfs_mkdir,
//     .chdir = vfs_chdir,
//     .dup = vfs_dup,
// };