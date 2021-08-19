#include <assert.h>
#include <fcntl.h>
#include <regex.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define ATTR_LONG_NAME 0x0F
#define LDIR_NAME_SIZE 5 + 6 + 2

#define DEBUG 0

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;

enum { TYPE_DIR, TYPE_BMP_HEADER, TYPE_BMP_DATA, TYPE_UNUSED } Type;

typedef struct cluster_ {
    void* entry;
    int type;
} cluster;

struct fat_header {
    u8 BS_jmpBoot[3];  // 跳转到引导程序
    u8 BS_OEMName[8];  // OEM代号

    u32 BPB_BytsPerSec : 16;   // 每扇区字节数
    u32 BPB_SecPerClus : 8;    // 每簇扇区数
    u32 BPB_ResSecNum : 16;    // 保留扇区数
    u32 BPB_FATNum : 8;        // FAT表个数
    u32 BPB_RootEntry : 16;    // set 0
    u32 BPB_SmallSec : 16;     // set 0
    u32 BPB_MediaDesc : 8;     // 存储介质，0xF8标准值，可移动存储介质
    u32 BPB_SecPerFAT16 : 16;  // set 0
    u32 BPB_SecPerTrack : 16;  // 每磁道扇区数
    u32 BPB_HeadNum : 16;      // 磁头数
    u32 BPB_HiddenSec;         // EBR分区之前所隐藏的扇区数
    u32 BPB_SecCount;          // 总扇区数
    u32 BPB_SecPerFAT32;       // 每个FAT表占用扇区数
    u32 BPB_ExtFlags : 16;     // 标记
    u32 BPB_FSVersion : 16;    // FAT32版本号
    u32 BPB_RootClusterNum;    // 根目录所在第一个簇的簇号，2
    u32 BPB_FSInfoSec : 16;  // FSINFO（文件系统信息扇区）扇区号是1，该扇区为操作系统提供关于空簇总数及下一可用簇的信息
    u32 BPB_BackupBootSec : 16;  // 备份引导扇区的位置
    u8 BPB_Res[12];              // set 0

    u8 EBPB_PhyDriveNum;
    u8 EBPB_Res;               // set 0
    u8 EBPB_ExtBootSign;       // 扩展引导标志, 0x28 || 0x29
    u32 EBPB_VolumeSerialNum;  // 卷序列号
    u8 EBPB_VolumeLabel[11];   // 卷标（ASCII码）
    u8 EBPB_FSType[8];         // "FAT32"

    u8 padding[420];
    u16 signature;
} __attribute__((packed));

// Page 23
struct DIR {
    u8 DIR_Name[11];  // 8.3格式，中间填充空格
    u8 DIR_Attr;
    u8 DIR_NTRes;         // set 0
    u8 DIR_CrtTimeTenth;  // 创建时间毫秒位
    u16 DIR_CrtTime;      // 创建时间
    u16 DIR_CrtDate;      // 创建日期
    u16 DIR_LstAccDate;   // 最后访问日期
    u16 DIR_FstClusHI;    // 起始簇号的高16位
    u16 DIR_WrtTime;      // 最近修改时间
    u16 DIR_WrtDate;      // 最近修改日期
    u16 DIR_FstClusLO;    // 起始簇号的低16位
    u32 DIR_FileSize;     // 文件长度
} __attribute__((packed));

// Page 30
struct LDIR {
    u8 LDIR_Ord;         // 当前DE在LDE序列中的序号
    u16 LDIR_Name1[5];   // LDE中的前1-5个字符，Unicode
    u8 LDIR_Attr;        // 文件属性，只能是ATTR_LONG_NAME（0x0F）
    u8 LDIR_Type;        // set 0
    u8 LDIE_Chksum;      // 校验和
    u16 LDIR_Name2[6];   // LDE中的前6-11个字符，Unicode
    u16 LDIR_FstClusLO;  // set 0
    u16 LDIR_Name3[2];   // LDE中的前12-13个字符，Unicode
} __attribute__((packed));

