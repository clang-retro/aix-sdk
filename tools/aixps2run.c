/*
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 * Copyright (c) 2026 clang-retro contributors
 *
 * aixps2run: run a static IBM AIX PS/2 program (an i386 COFF executable)
 * on Linux, for testing.
 *
 *   aixps2run [-v] PROGRAM [ARGS...]
 *
 * Linux doesn't load COFF programs, so aixps2run makes an ELF file in
 * memory with a program header for the COFF text and one for the data and
 * bss, at their addresses, in front of the COFF file itself, and Linux
 * loads that. It needs the text above vm.mmap_min_addr (64K on most
 * distributions), below which Linux maps nothing: clang's aixps2.ld links
 * it at 0x100d0.
 *
 * Then aixps2run follows the program with ptrace. AIX PS/2 programs make
 * system calls with lcall $7,$0, the number in eax and the arguments on
 * the stack above a return address. Linux has no call gate there, so the
 * lcall faults (SIGSEGV), and aixps2run puts the Linux call that does the
 * same work in the registers, an int $0x80 over the lcall for one step,
 * and then the lcall back. The kernel runs the call in the program, so
 * memory, files and brk are the program's own. The result goes back the
 * AIX PS/2 way: in eax, with the carry flag set and an AIX PS/2 error
 * number on failure, and struct stat converted. Then the program goes on
 * after the lcall.
 *
 * -v prints each call. Only what the C library in the sysroot uses is
 * translated; any other call fails with ENOSYS. Needs an x86-64 or i386
 * Linux host that runs 32-bit programs, with memfd_create (Linux 3.17).
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/personality.h>
#include <sys/ptrace.h>
#include <sys/uio.h>
#include <sys/user.h>
#include <sys/wait.h>
#include <unistd.h>

#if defined(__x86_64__)
#define R_NR(r) ((r).orig_rax)
#define R_AX(r) ((r).rax)
#define R_BX(r) ((r).rbx)
#define R_CX(r) ((r).rcx)
#define R_DX(r) ((r).rdx)
#define R_SI(r) ((r).rsi)
#define R_DI(r) ((r).rdi)
#define R_BP(r) ((r).rbp)
#define R_SP(r) ((r).rsp)
#define R_FL(r) ((r).eflags)
#define R_IP(r) ((r).rip)
#elif defined(__i386__)
#define R_NR(r) ((r).orig_eax)
#define R_AX(r) ((r).eax)
#define R_BX(r) ((r).ebx)
#define R_CX(r) ((r).ecx)
#define R_DX(r) ((r).edx)
#define R_SI(r) ((r).esi)
#define R_DI(r) ((r).edi)
#define R_BP(r) ((r).ebp)
#define R_SP(r) ((r).esp)
#define R_FL(r) ((r).eflags)
#define R_IP(r) ((r).eip)
#else
#error "aixps2run needs an x86 Linux host"
#endif

/* Linux i386 system call numbers. */
enum {
    L_read = 3, L_write = 4, L_open = 5, L_close = 6, L_link = 9,
    L_unlink = 10, L_chdir = 12, L_time = 13, L_lseek = 19, L_getpid = 20,
    L_access = 33, L_kill = 37, L_rename = 38, L_mkdir = 39, L_rmdir = 40,
    L_brk = 45, L_ioctl = 54, L_gettimeofday = 78, L_stat64 = 195,
    L_lstat64 = 196, L_fstat64 = 197, L_exit_group = 252,
    L_chmod = 15, L_pause = 29, L_utime = 30, L_fcntl = 55, L_poll = 168,
    L_getdents64 = 220, L_statfs64 = 268, L_fstatfs64 = 269,
};

/* AIX PS/2's numbers (from its libc): System V's for the old calls. */
enum {
    A_exit = 1, A_read = 3, A_write = 4, A_open = 5, A_close = 6,
    A_link = 9, A_unlink = 10, A_chdir = 12, A_time = 13, A_brk = 17,
    A_lseek = 19, A_getpid = 20, A_access = 33, A_kill = 37, A_ioctl = 54,
    A_rmdir = 79, A_mkdir = 80, A_gettimeofday = 182, A_rename = 222,
    A_statx = 248, A_fstatx = 249,
    /* The System V Release 3 calls. */
    A_chmod = 15, A_pause = 29, A_utime = 30, A_statfs = 35, A_fstatfs = 38,
    A_fcntl = 62, A_getdents = 81, A_poll = 87,
};

