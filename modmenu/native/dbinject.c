/*
 * DBroot Mod Menu - ARM64 ptrace injector (freestanding static PIE, runs as root).
 *
 * Usage: dbinject <pid> <path-to-libdbmenu.so>
 *
 * Attaches to the target process, finds a syscall gadget in libc, makes a remote
 * mmap, writes the library path + a BRK sentinel, calls dlopen() in the target,
 * restores registers and detaches.
 */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef signed long long s64;
typedef long ssize_t;
typedef unsigned long size_t;

#define SYS_openat 56
#define SYS_close 57
#define SYS_read 63
#define SYS_write 64
#define SYS_pread64 67
#define SYS_pwrite64 68
#define SYS_ptrace 117
#define SYS_wait4 260
#define SYS_exit_group 94
#define SYS_mmap 222

#define AT_FDCWD -100
#define O_RDONLY 0
#define O_RDWR 2

#define PTRACE_CONT 7
#define PTRACE_ATTACH 16
#define PTRACE_DETACH 17
#define PTRACE_GETREGSET 0x4204
#define PTRACE_SETREGSET 0x4205
#define NT_PRSTATUS 1

#define SIGTRAP 5
#define SIGSEGV 11

struct user_pt_regs {
    u64 regs[31];
    u64 sp;
    u64 pc;
    u64 pstate;
};

struct iovec_min {
    void *iov_base;
    u64 iov_len;
};

void *memset(void *dst, int c, size_t n)
{
    u8 *d = (u8 *)dst;
    while (n--)
        *d++ = (u8)c;
    return dst;
}

void *memcpy(void *dst, const void *src, size_t n)
{
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    while (n--)
        *d++ = *s++;
    return dst;
}

static long sc6(long n, long a0, long a1, long a2, long a3, long a4, long a5)
{
    register long x8 asm("x8") = n;
    register long x0 asm("x0") = a0;
    register long x1 asm("x1") = a1;
    register long x2 asm("x2") = a2;
    register long x3 asm("x3") = a3;
    register long x4 asm("x4") = a4;
    register long x5 asm("x5") = a5;
    asm volatile("svc #0"
                 : "+r"(x0)
                 : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5)
                 : "memory", "cc");
    return x0;
}

static void put_str(const char *s)
{
    size_t n = 0;
    while (s[n])
        n++;
    sc6(SYS_write, 1, (long)s, (long)n, 0, 0, 0);
}

static void put_str2(const char *s)
{
    size_t n = 0;
    while (s[n])
        n++;
    sc6(SYS_write, 2, (long)s, (long)n, 0, 0, 0);
}

static void put_hex(u64 v)
{
    char buf[19];
    buf[0] = '0';
    buf[1] = 'x';
    for (int i = 0; i < 16; i++) {
        int d = (int)((v >> (60 - i * 4)) & 0xf);
        buf[2 + i] = (char)(d < 10 ? '0' + d : 'a' + d - 10);
    }
    buf[18] = 0;
    put_str(buf);
}

static void put_int(long v)
{
    char buf[24];
    int n = 0;
    if (v == 0) {
        put_str("0");
        return;
    }
    if (v < 0) {
        put_str("-");
        v = -v;
    }
    while (v > 0 && n < 22) {
        buf[n++] = (char)('0' + v % 10);
        v /= 10;
    }
    char out[24];
    int o = 0;
    while (n > 0)
        out[o++] = buf[--n];
    out[o] = 0;
    put_str(out);
}

static size_t slen(const char *s)
{
    size_t n = 0;
    while (s[n])
        n++;
    return n;
}

static int contains(const char *hay, const char *needle)
{
    size_t nl = slen(needle);
    for (; *hay; hay++) {
        size_t i = 0;
        while (i < nl && hay[i] == needle[i])
            i++;
        if (i == nl)
            return 1;
    }
    return 0;
}

static void copy_str(char *dst, const char *src, int cap)
{
    int i = 0;
    while (src[i] && i < cap - 1) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = 0;
}