struct bmp_header {      // 14 Bytes
    uint16_t Type;       // "BM" 0x424D
    uint32_t Size;       // 位图文件的总字节数
    uint32_t Reserverd;  // 保留字节
    uint32_t Offset;     // 位图阵列的起始位置
} __attribute__((packed));

struct bmp_info {             // 40 Bytes
    uint32_t InfoHeaderSize;  // 信息头的长度
    uint32_t Width;           // 位图宽度，单位为像素
    uint32_t Height;          // 位图高度，单位为像素
    uint16_t Planes;          // 位图设备级别
    uint16_t BitCount;        // 位图级别
    uint32_t Compression;     // 压缩类型
    uint32_t SizeImage;       // 保留字节
    uint32_t XPelsPerMeter;   // 水平分辨率
    uint32_t YPelsPerMeter;   // 垂直分辨率
    uint32_t ClrUsed;         // 位图实际使用的颜色表中的颜色变址数
    uint32_t ClrImportant;    // 位图显示过程中被认为重要颜色变址数
} __attribute__((packed));

int chkType(void* clus_ptr, int clus_sz);
char unicode2ascii(u16 uc);
unsigned char chkSum(unsigned char* pFcbName);
u32 chkBMP(u8* bmp_buf_end, u8* candi_clus, u32 bmp_width);

