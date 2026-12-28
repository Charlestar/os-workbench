#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define ATTR_LONG_NAME 0x0F
#define LDIR_NAME_SIZE (5 + 6 + 2)

#define DEBUG 0

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;

enum clus_type { TYPE_DIR, TYPE_BMP_HEADER, TYPE_BMP_DATA, TYPE_UNUSED };

typedef struct cluster_ {
    const u8 *entry;
    int type;
} cluster;

struct fat_header {
    u8 BS_jmpBoot[3];
    u8 BS_OEMName[8];

    u16 BPB_BytsPerSec;
    u8 BPB_SecPerClus;
    u16 BPB_ResSecNum;
    u8 BPB_FATNum;
    u16 BPB_RootEntry;
    u16 BPB_SmallSec;
    u8 BPB_MediaDesc;
    u16 BPB_SecPerFAT16;
    u16 BPB_SecPerTrack;
    u16 BPB_HeadNum;
    u32 BPB_HiddenSec;
    u32 BPB_SecCount;
    u32 BPB_SecPerFAT32;
    u16 BPB_ExtFlags;
    u16 BPB_FSVersion;
    u32 BPB_RootClusterNum;
    u16 BPB_FSInfoSec;
    u16 BPB_BackupBootSec;
    u8 BPB_Res[12];

    u8 EBPB_PhyDriveNum;
    u8 EBPB_Res;
    u8 EBPB_ExtBootSign;
    u32 EBPB_VolumeSerialNum;
    u8 EBPB_VolumeLabel[11];
    u8 EBPB_FSType[8];

    u8 padding[420];
    u16 signature;
} __attribute__((packed));

struct DIR {
    u8 DIR_Name[11];
    u8 DIR_Attr;
    u8 DIR_NTRes;
    u8 DIR_CrtTimeTenth;
    u16 DIR_CrtTime;
    u16 DIR_CrtDate;
    u16 DIR_LstAccDate;
    u16 DIR_FstClusHI;
    u16 DIR_WrtTime;
    u16 DIR_WrtDate;
    u16 DIR_FstClusLO;
    u32 DIR_FileSize;
} __attribute__((packed));

struct LDIR {
    u8 LDIR_Ord;
    u16 LDIR_Name1[5];
    u8 LDIR_Attr;
    u8 LDIR_Type;
    u8 LDIR_Chksum;
    u16 LDIR_Name2[6];
    u16 LDIR_FstClusLO;
    u16 LDIR_Name3[2];
} __attribute__((packed));

struct bmp_header {
    uint16_t Type;
    uint32_t Size;
    uint32_t Reserved;
    uint32_t Offset;
} __attribute__((packed));

struct bmp_info {
    uint32_t InfoHeaderSize;
    int32_t Width;
    int32_t Height;
    uint16_t Planes;
    uint16_t BitCount;
    uint32_t Compression;
    uint32_t SizeImage;
    int32_t XPelsPerMeter;
    int32_t YPelsPerMeter;
    uint32_t ClrUsed;
    uint32_t ClrImportant;
} __attribute__((packed));

static int chk_type(const u8 *clus_ptr, size_t clus_sz);
static char unicode2ascii(u16 uc);
static unsigned char chk_sum(const unsigned char *pFcbName);
static uint64_t chk_bmp(const u8 *bmp_buf, const u8 *bmp_buf_end, const u8 *candi_clus,
                        size_t bmp_width, size_t clus_sz);

static bool is_valid_bmp_header(const u8 *clus_ptr, size_t clus_sz,
                                struct bmp_header *hdr_out, struct bmp_info *info_out)
{
    if (clus_sz < sizeof(struct bmp_header) + sizeof(struct bmp_info)) {
        return false;
    }

    struct bmp_header hdr;
    struct bmp_info info;
    memcpy(&hdr, clus_ptr, sizeof(hdr));
    memcpy(&info, clus_ptr + sizeof(hdr), sizeof(info));

