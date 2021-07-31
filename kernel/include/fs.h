#ifndef FS_H__
#define FS_H__
#include <common.h>
#include <user.h>

typedef struct inode {
    const char *name;
    uint32_t id;
    uint32_t size;
    int type;
    int blocks;
    int links;
} inode_t;

typedef struct vfsops {
    int (*init)(device_t *dev);
    int (*read)(device_t *dev, int offset, void *buf, int count);
    int (*write)(device_t *dev, int offset, const void *buf, int count);
} vfsops_t;

extern vfsops_t ufs_ops, procfs_ops, devfs_ops;

#endif