static long parse_long(const char *s)
{
    long sign = 1;
    if (*s == '-') {
        sign = -1;
        s++;
    }
    long v = 0;
    while (*s >= '0' && *s <= '9') {
        v = v * 10 + (*s - '0');
        s++;
    }
    return v * sign;
}

static u64 parse_hex(const char **ps)
{
    const char *s = *ps;
    u64 v = 0;
    for (;;) {
        char c = *s;
        int d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else break;
        v = (v << 4) | (u64)d;
        s++;
    }
    *ps = s;
    return v;
}

static void skip_spaces(const char **ps)
{
    while (**ps == ' ' || **ps == '\t')
        (*ps)++;
}

static int wait_stop(int pid, int *sig)
{
    for (int tries = 0; tries < 100; tries++) {
        int status = 0;
        long r = sc6(SYS_wait4, pid, (long)&status, 0, 0, 0, 0);
        if (r < 0)
            return -1;
        if ((status & 0xff) == 0x7f) {
            *sig = (status >> 8) & 0xff;
            return 0;
        }
        if ((status & 0x7f) == 0)
            return -1; /* exited */
    }
    return -1;
}

static int get_regs(int pid, struct user_pt_regs *r)
{
    struct iovec_min iov;
    iov.iov_base = r;
    iov.iov_len = sizeof(*r);
    return (int)sc6(SYS_ptrace, PTRACE_GETREGSET, pid, NT_PRSTATUS, (long)&iov, 0, 0);
}

static int set_regs(int pid, struct user_pt_regs *r)
{
    struct iovec_min iov;
    iov.iov_base = r;
    iov.iov_len = sizeof(*r);
    return (int)sc6(SYS_ptrace, PTRACE_SETREGSET, pid, NT_PRSTATUS, (long)&iov, 0, 0);
}

static int mem_pread(int fd, void *buf, size_t len, u64 off)
{
    u8 *p = (u8 *)buf;
    size_t done = 0;
    while (done < len) {
        long n = sc6(SYS_pread64, fd, (long)(p + done), (long)(len - done), (long)(off + done), 0, 0);
        if (n <= 0)
            return -1;
        done += (size_t)n;
    }
    return 0;
}

static int mem_pwrite(int fd, const void *buf, size_t len, u64 off)
{
    const u8 *p = (const u8 *)buf;
    size_t done = 0;
    while (done < len) {
        long n = sc6(SYS_pwrite64, fd, (long)(p + done), (long)(len - done), (long)(off + done), 0, 0);
        if (n <= 0)
            return -1;
        done += (size_t)n;
    }
    return 0;
}

static const u8 SVC_GADGET[8] = {0x01, 0x00, 0x00, 0xd4, 0xc0, 0x03, 0x5f, 0xd6};

static u8 g_maps[512 * 1024];
static char g_libdl_path[256];
static char g_libc_path[256];
static u64 g_libdl_base;
static u64 g_libc_base;
static u64 g_svc_addr;
static int g_memfd;

static void build_proc_path(char *out, const char *pidstr, const char *suffix)
{
    int n = 0;
    const char *parts[3] = {"/proc/", pidstr, suffix};
    for (int i = 0; i < 3; i++) {
        const char *s = parts[i];
        while (*s && n < 250)
            out[n++] = *s++;
    }
    out[n] = 0;
}

static int scan_region(u64 start, u64 end)
{
    u8 buf[4096 + 8];
    u64 pos = start;
    int chunks = 0;
    while (pos < end && chunks < 1024) {
        size_t want = sizeof(buf) - 8;
        if (end - pos < want)
            want = (size_t)(end - pos);
        if (mem_pread(g_memfd, buf, want, pos) < 0)
            return 0;
        for (size_t i = 0; i + 8 <= want; i++) {
            int ok = 1;
            for (int k = 0; k < 8; k++) {
                if (buf[i + k] != SVC_GADGET[k]) {
                    ok = 0;
                    break;
                }
            }
            if (ok) {
                g_svc_addr = pos + i;
                return 1;
            }
        }
        if (want < 8)
            break;
        pos += want - 7;
        chunks++;
    }
    return 0;
}