    if (hdr.Type != 0x4D42) return false;  // 'B', 'M' in little-endian
    if (info.InfoHeaderSize != 40 || info.Planes != 1 || info.BitCount != 24 || info.Compression != 0) {
        return false;
    }
    if (info.Width <= 0 || info.Height <= 0) return false;
    if (hdr.Offset < sizeof(hdr) + sizeof(info) || hdr.Offset >= clus_sz || hdr.Offset > hdr.Size) {
        return false;
    }

    uint64_t row_stride = ((uint64_t)info.Width * 3ULL + 3ULL) & ~3ULL;
    uint64_t data_sz = row_stride * (uint64_t)info.Height;
    if (data_sz == 0 || data_sz + hdr.Offset != (uint64_t)hdr.Size) {
        return false;
    }

    if (hdr_out != NULL) *hdr_out = hdr;
    if (info_out != NULL) *info_out = info;
    return true;
}

static bool has_bmp_extension(const char *name)
{
    size_t len = strlen(name);
    if (len < 5) return false;
    return name[len - 4] == '.' &&
           tolower((unsigned char)name[len - 3]) == 'b' &&
           tolower((unsigned char)name[len - 2]) == 'm' &&
           tolower((unsigned char)name[len - 1]) == 'p';
}

static bool write_all(int fd, const u8 *buf, size_t len)
{
    size_t written = 0;
    while (written < len) {
        ssize_t n = write(fd, buf + written, len - written);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        written += (size_t)n;
    }
    return true;
}