enum { X_none, X_brk, X_stat, X_ioctl, X_dents, X_statfs };

/* Linux directory entries (struct linux_dirent64), n bytes at l, to System
 * V ones (d_ino and d_off of 32 bits, d_reclen, d_name) at b. Returns the
 * size of the System V entries, which is not more than n. */
static size_t dents_to_sysv(const unsigned char *l, size_t n, unsigned char *b)
{
    size_t out = 0;
    for (size_t o = 0; o + 19 < n;) {
        uint64_t ino, off;
        uint16_t lreclen, reclen;
        memcpy(&ino, l + o, 8);
        memcpy(&off, l + o + 8, 8);
        memcpy(&lreclen, l + o + 16, 2);
        if (lreclen < 20)
            break;
        const char *name = (const char *)l + o + 19;
        size_t      len = strnlen(name, lreclen - 19);
        uint32_t    ino32 = (uint32_t)ino, off32 = (uint32_t)off;
        reclen = (uint16_t)((10 + len + 1 + 3) & ~3u);
        memset(b + out, 0, reclen);
        memcpy(b + out, &ino32, 4);
        memcpy(b + out + 4, &off32, 4);
        memcpy(b + out + 8, &reclen, 2);
        memcpy(b + out + 10, name, len);
        out += reclen;
        o += lreclen;
    }
    return out;
}

/* Linux struct statfs64 (i386, 84 bytes) at l to the System V struct
 * statfs (40 bytes: a short, then six longs, the name and the pack) at b. */
static void statfs_to_sysv(const unsigned char *l, unsigned char *b)
{
    uint32_t v[6];
    memset(b, 0, 40);
    v[0] = *(const uint32_t *)(l + 4);            /* f_bsize */
    v[1] = *(const uint32_t *)(l + 60);           /* f_frsize */
    v[2] = (uint32_t)*(const uint64_t *)(l + 8);  /* f_blocks */
    v[3] = (uint32_t)*(const uint64_t *)(l + 16); /* f_bfree */
    v[4] = (uint32_t)*(const uint64_t *)(l + 32); /* f_files */
    v[5] = (uint32_t)*(const uint64_t *)(l + 40); /* f_ffree */
    memcpy(b + 4, v, 24);
}

static int   verbose;
static pid_t child;
extern char **environ;

static int rmem(uint32_t addr, void *buf, size_t n)
{
    struct iovec l = { buf, n }, r = { (void *)(uintptr_t)addr, n };
    return process_vm_readv(child, &l, 1, &r, 1, 0) == (ssize_t)n ? 0 : -1;
}

/* Writes go through ptrace, which also writes read-only pages (the lcall
 * in the program's text). */
static int wmem(uint32_t addr, const void *buf, size_t n)
{
    uint32_t start = addr & ~(uint32_t)(sizeof(long) - 1);
    for (uint32_t a = start; a < addr + n; a += sizeof(long)) {
        errno = 0;
        long w = ptrace(PTRACE_PEEKDATA, child, (void *)(uintptr_t)a, 0);
        if (errno)
            return -1;
        for (unsigned i = 0; i < sizeof(long); i++)
            if (a + i >= addr && a + i < addr + n)
                ((unsigned char *)&w)[i] = ((const unsigned char *)buf)[a + i - addr];
        if (ptrace(PTRACE_POKEDATA, child, (void *)(uintptr_t)a, (void *)w) < 0)
            return -1;
    }
    return 0;
}

/* Linux error numbers to AIX PS/2 ones (<sys/errno.h>). 1 to 34 are
 * the same. */
static uint32_t aix_errno(int e)
{
    switch (e) {
    case 35: return 45;  /* EDEADLK */
    case 36: return 86;  /* ENAMETOOLONG */
    case 37: return 49;  /* ENOLCK */
    case 38: return 109; /* ENOSYS */
    case 39: return 87;  /* ENOTEMPTY */
    case 40: return 85;  /* ELOOP */
    case 42: return 35;  /* ENOMSG */
    case 43: return 36;  /* EIDRM */
    case 116: return 52; /* ESTALE */
    default: return e <= 34 ? (uint32_t)e : 22; /* else EINVAL */
    }
}