static int process_map_line(char *line, int mode)
{
    const char *p = line;
    u64 start = parse_hex(&p);
    if (*p != '-')
        return 0;
    p++;
    u64 end = parse_hex(&p);
    skip_spaces(&p);
    char perms[5];
    for (int i = 0; i < 4; i++)
        perms[i] = *p ? *p++ : 0;
    perms[4] = 0;
    skip_spaces(&p);
    u64 off = parse_hex(&p);
    skip_spaces(&p);
    /* dev */
    while (*p && *p != ' ')
        p++;
    skip_spaces(&p);
    /* inode */
    while (*p && *p != ' ')
        p++;
    skip_spaces(&p);
    const char *path = p;
    if (mode == 0) {
        if (contains(path, "libdl.so") && !g_libdl_base) {
            copy_str(g_libdl_path, path, sizeof(g_libdl_path));
            g_libdl_base = start - off;
        }
        if (contains(path, "libc.so") && !g_libc_base) {
            copy_str(g_libc_path, path, sizeof(g_libc_path));
            g_libc_base = start - off;
        }
        if (!g_svc_addr && perms[0] == 'r' && perms[2] == 'x' && contains(path, "libc.so")) {
            if (scan_region(start, end))
                return 1;
        }
    } else if (mode == 1) {
        if (!g_svc_addr && perms[0] == 'r' && perms[2] == 'x') {
            if (scan_region(start, end))
                return 1;
        }
    }
    return 0;
}

/* ---- ELF dynsym lookup ---- */
struct elf64_ehdr {
    u8 e_ident[16];
    u16 e_type, e_machine;
    u32 e_version;
    u64 e_entry, e_phoff, e_shoff;
    u32 e_flags;
    u16 e_ehsize, e_phentsize, e_phnum, e_shentsize, e_shnum, e_shstrndx;
};

struct elf64_shdr {
    u32 sh_name, sh_type;
    u64 sh_flags, sh_addr, sh_offset, sh_size;
    u32 sh_link, sh_info;
    u64 sh_addralign, sh_entsize;
};

struct elf64_sym {
    u32 st_name;
    u8 st_info, st_other;
    u16 st_shndx;
    u64 st_value, st_size;
};

static u8 g_elfbuf[8 * 1024 * 1024];

static int str_eq(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

static u64 find_symbol_in_file(const char *path, const char *name)
{
    int fd = (int)sc6(SYS_openat, AT_FDCWD, (long)path, O_RDONLY, 0, 0, 0);
    if (fd < 0)
        return 0;
    size_t total = 0;
    while (total < sizeof(g_elfbuf)) {
        long r = sc6(SYS_read, fd, (long)(g_elfbuf + total), (long)(sizeof(g_elfbuf) - total), 0, 0, 0);
        if (r <= 0)
            break;
        total += (size_t)r;
    }
    sc6(SYS_close, fd, 0, 0, 0, 0, 0);
    if (total < sizeof(struct elf64_ehdr))
        return 0;
    if (g_elfbuf[0] != 0x7f || g_elfbuf[1] != 'E' || g_elfbuf[2] != 'L' || g_elfbuf[3] != 'F')
        return 0;
    struct elf64_ehdr *eh = (struct elf64_ehdr *)g_elfbuf;
    if (eh->e_shoff == 0 || eh->e_shnum == 0 || eh->e_shoff + (u64)eh->e_shnum * eh->e_shentsize > total)
        return 0;
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < eh->e_shnum; i++) {
            struct elf64_shdr *sh = (struct elf64_shdr *)(g_elfbuf + eh->e_shoff + (u64)i * eh->e_shentsize);
            if (sh->sh_type != 11 && sh->sh_type != 2)
                continue;
            if (sh->sh_link >= eh->e_shnum)
                continue;
            struct elf64_shdr *strsh = (struct elf64_shdr *)(g_elfbuf + eh->e_shoff + (u64)sh->sh_link * eh->e_shentsize);
            if (sh->sh_offset + sh->sh_size > total || strsh->sh_offset + strsh->sh_size > total)
                continue;
            u64 count = sh->sh_size / 24;
            if (sh->sh_entsize)
                count = sh->sh_size / sh->sh_entsize;
            struct elf64_sym *syms = (struct elf64_sym *)(g_elfbuf + sh->sh_offset);
            const char *strs = (const char *)(g_elfbuf + strsh->sh_offset);
            for (u64 k = 0; k < count; k++) {
                u32 noff = syms[k].st_name;
                if (noff >= strsh->sh_size)
                    continue;
                if (str_eq(strs + noff, name))
                    return syms[k].st_value;
            }
        }
        if (pass == 0 && str_eq(name, "dlopen"))
            break;
    }
    return 0;
}