static bool compute_sha1sum(const u8 *bmp_buf, size_t bmp_sz, char sha1_out[41])
{
    char tmp_path[] = "/tmp/frecov-XXXXXX";
    int tmp_fd = mkstemp(tmp_path);
    if (tmp_fd < 0) return false;

    bool ok = write_all(tmp_fd, bmp_buf, bmp_sz);
    if (close(tmp_fd) != 0) ok = false;
    if (!ok) {
        unlink(tmp_path);
        return false;
    }

    int pfd[2];
    if (pipe(pfd) != 0) {
        unlink(tmp_path);
        return false;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        unlink(tmp_path);
        return false;
    }

    if (pid == 0) {
        close(pfd[0]);
        if (dup2(pfd[1], STDOUT_FILENO) < 0) _exit(127);
        close(pfd[1]);
        char *argv[] = {"sha1sum", "--", tmp_path, NULL};
        execvp("sha1sum", argv);
        _exit(127);
    }

    close(pfd[1]);
    FILE *fp = fdopen(pfd[0], "r");
    bool got = false;
    if (fp != NULL) {
        if (fscanf(fp, "%40s", sha1_out) == 1) {
            got = true;
        }
        fclose(fp);
    } else {
        close(pfd[0]);
    }

    int status = 0;
    waitpid(pid, &status, 0);
    unlink(tmp_path);
    return got && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

int main(int argc, char *argv[])
{
    assert(sizeof(struct fat_header) == 512);

    if (argc < 2) {
        fprintf(stderr, "Usage: %s FILE\n", argv[0]);
        return EXIT_FAILURE;
    }

    int fd = open(argv[1], O_RDONLY);
    if (fd < 0) {
        perror("open");
        return EXIT_FAILURE;
    }

    struct stat statbuf;
    if (fstat(fd, &statbuf) != 0 || statbuf.st_size < (off_t)sizeof(struct fat_header)) {
        fprintf(stderr, "Invalid image file: %s\n", argv[1]);
        close(fd);
        return EXIT_FAILURE;
    }
    size_t file_size = (size_t)statbuf.st_size;

    void *img_addr = mmap(NULL, file_size, PROT_READ, MAP_SHARED, fd, 0);
    close(fd);
    if (img_addr == MAP_FAILED) {
        perror("mmap");
        return EXIT_FAILURE;
    }

    struct fat_header disk;
    memcpy(&disk, img_addr, sizeof(disk));
    if (disk.signature != 0xAA55 || disk.BPB_BytsPerSec < 512 ||
        disk.BPB_SecPerClus == 0 || disk.BPB_FATNum == 0) {
        fprintf(stderr, "Not a valid FAT32 image.\n");
        munmap(img_addr, file_size);
        return EXIT_FAILURE;
    }

    size_t fat_sectors = (size_t)disk.BPB_ResSecNum + (size_t)disk.BPB_SecPerFAT32 * (size_t)disk.BPB_FATNum;
    size_t data_offset = (size_t)disk.BPB_BytsPerSec * fat_sectors;
    size_t clus_sz = (size_t)disk.BPB_BytsPerSec * (size_t)disk.BPB_SecPerClus;

    if (data_offset >= file_size || clus_sz == 0) {
        fprintf(stderr, "Corrupted FAT32 geometry.\n");
        munmap(img_addr, file_size);
        return EXIT_FAILURE;
    }

    size_t max_clus_by_file = (file_size - data_offset) / clus_sz;
    size_t clus_num = max_clus_by_file;
    if ((size_t)disk.BPB_SecCount > fat_sectors) {
        size_t bpb_clus = ((size_t)disk.BPB_SecCount - fat_sectors) / (size_t)disk.BPB_SecPerClus;
        if (bpb_clus < clus_num) {
            clus_num = bpb_clus;
        }
    }

    if (clus_num == 0) {
        munmap(img_addr, file_size);
        return EXIT_SUCCESS;
    }

    const u8 *data_start = (const u8 *)img_addr + data_offset;
    if (DEBUG) printf("clus_num: %zu, clus_sz: %zu\n", clus_num, clus_sz);

    cluster *clus = calloc(clus_num, sizeof(cluster));
    if (clus == NULL) {
        perror("calloc");
        munmap(img_addr, file_size);
        return EXIT_FAILURE;
    }

    for (size_t i = 0; i < clus_num; i++) {
        const u8 *clus_ptr = data_start + i * clus_sz;
        clus[i].entry = clus_ptr;
        clus[i].type = chk_type(clus_ptr, clus_sz);
    }

    size_t entries_per_clus = clus_sz / sizeof(struct DIR);
    for (size_t i = 0; i < clus_num; i++) {
        if (clus[i].type != TYPE_DIR) continue;

        for (size_t dir_num = 0; dir_num < entries_per_clus; dir_num++) {
            struct DIR dir;
            memcpy(&dir, clus[i].entry + dir_num * sizeof(struct DIR), sizeof(dir));

            if (dir.DIR_Name[0] == 0xE5) continue;
            if (dir.DIR_Name[0] == 0x00) break;

            char *file_name = NULL;
            size_t ldir_num = 0;
            u8 check_sum = 0;
            bool lfn_bad = false;

            while (dir.DIR_Attr == ATTR_LONG_NAME) {
                struct LDIR ldir;
                memcpy(&ldir, &dir, sizeof(ldir));

                ldir_num++;
                size_t new_len = (size_t)LDIR_NAME_SIZE * ldir_num;
                char *temp_name = calloc(new_len + 1, 1);
                if (temp_name == NULL) {
                    free(file_name);
                    file_name = NULL;
                    lfn_bad = true;
                    break;
                }

                if (file_name != NULL) {
                    memcpy(temp_name + LDIR_NAME_SIZE, file_name,
                           (size_t)LDIR_NAME_SIZE * (ldir_num - 1));
                    if (check_sum != ldir.LDIR_Chksum) lfn_bad = true;
                } else {
                    check_sum = ldir.LDIR_Chksum;
                }

                for (int j = 0; j < 5; j++) temp_name[j] = unicode2ascii(ldir.LDIR_Name1[j]);
                for (int j = 0; j < 6; j++) temp_name[j + 5] = unicode2ascii(ldir.LDIR_Name2[j]);
                for (int j = 0; j < 2; j++) temp_name[j + 11] = unicode2ascii(ldir.LDIR_Name3[j]);

                free(file_name);
                file_name = temp_name;

                dir_num++;
                if (dir_num >= entries_per_clus) {
                    lfn_bad = true;
                    break;
                }
                memcpy(&dir, clus[i].entry + dir_num * sizeof(struct DIR), sizeof(dir));
            }

            if (lfn_bad || dir.DIR_Name[0] == 0xE5 || dir.DIR_Name[0] == 0x00) {
                free(file_name);
                if (dir.DIR_Name[0] == 0x00) break;
                continue;
            }

            if (file_name != NULL) {
                if (chk_sum(dir.DIR_Name) != check_sum || !has_bmp_extension(file_name)) {
                    free(file_name);
                    continue;
                }
            } else {
                if (memcmp(dir.DIR_Name + 8, "BMP", 3) != 0) {
                    continue;
                }
                file_name = calloc(16, 1);
                if (file_name == NULL) continue;
                size_t base_len = 8;
                while (base_len > 0 && dir.DIR_Name[base_len - 1] == ' ') {
                    base_len--;
                }
                if (base_len == 0) {
                    free(file_name);
                    continue;
                }
                memcpy(file_name, dir.DIR_Name, base_len);
                memcpy(file_name + base_len, ".BMP", 5);
            }

            u32 raw_clus = ((u32)dir.DIR_FstClusHI << 16) | (u32)dir.DIR_FstClusLO;
            if (raw_clus < 2) {
                free(file_name);
                continue;
            }
            size_t first_clus_id = (size_t)(raw_clus - 2);
            if (first_clus_id >= clus_num || clus[first_clus_id].type != TYPE_BMP_HEADER) {
                free(file_name);
                continue;
            }

            struct bmp_header bmp_head;
            struct bmp_info bmp_i;
            if (!is_valid_bmp_header(clus[first_clus_id].entry, clus_sz, &bmp_head, &bmp_i)) {
                free(file_name);
                continue;
            }

            size_t bmp_file_sz = (size_t)bmp_head.Size;
            if (bmp_file_sz > file_size) {
                free(file_name);
                continue;
            }

            size_t bmp_width = (((size_t)bmp_i.Width * 3U) + 3U) & ~(size_t)3U;
            size_t bmp_clus_num = (bmp_file_sz + clus_sz - 1) / clus_sz;

            u8 *bmp_buf = malloc(bmp_file_sz);
            if (bmp_buf == NULL) {
                free(file_name);
                continue;
            }

            u8 *buf_ptr = bmp_buf;
            size_t first_copy = (bmp_file_sz < clus_sz) ? bmp_file_sz : clus_sz;
            memcpy(buf_ptr, clus[first_clus_id].entry, first_copy);
            buf_ptr += first_copy;
            bmp_clus_num--;

            size_t clus_id = first_clus_id + 1;
            while (clus_id < clus_num && clus[clus_id].type != TYPE_BMP_DATA) {
                clus_id++;
            }

            bool failed = false;

            while (bmp_clus_num > 0) {
                if (clus_id >= clus_num) {
                    failed = true;
                    break;
                }

                size_t copy_sz = clus_sz;
                if (bmp_clus_num == 1) {
                    size_t rem = bmp_file_sz % clus_sz;
                    copy_sz = (rem == 0) ? clus_sz : rem;
                }

                size_t avail = (size_t)(buf_ptr - bmp_buf);
                size_t cmp_len = (bmp_width < copy_sz) ? bmp_width : copy_sz;
                uint64_t threshold = 80ULL * (uint64_t)cmp_len;

                if (clus[clus_id].type != TYPE_BMP_DATA) {
                    while (clus_id < clus_num && clus[clus_id].type != TYPE_BMP_DATA) {
                        clus_id++;
                    }
                    if (clus_id >= clus_num) {
                        failed = true;
                        break;
                    }
                }

                if (avail >= bmp_width) {
                    uint64_t diff = chk_bmp(bmp_buf, buf_ptr, clus[clus_id].entry, bmp_width, copy_sz);
                    uint64_t min_diff = diff;
                    size_t best_clus_id = clus_id;

                    if (diff > threshold) {
                        for (size_t j = clus_id; j < clus_num; j++) {
                            if (clus[j].type != TYPE_BMP_DATA) continue;
                            uint64_t temp_diff = chk_bmp(bmp_buf, buf_ptr, clus[j].entry, bmp_width, copy_sz);
                            if (temp_diff < min_diff) {
                                min_diff = temp_diff;
                                best_clus_id = j;
                            }
                        }
                        clus_id = best_clus_id;
                    }
                }

                memcpy(buf_ptr, clus[clus_id].entry, copy_sz);
                buf_ptr += copy_sz;
                bmp_clus_num--;
                clus_id++;
            }

            if (!failed) {
                char sha1[41];
                if (compute_sha1sum(bmp_buf, bmp_file_sz, sha1)) {
                    printf("%s %s\n", sha1, file_name);
                    fflush(stdout);
                }
            }

            free(bmp_buf);
            free(file_name);
        }
    }

    free(clus);
    munmap(img_addr, file_size);
    return EXIT_SUCCESS;
}

static int chk_type(const u8 *clus_ptr, size_t clus_sz)
{
    if (is_valid_bmp_header(clus_ptr, clus_sz, NULL, NULL)) {
        return TYPE_BMP_HEADER;
    }

    size_t zero_cnt = 0;
    size_t bmp_cnt = 0;
    size_t aligned_bmp_entries = 0;
    for (size_t i = 0; i < clus_sz; i++) {
        if (clus_ptr[i] == 0) {
            zero_cnt++;
        } else if (clus_ptr[i] == 'B' && i + 3 <= clus_sz && memcmp(clus_ptr + i, "BMP", 3) == 0) {
            bmp_cnt++;
        }
    }

    size_t entries = clus_sz / sizeof(struct DIR);
    for (size_t e = 0; e < entries; e++) {
        const u8 *ent = clus_ptr + e * sizeof(struct DIR);
        if (ent[0] == 0x00) break;
        if (ent[0] == 0xE5) continue;
        u8 attr = ent[11];
        if (attr != ATTR_LONG_NAME && (attr & 0xC0) == 0 && memcmp(ent + 8, "BMP", 3) == 0) {
            aligned_bmp_entries++;
        }
    }

    if (bmp_cnt >= 8 || (aligned_bmp_entries >= 1 && zero_cnt >= clus_sz / 2)) {
        return TYPE_DIR;
    }
    if (zero_cnt == clus_sz) {
        return TYPE_UNUSED;
    }
    return TYPE_BMP_DATA;
}

static char unicode2ascii(u16 uc)
{
    if (uc == 0x0000 || uc == 0xFFFF) return '\0';
    if (uc < 0x80) return (char)uc;
    return '?';
}

static unsigned char chk_sum(const unsigned char *pFcbName)
{
    unsigned char sum = 0;
    for (int len = 11; len != 0; len--) {
        sum = (unsigned char)(((sum & 1) ? 0x80 : 0) + (sum >> 1) + *pFcbName++);
    }
    return sum;
}

static uint64_t chk_bmp(const u8 *bmp_buf, const u8 *bmp_buf_end, const u8 *candi_clus,
                        size_t bmp_width, size_t copy_sz)
{
    size_t avail = (size_t)(bmp_buf_end - bmp_buf);
    if (avail < bmp_width) return 0;

    size_t cmp_len = (bmp_width < copy_sz) ? bmp_width : copy_sz;
    const u8 *exist_pixel = bmp_buf_end - bmp_width;
    uint64_t diff = 0;
    for (size_t i = 0; i < cmp_len; i++) {
        int delta = (int)exist_pixel[i] - (int)candi_clus[i];
        diff += (uint64_t)(delta < 0 ? -delta : delta);
    }
    return diff;
}