/* AIX PS/2 open flags to Linux ones. */
static uint32_t open_flags(uint32_t f)
{
    uint32_t l = f & 3;               /* O_RDONLY, O_WRONLY, O_RDWR */
    if (f & 0000004) l |= 04000;      /* O_NDELAY, O_NONBLOCK */
    if (f & 0000010) l |= 02000;      /* O_APPEND */
    if (f & 0200000) l |= 04010000;   /* O_SYNC */
    if (f & 0000400) l |= 0100;       /* O_CREAT */
    if (f & 0001000) l |= 01000;      /* O_TRUNC */
    if (f & 0002000) l |= 0200;       /* O_EXCL */
    if (f & 0000200) l |= 0400;       /* O_NOCTTY */
    return l;
}

/* AIX PS/2 signal numbers (<sys/signal.h>) to Linux ones, for kill. */
static uint32_t linux_sig(uint32_t s)
{
    static const unsigned char map[35] = {
        0, 1, 2, 3, 4, 5, 6, 0 /* EMT */, 8, 9, 7 /* BUS */, 11, 31 /* SYS */,
        13, 14, 15, 23 /* URG */, 19 /* STOP */, 20 /* TSTP */, 18 /* CONT */,
        17 /* CHLD */, 21 /* TTIN */, 22 /* TTOU */, 29 /* IO */, 24, 25,
        0, 0 /* MSG */, 28 /* WINCH */, 30 /* PWR */, 10 /* USR1 */,
        12 /* USR2 */, 27 /* PROF */, 0 /* DANGER */, 26 /* VTALRM */,
    };
    return s < 35 ? map[s] : 0;
}

/* Linux struct stat64 (i386) to the first 100 bytes (STATSIZE) of AIX
 * PS/2's struct stat, which its libc asks statx for. */
static void stat_to_aix(const unsigned char *l, unsigned char *b)
{
#define G32(o) (*(const uint32_t *)(l + (o)))
#define G64(o) (*(const uint64_t *)(l + (o)))
#define P16(o, v) (*(uint16_t *)(b + (o)) = (uint16_t)(v))
#define P32(o, v) (*(uint32_t *)(b + (o)) = (uint32_t)(v))
    memset(b, 0, 100);
    P32(0, G64(0));   /* st_dev */
    P32(4, G64(88));  /* st_ino */
    P32(8, G32(16));  /* st_mode */
    P16(12, G32(20)); /* st_nlink */
    P32(16, G32(24)); /* st_uid */
    P32(20, G32(28)); /* st_gid */
    P32(24, G64(32)); /* st_rdev */
    P32(28, G64(44)); /* st_size */
    P32(32, G32(64)); /* st_atime */
    P32(40, G32(72)); /* st_mtime */
    P32(48, G32(80)); /* st_ctime */
    P32(56, G32(52)); /* st_blksize */
    P32(60, G64(56)); /* st_blocks */
}

/* What aixps2run needs from the COFF headers. */
struct coff {
    uint32_t tvaddr, tsize, toff, dvaddr, dsize, doff, bsize, entry;
};

static uint32_t g16(const unsigned char *p) { return (uint32_t)(p[0] | p[1] << 8); }
static uint32_t g32(const unsigned char *p) { return g16(p) | g16(p + 2) << 16; }

