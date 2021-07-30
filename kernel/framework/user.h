#include <stdint.h>

#define T_DIR 1
#define T_FILE 2

#define SEEK_CUR 0  // 从当前位置开始
#define SEEK_SET 1  // 从头部开始
#define SEEK_END 2  // 从尾部开始。此时 offset 为 0 将会读到 EOF

#define O_RDONLY 00000000  // 只读
#define O_WRONLY 00000001  // 只写
#define O_RDWR 00000002    // 可读可写
#define O_CREAT 00000100   // 如果文件不存在则创建

struct ufs_stat {
    uint32_t id;    // 编号 (>= 1)
    uint32_t type;  // T_DIR (目录) 或 T_FILE (文件)，其他数值为非法
    uint32_t size;  // 文件大小的字节数。对于目录文件，大小总是 struct ufs_dirent 大小的整数倍
};

struct ufs_dirent {
    uint32_t inode;
    char name[28];
} __attribute__((packed));