static u64 resolve_dlopen(void)
{
    if (g_libdl_base && g_libdl_path[0]) {
        u64 v = find_symbol_in_file(g_libdl_path, "dlopen");
        if (v)
            return g_libdl_base + v;
    }
    if (g_libc_base && g_libc_path[0]) {
        const char *names[4] = {"__loader_dlopen", "dlopen", "__libc_dlopen_mode", "__dl___loader_dlopen"};
        for (int i = 0; i < 4; i++) {
            u64 v = find_symbol_in_file(g_libc_path, names[i]);
            if (v)
                return g_libc_base + v;
        }
    }
    return 0;
}

/* ---- remote call ---- */
static u64 remote_call(int pid, u64 svc_addr, u64 sentinel, u64 target, u64 sysno,
                       u64 a0, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5,
                       int want_sig, int *ok)
{
    struct user_pt_regs saved, r;
    if (get_regs(pid, &saved) < 0) {
        *ok = 0;
        return 0;
    }
    r = saved;
    r.pc = target;
    r.regs[8] = sysno;
    r.regs[0] = a0;
    r.regs[1] = a1;
    r.regs[2] = a2;
    r.regs[3] = a3;
    r.regs[4] = a4;
    r.regs[5] = a5;
    r.regs[30] = sentinel;
    if (set_regs(pid, &r) < 0) {
        *ok = 0;
        return 0;
    }
    sc6(SYS_ptrace, PTRACE_CONT, pid, 0, 0, 0, 0);
    int sig = 0;
    if (wait_stop(pid, &sig) < 0) {
        set_regs(pid, &saved);
        *ok = 0;
        return 0;
    }
    get_regs(pid, &r);
    u64 ret = r.regs[0];
    set_regs(pid, &saved);
    *ok = (sig == want_sig);
    if (!*ok) {
        put_str2("[-] unexpected stop signal ");
        put_int(sig);
        put_str2("\n");
    }
    return ret;
}