static int read_coff(const unsigned char *f, size_t n, struct coff *c, const char *name)
{
    if (n < 20 || (g16(f) != 0x175 && g16(f) != 0x14c)) {
        fprintf(stderr, "aixps2run: %s: not an i386 COFF program\n", name);
        return -1;
    }
    uint32_t nscns = g16(f + 2), opt = g16(f + 16);
    if (opt < 28 || n < 20 + opt + 40 * nscns || g16(f + 20) != 0x10b) {
        fprintf(stderr, "aixps2run: %s: not a demand-paged (0x10b) program\n", name);
        return -1;
    }
    memset(c, 0, sizeof *c);
    c->entry = g32(f + 20 + 16);
    for (uint32_t i = 0; i < nscns; i++) {
        const unsigned char *s = f + 20 + opt + 40 * i;
        uint32_t flags = g32(s + 36);
        if (flags & 0x20) {
            c->tvaddr = g32(s + 12);
            c->tsize = g32(s + 16);
            c->toff = g32(s + 20);
        } else if (flags & 0x40) {
            c->dvaddr = g32(s + 12);
            c->dsize = g32(s + 16);
            c->doff = g32(s + 20);
        } else if (flags & 0x80) {
            c->bsize = g32(s + 16);
            if (!c->dvaddr)
                c->dvaddr = g32(s + 12);
        } else if (flags & 0x800) {
            fprintf(stderr, "aixps2run: %s: uses shared libraries\n", name);
            return -1;
        }
    }
    unsigned long minaddr = 4096;
    FILE *mf = fopen("/proc/sys/vm/mmap_min_addr", "r");
    if (mf) {
        if (fscanf(mf, "%lu", &minaddr) != 1 || minaddr < 4096)
            minaddr = 4096;
        fclose(mf);
    }
    if (c->tvaddr < minaddr) {
        fprintf(stderr, "aixps2run: %s: the text is at 0x%x, below "
                "vm.mmap_min_addr (0x%lx), where Linux maps nothing; link it "
                "at 0x100d0 (clang's aixps2.ld does)\n", name,
                (unsigned)c->tvaddr, minaddr);
        return -1;
    }
    if ((uint64_t)c->toff + c->tsize > n || (uint64_t)c->doff + c->dsize > n ||
        c->toff % 4096 != c->tvaddr % 4096 ||
        (c->dsize && c->doff % 4096 != c->dvaddr % 4096)) {
        fprintf(stderr, "aixps2run: %s: bad section layout\n", name);
        return -1;
    }
    return 0;
}

static void p16(unsigned char *p, uint32_t v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); }
static void p32(unsigned char *p, uint32_t v) { p16(p, v & 0xffff); p16(p + 2, v >> 16); }

/* An ELF file for Linux to load: a page with the ELF header and the two
 * program headers, then the COFF file. */
static int make_elf(const unsigned char *f, size_t n, const struct coff *c)
{
    static const unsigned char ident[16] = { 0x7f, 'E', 'L', 'F', 1, 1, 1 };
    unsigned char h[4096];
    memset(h, 0, sizeof h);
    memcpy(h, ident, 16);
    p16(h + 16, 2);   /* ET_EXEC */
    p16(h + 18, 3);   /* EM_386 */
    p32(h + 20, 1);
    p32(h + 24, c->entry);
    p32(h + 28, 52);  /* e_phoff */
    p16(h + 40, 52);  /* e_ehsize */
    p16(h + 42, 32);  /* e_phentsize */
    p16(h + 44, 2);   /* e_phnum */
    p16(h + 46, 40);  /* e_shentsize */
    unsigned char *ph = h + 52;
    /* The text, read and execute. */
    p32(ph + 0, 1);
    p32(ph + 4, 4096 + c->toff);
    p32(ph + 8, c->tvaddr);
    p32(ph + 12, c->tvaddr);
    p32(ph + 16, c->tsize);
    p32(ph + 20, c->tsize);
    p32(ph + 24, 5);
    p32(ph + 28, 4096);
    /* The data and the bss after it, read and write. */
    ph += 32;
    p32(ph + 0, 1);
    p32(ph + 4, 4096 + c->doff);
    p32(ph + 8, c->dvaddr);
    p32(ph + 12, c->dvaddr);
    p32(ph + 16, c->dsize);
    p32(ph + 20, c->dsize + c->bsize);
    p32(ph + 24, 6);
    p32(ph + 28, 4096);
    int fd = memfd_create("aixps2", 0);
    if (fd < 0) {
        perror("aixps2run: memfd_create");
        return -1;
    }
    if (write(fd, h, sizeof h) != (ssize_t)sizeof h || write(fd, f, n) != (ssize_t)n) {
        perror("aixps2run: write");
        return -1;
    }
    return fd;
}

static const unsigned char lcall7[7] = { 0x9a, 0, 0, 0, 0, 7, 0 };

