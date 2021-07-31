// 通过 /proc 访问，为每一个线程 (之后的进程) 创建一个目录，目录中可以提供该线程 (进程) 的信息
// 是虚拟的文件系统，不涉及任何设备
// ! 不支持在 procfs 中使用 vfs API 创建文件/目录/链接
// 可以使用 vfs 的 API 打开、读取、写入这些文件
// 需要支持 fstat 和read 操作，能读出正确的大小 (struct ufs_stat 中的 size 字节数)，和 struct ufs_dirent 结构体。
// 目录是动态创建的，因此需要遍历系统中的 struct task，并且将线程信息写入缓冲区中，然后返回给对 procfs 的 read
/*
/
└── proc
    ├── 1
    │   └── name
    ├── 2
    │   └── name
    ├── 4
    │   └── name
    ├── cpuinfo
    └── meminfo
*/