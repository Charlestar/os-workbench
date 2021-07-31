#include <user.h>
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <sys/mman.h>

// 接受三个参数 size, img 和 dir，
// 将文件系统中的目录 dir 中的所有目录和文件 “打包” 到 img 镜像文件中，并将镜像文件的大小设置为 size MiB

// 假设 dir 中不存在任何形式的链接 (符号链接或硬链接)
// mkfs 创建的镜像不会超过 AbstractMachine 中磁盘的大小 (256 MiB)
// 磁盘镜像固定格式：
// | 512B MBR | 1024B mainargs | 待加载的 ELF32/64 文件

// 只有在 kernel 的 ELF 文件之后的空间才是可用的
// 文件系统的第一个 block 由 ELF 文件决定，例如直接在 ELF 文件之后
// 需要把这个 block 的编号 (例如扇区号) 写入到磁盘的引导扇区 (第一个 512 字节) 中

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