int main(int argc, char* argv[])
{
    assert(sizeof(struct fat_header) == 512);

    int fd = open(argv[1], O_RDONLY);
    struct stat statbuf;
    stat(argv[1], &statbuf);
    int file_size = statbuf.st_size;

    void* img_addr = mmap(NULL, file_size, PROT_READ, MAP_SHARED, fd, 0);
    if (MAP_FAILED == img_addr) {
        printf("Failed to Map file: %s\n", argv[1]);
        assert(0);
    }
    close(fd);

    struct fat_header* disk = (struct fat_header*)img_addr;
    if (disk->signature != 0xaa55) {
        printf("Not a valid fat.\n");
        assert(0);
    }

    void* data_start = (void*)((uintptr_t)img_addr +
                               disk->BPB_BytsPerSec * (disk->BPB_ResSecNum + disk->BPB_SecPerFAT32 * disk->BPB_FATNum +
                                                       disk->BPB_HiddenSec));

    int clus_num =
        (disk->BPB_SecCount - disk->BPB_ResSecNum - disk->BPB_HiddenSec - disk->BPB_SecPerFAT32 * disk->BPB_FATNum) /
        disk->BPB_SecPerClus;
    int clus_sz = disk->BPB_BytsPerSec * disk->BPB_SecPerClus;

    if (DEBUG) printf("clus_num: %d\n", clus_num);

    cluster clus[clus_num];
    memset(clus, 0, sizeof(clus));
    for (int i = 0; i < clus_num; i++) {
        void* clus_ptr = data_start + i * clus_sz;
        clus[i].entry = clus_ptr;
        clus[i].type = chkType(clus_ptr, clus_sz);
        if (DEBUG) printf("clus_ptr: %p\n", clus_ptr);
    }

    for (int i = 0; i < clus_num; i++) {
        if (clus[i].type != TYPE_DIR) continue;

        for (int dir_num = 0; dir_num * sizeof(struct DIR) < clus_sz; dir_num++) {
            struct DIR* dir = (struct DIR*)(clus[i].entry + dir_num * sizeof(struct DIR));

            if (0xE5 == dir->DIR_Name[0]) continue;
            if (0x00 == dir->DIR_Name[0]) break;

            char* file_name = NULL;
            int ldir_num = 0;
            u8 checkSum = 0;
            int flag = 0;

            while (ATTR_LONG_NAME == dir->DIR_Attr) {  // 表示为长文件
                ldir_num++;
                struct LDIR* ldir = (struct LDIR*)dir;
                char* temp_name = (char*)malloc(LDIR_NAME_SIZE * ldir_num);
                memset(temp_name, '\0', LDIR_NAME_SIZE * ldir_num);

                if (file_name) {
                    memcpy(temp_name + LDIR_NAME_SIZE, file_name, strlen(file_name));
                    if (checkSum != ldir->LDIE_Chksum) flag = 1;
                } else {
                    checkSum = ldir->LDIE_Chksum;
                }
                for (int j = 0; j < 5; j++) temp_name[j] = unicode2ascii(ldir->LDIR_Name1[j]);
                for (int j = 0; j < 6; j++) temp_name[j + 5] = unicode2ascii(ldir->LDIR_Name2[j]);
                for (int j = 0; j < 2; j++) temp_name[j + 11] = unicode2ascii(ldir->LDIR_Name3[j]);
                if (file_name) free(file_name);
                file_name = temp_name;

                dir_num++;
                dir = (struct DIR*)(clus[i].entry + dir_num * sizeof(struct DIR));
            }

            if (flag) {
                if (DEBUG) printf("wrong check sum in LDIRs.\n");
                continue;
            }

            if (file_name != NULL) {
                u8 chksum = chkSum((unsigned char*)dir->DIR_Name);
                if (chksum != checkSum) continue;
                for (int j = 0; j < strlen(file_name); j++) {
                    if ('.' == file_name[j]) {
                        file_name[j + 4] = '\0';
                        break;
                    }
                }
            } else {
                file_name = (char*)malloc(16);
                memset(file_name, '\0', 16);

                for (int j = 0; j < 8; j++) {
                    if (' ' == dir->DIR_Name[j]) break;
                    file_name[j] = dir->DIR_Name[j];
                }
                strcat(file_name, ".BMP");
            }

            u32 first_clus_id = (((u32)dir->DIR_FstClusHI << 16) + dir->DIR_FstClusLO) - 2;

            if (DEBUG) {
                // printf("first_clus_hi: %u\n", dir->DIR_FstClusHI);
                // printf("first_clus_lo: %u\n", dir->DIR_FstClusLO);
                printf("first_clus_id: %u\n", first_clus_id);
            }

            if (first_clus_id >= clus_num) continue;
            if (clus[first_clus_id].type != TYPE_BMP_HEADER) {
                continue;
            }

            char* file_path = (char*)malloc(strlen(file_name) + 16);
            memset(file_path, '\0', strlen(file_name) + 16);
            memcpy(file_path, "/tmp/", 5);
            strcat(file_path, file_name);

            // BMP处理
            struct bmp_header* bmp_head = (struct bmp_header*)clus[first_clus_id].entry;
            u32 bmp_file_sz = bmp_head->Size;
            u32 bmp_offset = bmp_head->Offset;
            u32 bmp_clus_num = bmp_file_sz % clus_sz == 0 ? bmp_file_sz / clus_sz : (bmp_file_sz / clus_sz) + 1;

            // 数据恢复
            struct bmp_info* bmp_i = (void*)bmp_head + sizeof(struct bmp_header);

            u32 bmp_width = bmp_i->Width * 3;
            u32 bmp_height = bmp_i->Height;
            if (bmp_width % 4 != 0) bmp_width += (4 - bmp_width % 4);
            u32 bmp_data_sz = bmp_width * bmp_height;
            u32 bmp_head_sz = sizeof(struct bmp_header) + sizeof(struct bmp_info);
            if (bmp_i->Compression != 0 || bmp_data_sz + bmp_head_sz != bmp_file_sz) {
                free(file_name);
                free(file_path);
                continue;
            }

            u8 bmp_buf[bmp_data_sz + 64];
            u8* buf_ptr = bmp_buf;

            memcpy(buf_ptr, bmp_head, bmp_head_sz);
            buf_ptr += bmp_head_sz;

            if (1 == bmp_clus_num) {
                memcpy(buf_ptr, (void*)bmp_head + bmp_head_sz, bmp_file_sz - bmp_head_sz);
                buf_ptr += bmp_file_sz - bmp_head_sz;
            } else {
                memcpy(buf_ptr, (void*)bmp_head + bmp_head_sz, clus_sz - bmp_head_sz);
                buf_ptr += clus_sz - bmp_head_sz;
            }
            bmp_clus_num--;
            if (DEBUG) printf("bmp clus num: %d\n", bmp_clus_num);

            int clus_id = first_clus_id;
            while (clus[clus_id].type != TYPE_BMP_DATA) clus_id += 1;
            u32 threshold = 80 * bmp_width;
            flag = 0;

            while (bmp_clus_num > 0) {
                // check valid
                if (DEBUG) printf("clus_id: %d, clus_id entry: %p\n", clus_id, clus[clus_id].entry);
                if (clus_id >= clus_num) {
                    flag = 1;
                    break;
                }

                u32 diff = chkBMP(buf_ptr, (u8*)clus[clus_id].entry, bmp_width);

                u32 min_diff = diff;
                int best_clus_id = clus_id;

                if (diff > threshold) {
                    for (int j = clus_id; j < clus_num; j++) {
                        if (TYPE_BMP_DATA != clus[j].type) continue;
                        if (DEBUG) printf("clus_j entry: %p\n", clus[j].entry);
                        u32 temp_diff = chkBMP(buf_ptr, (u8*)clus[j].entry, bmp_width);
                        if (min_diff > temp_diff) {
                            min_diff = temp_diff;
                            best_clus_id = j;
                        }
                    }
                    clus_id = best_clus_id;
                }

                if (1 == bmp_clus_num) {
                    memcpy(buf_ptr, clus[clus_id].entry, bmp_file_sz % clus_sz);
                    buf_ptr += bmp_file_sz % clus_sz;
                } else {
                    memcpy(buf_ptr, clus[clus_id].entry, clus_sz);
                    buf_ptr += clus_sz;
                }
                bmp_clus_num--;
                clus_id++;
            }

            if (flag) continue;

            int tmp_file = open(file_path, O_WRONLY | O_CREAT, S_IRUSR | S_IWUSR | S_IXUSR);
            write(tmp_file, (void*)bmp_buf, bmp_file_sz);
            close(tmp_file);

            char buf[64];
            char command[64];
            memset(command, '\0', sizeof(command));
            memcpy(command, "sha1sum ", 8);
            strcat(command, file_path);
            FILE* fp = popen(command, "r");
            assert(fp != NULL);
            fscanf(fp, "%s", buf);  // Get it!
            pclose(fp);
            printf("%s %s\n", buf, file_name);
            fflush(stdout);

            free(file_name);
            free(file_path);
        }
    }
}

