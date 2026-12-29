# os-workbench

Nanjing University Operating Systems (OS2021) coursework repository, containing MiniLabs (`M1`–`M5`), OSLabs (`L0`–`L2`, with `L3` VFS stubs), `abstract-machine`, and courseware notes.

## Lab Status

| Lab | Directory | Description | Status |
| --- | --- | --- | --- |
| **M1** | `pstree/` | Process tree printer (`/proc` traversal, `-p`, `-n`, `-V`) | Implemented |
| **M2** | `libco/` | User-space cooperative coroutine shared library (`co_start`, `co_yield`, `co_wait`) | Implemented |
| **M3** | `sperf/` | System call profiler via `strace -T` and `execve` | Implemented |
| **M4** | `crepl/` | Interactive C Read-Eval-Print-Loop using `gcc -shared` + `dlopen` | Implemented |
| **M5** | `frecov/` | FAT32 BMP file recovery tool (`mmap` + `sha1sum`) | Implemented |
| **L0** | `amgame/` | Bare-metal AbstractMachine interactive graphics game | Implemented |
| **L1** | `kernel/src/pmm.c` | Multi-processor physical memory allocator (slab + page runs) | Implemented |
| **L2** | `kernel/src/kmt.c`, `os.c`, `dev/` | Multi-processor kernel threads, spinlocks, semaphores, trap/IRQ handling | Implemented |
| **L3** | `kernel/src/vfs/`, `kernel/tools/mkfs.c` | Virtual File System (UFS, devfs, procfs) & `mkfs` | Stub / Unfinished |

## Building & Running (Linux / WSL)

> **Note:** Each lab's default `make` target runs `git` auto-commit via `Makefile.lab` (the course submission tracer). Use `make all` (or an explicit target such as `make pstree-64`) to build without creating tracer commits.

### MiniLabs (`M1`–`M5`)

In `pstree/`, `libco/`, `sperf/`, `crepl/`, or `frecov/`:

```bash
make all          # builds both 64-bit and 32-bit targets (requires gcc-multilib for 32-bit)
make <name>-64    # builds only the 64-bit binary (or <name>-64.so for libco)
```

For `libco` tests:

```bash
cd libco/tests && make all
LD_LIBRARY_PATH=.. ./libco-test-64
LD_LIBRARY_PATH=.. ./libco-test-32
```

### OSLabs (`amgame` and `kernel`)

In `amgame/` or `kernel/`:

```bash
make ARCH=x86_64-qemu        # or ARCH=x86-qemu / ARCH=native
make run ARCH=x86_64-qemu    # run in QEMU (or natively for ARCH=native)
```

## Courseware & Notes

- `my-courseware/`: Saved HTML snapshots of the NJU OS2021 lab specifications.
- `my-docs/`: Lab reports (`L0`–`L3`) and concurrency practice snippets.