int main(int argc, char **argv)
{
    int a = 1;
    for (; a < argc && argv[a][0] == '-' && argv[a][1]; a++) {
        if (strcmp(argv[a], "-v") == 0)
            verbose = 1;
        else
            break;
    }
    if (a >= argc) {
        fprintf(stderr, "usage: aixps2run [-v] PROGRAM [ARGS...]\n");
        return 2;
    }

    FILE *pf = fopen(argv[a], "rb");
    if (!pf) {
        perror(argv[a]);
        return 127;
    }
    static unsigned char file[64 << 20];
    size_t fn = fread(file, 1, sizeof file, pf);
    fclose(pf);
    struct coff c;
    if (read_coff(file, fn, &c, argv[a]) < 0)
        return 126;
    int efd = make_elf(file, fn, &c);
    if (efd < 0)
        return 126;

    child = fork();
    if (child < 0) {
        perror("fork");
        return 2;
    }
    if (child == 0) {
        /* No address randomization: the heap then starts right after the
         * bss, where AIX PS/2 puts it, and brk() can grow it. */
        personality(ADDR_NO_RANDOMIZE);
        ptrace(PTRACE_TRACEME, 0, 0, 0);
        raise(SIGSTOP);
        fexecve(efd, argv + a, environ);
        perror(argv[a]);
        _exit(127);
    }

    int st;
    waitpid(child, &st, 0);
    ptrace(PTRACE_SETOPTIONS, child, 0, (void *)(long)PTRACE_O_EXITKILL);

    int sig = 0;
    for (;;) {
        if (ptrace(PTRACE_CONT, child, 0, (void *)(long)sig) < 0)
            break;
        sig = 0;
        if (waitpid(child, &st, 0) < 0)
            break;
        if (WIFEXITED(st))
            return WEXITSTATUS(st);
        if (WIFSIGNALED(st)) {
            fprintf(stderr, "aixps2run: program killed by signal %d\n", WTERMSIG(st));
            return 128 + WTERMSIG(st);
        }
        if (!WIFSTOPPED(st))
            continue;
        if (WSTOPSIG(st) != SIGSEGV) {
            /* The SIGTRAP after execve is the debugger's, not the program's. */
            sig = WSTOPSIG(st) == SIGTRAP ? 0 : WSTOPSIG(st);
            continue;
        }

        struct user_regs_struct r, saved;
        ptrace(PTRACE_GETREGS, child, 0, &r);
        saved = r;
        uint32_t      ip = (uint32_t)R_IP(r), sp = (uint32_t)R_SP(r);
        unsigned char insn[7];
        if (rmem(ip, insn, 7) < 0 || memcmp(insn, lcall7, 7) != 0) {
            sig = SIGSEGV; /* a real fault */
            continue;
        }

        uint32_t snr = (uint32_t)R_AX(r), arg[4] = { 0 };
        rmem(sp + 4, arg, sizeof arg);
        long     nr = -1;
        int      extra = X_none;
        uint32_t la[3] = { arg[0], arg[1], arg[2] };
        uint32_t scratch = (sp - 512) & ~15u; /* below the program's stack */
        switch (snr) {
        case A_exit: nr = L_exit_group; break;
        case A_read: nr = L_read; break;
        case A_write: nr = L_write; break;
        case A_open: nr = L_open; la[1] = open_flags(arg[1]); break;
        case A_close: nr = L_close; break;
        case A_link: nr = L_link; break;
        case A_unlink: nr = L_unlink; break;
        case A_chdir: nr = L_chdir; break;
        case A_time: nr = L_time; la[0] = 0; break;
        case A_brk: nr = L_brk; extra = X_brk; break;
        case A_lseek: nr = L_lseek; break;
        case A_getpid: nr = L_getpid; break;
        case A_access: nr = L_access; break;
        case A_kill: nr = L_kill; la[1] = linux_sig(arg[1]); break;
        case A_ioctl:
            /* TCGETA, for isatty: Linux's TCGETS has the same number and a
             * bigger structure, so it goes into the scratch space. */
            if (arg[1] == 0x5401) {
                nr = L_ioctl; la[2] = scratch; extra = X_ioctl;
            }
            break;
        case A_rmdir: nr = L_rmdir; break;
        case A_mkdir: nr = L_mkdir; break;
        /* struct timeval is two longs on both. */
        case A_gettimeofday: nr = L_gettimeofday; break;
        case A_rename: nr = L_rename; break;
        /* statx(path, buf, len, cmd) and fstatx(fd, buf, len, cmd): cmd 1
         * doesn't follow a symbolic link. Up to the 100 bytes AIX PS/2's
         * libc asks for are written. */
        case A_statx:
        case A_fstatx:
            if (arg[2] <= 100) {
                nr = snr == A_fstatx ? L_fstat64 : (arg[3] & 1) ? L_lstat64 : L_stat64;
                la[1] = scratch; extra = X_stat;
            }
            break;
        case A_chmod: nr = L_chmod; break;
        case A_pause: nr = L_pause; break;
        case A_utime: nr = L_utime; break;
        case A_statfs: nr = L_statfs64; la[1] = 84; la[2] = scratch; extra = X_statfs; break;
        case A_fstatfs: nr = L_fstatfs64; la[1] = 84; la[2] = scratch; extra = X_statfs; break;
        case A_fcntl:
            /* F_DUPFD, F_GETFD, F_SETFD, F_GETFL: the same numbers. */
            if (arg[1] <= 3)
                nr = L_fcntl;
            break;
        case A_getdents: nr = L_getdents64; extra = X_dents; break;
        case A_poll: nr = L_poll; break;
        default: break;
        }

        long res;
        if (nr < 0) {
            res = -38; /* ENOSYS */
        } else {
            /* int $0x80 over the lcall, for one step. */
            static const unsigned char int80[2] = { 0xcd, 0x80 };
            R_AX(r) = nr;
            R_BX(r) = la[0];
            R_CX(r) = la[1];
            R_DX(r) = la[2];
            R_NR(r) = -1;
            ptrace(PTRACE_SETREGS, child, 0, &r);
            wmem(ip, int80, 2);
            ptrace(PTRACE_SINGLESTEP, child, 0, 0);
            if (waitpid(child, &st, 0) < 0)
                break;
            if (WIFEXITED(st))
                return WEXITSTATUS(st);
            if (WIFSIGNALED(st))
                return 128 + WTERMSIG(st);
            wmem(ip, lcall7, 7);
            ptrace(PTRACE_GETREGS, child, 0, &r);
            res = (int32_t)(uint32_t)R_AX(r);
        }

        if (res >= 0) {
            if (extra == X_brk) {
                /* Linux returns the new break; AIX PS/2's brk, 0 or failure. */
                res = (uint32_t)res >= arg[0] ? 0 : -12; /* ENOMEM */
            } else if (extra == X_stat) {
                unsigned char l[96], b[100];
                rmem(scratch, l, 96);
                stat_to_aix(l, b);
                wmem(arg[1], b, arg[2]);
                res = 0;
            } else if (extra == X_ioctl) {
                res = 0;
            } else if (extra == X_statfs) {
                unsigned char l[84], b[40];
                rmem(scratch, l, 84);
                statfs_to_sysv(l, b);
                wmem(arg[1], b, 40);
                res = 0;
            } else if (extra == X_dents && res > 0) {
                unsigned char *l = malloc((size_t)res), *b = malloc((size_t)res);
                if (l && b && rmem(arg[1], l, (size_t)res) == 0) {
                    size_t out = dents_to_sysv(l, (size_t)res, b);
                    wmem(arg[1], b, out);
                    res = (long)out;
                } else {
                    res = -12; /* ENOMEM */
                }
                free(l);
                free(b);
            }
        }
        if (verbose)
            fprintf(stderr, "aixps2run: call %u (%#x, %#x, %#x) = %ld\n", snr, arg[0],
                    arg[1], arg[2], res);

        r = saved;
        R_IP(r) = ip + 7;
        if (res < 0 && res > -4096) {
            R_AX(r) = aix_errno((int)-res);
            R_FL(r) |= 1;
        } else {
            R_AX(r) = (uint32_t)res;
            R_FL(r) &= ~1ul;
        }
        ptrace(PTRACE_SETREGS, child, 0, &r);
    }
    return 2;
}