__attribute__((used)) static int dbmain(int argc, char **argv)
{
    if (argc < 3) {
        put_str2("usage: dbinject <pid> <path-to-lib.so>\n");
        return 2;
    }
    int pid = (int)parse_long(argv[1]);
    if (pid <= 0) {
        put_str2("[-] bad pid\n");
        return 2;
    }
    char libpath[256];
    copy_str(libpath, argv[2], sizeof(libpath));

    char mempath[64];
    build_proc_path(mempath, argv[1], "/mem");
    g_memfd = (int)sc6(SYS_openat, AT_FDCWD, (long)mempath, O_RDWR, 0, 0, 0);
    if (g_memfd < 0) {
        put_str2("[-] cannot open /proc/pid/mem (need root)\n");
        return 1;
    }

    /* read maps */
    char mapspath[64];
    build_proc_path(mapspath, argv[1], "/maps");
    int mfd = (int)sc6(SYS_openat, AT_FDCWD, (long)mapspath, O_RDONLY, 0, 0, 0);
    if (mfd < 0) {
        put_str2("[-] cannot open /proc/pid/maps\n");
        return 1;
    }
    size_t mlen = 0;
    while (mlen < sizeof(g_maps) - 1) {
        long r = sc6(SYS_read, mfd, (long)(g_maps + mlen), (long)(sizeof(g_maps) - 1 - mlen), 0, 0, 0);
        if (r <= 0)
            break;
        mlen += (size_t)r;
    }
    sc6(SYS_close, mfd, 0, 0, 0, 0, 0);
    g_maps[mlen] = 0;

    /* attach */
    if (sc6(SYS_ptrace, PTRACE_ATTACH, pid, 0, 0, 0, 0) < 0) {
        put_str2("[-] ptrace attach failed\n");
        return 1;
    }
    int sig = 0;
    if (wait_stop(pid, &sig) < 0) {
        put_str2("[-] wait after attach failed\n");
        return 1;
    }

    /* parse maps: discover libdl/libc bases + first scan libc exec for svc gadget */
    char *line = (char *)g_maps;
    for (;;) {
        char *nl = line;
        while (*nl && *nl != '\n')
            nl++;
        char savedc = *nl;
        *nl = 0;
        process_map_line(line, 0);
        if (!savedc)
            break;
        line = nl + 1;
    }
    if (!g_svc_addr) {
        line = (char *)g_maps;
        for (;;) {
            char *nl = line;
            while (*nl && *nl != '\n')
                nl++;
            char savedc = *nl;
            *nl = 0;
            process_map_line(line, 1);
            if (!savedc)
                break;
            line = nl + 1;
            if (g_svc_addr)
                break;
        }
    }
    if (!g_svc_addr) {
        put_str2("[-] syscall gadget not found\n");
        sc6(SYS_ptrace, PTRACE_DETACH, pid, 0, 0, 0, 0);
        return 1;
    }
    u64 dlopen_addr = resolve_dlopen();
    if (!dlopen_addr) {
        put_str2("[-] dlopen symbol not found in libdl/libc\n");
        sc6(SYS_ptrace, PTRACE_DETACH, pid, 0, 0, 0, 0);
        return 1;
    }

    /* remote mmap(0, 0x3000, RWX, MAP_PRIVATE|MAP_ANON, -1, 0) */
    int ok = 0;
    u64 page = remote_call(pid, g_svc_addr, 0, g_svc_addr, SYS_mmap,
                           0, 0x3000, 7, 0x22, (u64)-1, 0, SIGSEGV, &ok);
    if (!ok || (s64)page <= 0 || page > 0x0000fffffffff000ULL) {
        put_str2("[-] remote mmap failed: ");
        put_hex(page);
        put_str2("\n");
        sc6(SYS_ptrace, PTRACE_DETACH, pid, 0, 0, 0, 0);
        return 1;
    }

    size_t plen = slen(libpath) + 1;
    if (mem_pwrite(g_memfd, libpath, plen, page) < 0) {
        put_str2("[-] writing remote path failed\n");
        sc6(SYS_ptrace, PTRACE_DETACH, pid, 0, 0, 0, 0);
        return 1;
    }

    u64 sentinel = page + 0x800;
    u32 brk = 0xd4200000; /* brk #0 */
    if (mem_pwrite(g_memfd, &brk, 4, sentinel) < 0) {
        put_str2("[-] writing sentinel failed\n");
        sc6(SYS_ptrace, PTRACE_DETACH, pid, 0, 0, 0, 0);
        return 1;
    }

    u64 handle = remote_call(pid, g_svc_addr, sentinel, dlopen_addr, 0,
                             page, 2 /* RTLD_NOW */, 0, 0, 0, 0, SIGTRAP, &ok);
    sc6(SYS_ptrace, PTRACE_DETACH, pid, 0, 0, 0, 0);
    if (!ok || handle == 0) {
        put_str2("[-] dlopen failed (handle ");
        put_hex(handle);
        put_str2(")\n");
        return 1;
    }
    put_str("[+] injected: ");
    put_str(libpath);
    put_str(" into pid ");
    put_int(pid);
    put_str(" (handle ");
    put_hex(handle);
    put_str(")\n");
    return 0;
}

__attribute__((naked, noreturn)) void _start(void)
{
    __asm__ volatile(
        "mov x9, sp\n"
        "and x9, x9, #-16\n"
        "ldr x0, [x9]\n"
        "add x1, x9, #8\n"
        "bl dbmain\n"
        "mov x8, #94\n"
        "svc #0\n"
        "1: b 1b\n");
}