int chkType(void* clus_ptr, int clus_sz)
{
    if (strncmp((char*)clus_ptr, "BM", 2) == 0) return TYPE_BMP_HEADER;
    char* c = (char*)clus_ptr;
    int zero_cnt = 0;
    int BMP_cnt = 0;
    for (; c < (char*)clus_ptr + clus_sz; c++) {
        if (0 == *c) {
            zero_cnt++;
        } else if ('B' == *c && strncmp(c, "BMP", 3) == 0) {
            BMP_cnt++;
        }
    }
    if (BMP_cnt >= 8)
        return TYPE_DIR;
    else if (clus_sz == zero_cnt)
        return TYPE_UNUSED;
    else
        return TYPE_BMP_DATA;
}

char unicode2ascii(u16 uc)
{
    if (uc >> 8)
        return uc >> 8;
    else
        return uc;
}

unsigned char chkSum(unsigned char* pFcbName)
{
    short FcbNameLen;
    unsigned char Sum = 0;
    for (FcbNameLen = 11; FcbNameLen != 0; FcbNameLen--) {
        // NOTE: The operation is an unsigned char rotate right
        Sum = ((Sum & 1) ? 0x80 : 0) + (Sum >> 1) + *pFcbName++;
    }
    return (Sum);
}

u32 chkBMP(u8* bmp_buf_end, u8* candi_clus, u32 bmp_width)
{
    u8* exist_pixel = bmp_buf_end - bmp_width;
    u8* candi_pixel = (u8*)candi_clus;
    u32 diff = 0;
    for (int _ = 0; _ < bmp_width; _++) {
        diff += abs(*exist_pixel - *candi_pixel);
        exist_pixel += 1;
        candi_pixel += 1;
    }
    return diff;
}