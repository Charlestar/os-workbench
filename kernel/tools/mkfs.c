#include <user.h>
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <sys/mman.h>

// 假设 dir 中不存在任何形式的链接 (符号链接或硬链接)
// mkfs 创建的镜像不会超过 AbstractMachine 中磁盘的大小 (256 MiB)
// 磁盘镜像固定格式：
// | 512B MBR | 1024B mainargs | 待加载的 ELF32/64 文件

int main(int argc, char *argv[])
{
    int fd, size = atoi(argv[1]) << 20;
    uint8_t *disk;

    // TODO: argument parsing

    assert((fd = open(argv[2], O_RDWR)) > 0);
    assert((ftruncate(fd, size)) == 0);
    assert((disk = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0)) != (void *)-1);

    // TODO: mkfs

    munmap(disk, size);
    close(fd);
}
