/*
 * DBroot Mod Menu - root-side controller input helper (ARM64, freestanding static PIE).
 *
 * Reads /dev/input/event* and writes a 16-byte state struct to the target game's
 * private files directory so the injected libdbmenu.so can read it:
 *   int x; int y; int a; int b;   (x/y are -1000..1000, a/b are 0/1)
 *
 * Usage: dbinput <output-path>
 */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef long s64;
typedef long ssize_t;
typedef unsigned long size_t;

#define SYS_openat 56
#define SYS_close 57
#define SYS_lseek 62
#define SYS_read 63
#define SYS_write 64
#define SYS_nanosleep 101
#define SYS_exit_group 94

#define AT_FDCWD -100
#define O_RDONLY 0
#define O_WRONLY 1
#define O_CREAT 0100
#define O_TRUNC 01000
#define O_NONBLOCK 010000
#define SEEK_SET 0

#define EV_KEY 1
#define EV_ABS 3
#define ABS_X 0
#define ABS_Y 1
#define ABS_RX 3
#define ABS_RY 4
#define ABS_HAT0X 16
#define ABS_HAT0Y 17
#define BTN_TRIGGER 0x120
#define BTN_SOUTH 0x130
#define BTN_EAST 0x131
#define BTN_A 0x130
#define BTN_B 0x131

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
    sc6(SYS_write, 2, (long)s, (long)n, 0, 0, 0);
}

struct input_event {
    s64 tv_sec;
    s64 tv_usec;
    u16 type;
    u16 code;
    int value;
};

struct input_state {
    int x;
    int y;
    int a;
    int b;
};

static int norm_axis(int v)
{
    long r;
    if (v >= -255 && v <= 255)
        r = (long)v * 1000 / 255;
    else
        r = (long)v * 1000 / 32767;
    if (r > 1000)
        r = 1000;
    if (r < -1000)
        r = -1000;
    return (int)r;
}

static const char *g_out_path = "/data/local/tmp/dbroot_modmenu_input";

static int open_out(void)
{
    return (int)sc6(SYS_openat, AT_FDCWD, (long)g_out_path, O_WRONLY | O_CREAT | O_TRUNC, 0666, 0, 0);
}

static void write_state(int fd, struct input_state *st)
{
    if (fd < 0)
        return;
    sc6(SYS_lseek, fd, 0, SEEK_SET, 0, 0, 0);
    sc6(SYS_write, fd, (long)st, sizeof(*st), 0, 0, 0);
}

__attribute__((used)) static int dbmain(int argc, char **argv)
{
    if (argc > 1 && argv[1] && argv[1][0])
        g_out_path = argv[1];

    int fds[48];
    int nfds = 0;
    char path[64] = "/dev/input/event";
    for (int i = 0; i < 32; i++) {
        int p = 16;
        char num[4];
        int nl = 0;
        int v = i;
        if (v == 0) {
            num[nl++] = '0';
        } else {
            while (v > 0 && nl < 4) {
                num[nl++] = (char)('0' + v % 10);
                v /= 10;
            }
        }
        for (int k = nl - 1; k >= 0; k--)
            path[p++] = num[k];
        path[p] = 0;
        int fd = (int)sc6(SYS_openat, AT_FDCWD, (long)path, O_RDONLY | O_NONBLOCK, 0, 0, 0);
        if (fd >= 0)
            fds[nfds++] = fd;
    }
    if (nfds == 0) {
        put_str("dbinput: no /dev/input/event* devices\n");
        return 1;
    }

    struct input_state st;
    st.x = st.y = st.a = st.b = 0;
    int out = open_out();
    write_state(out, &st);

    struct input_event evs[64];
    long sleep_ns = 16000000L;
    int ticks = 0;
    for (;;) {
        for (int i = 0; i < nfds; i++) {
            for (int batch = 0; batch < 4; batch++) {
                long n = sc6(SYS_read, fds[i], (long)evs, sizeof(evs), 0, 0, 0);
                if (n <= 0)
                    break;
                int cnt = (int)(n / (long)sizeof(struct input_event));
                for (int e = 0; e < cnt; e++) {
                    struct input_event *ev = &evs[e];
                    if (ev->type == EV_KEY) {
                        if (ev->code == BTN_SOUTH || ev->code == BTN_A || ev->code == BTN_TRIGGER)
                            st.a = ev->value ? 1 : 0;
                        else if (ev->code == BTN_EAST || ev->code == BTN_B)
                            st.b = ev->value ? 1 : 0;
                    } else if (ev->type == EV_ABS) {
                        if (ev->code == ABS_X || ev->code == ABS_RX || ev->code == ABS_HAT0X)
                            st.x = norm_axis(ev->value);
                        else if (ev->code == ABS_Y || ev->code == ABS_RY || ev->code == ABS_HAT0Y)
                            st.y = norm_axis(ev->value);
                    }
                }
                if (n < (long)sizeof(evs))
                    break;
            }
        }
        if (out < 0 && (ticks % 30) == 0)
            out = open_out();
        write_state(out, &st);
        ticks++;
        long ts[2];
        ts[0] = 0;
        ts[1] = sleep_ns;
        sc6(SYS_nanosleep, (long)ts, 0, 0, 0, 0, 0);
    }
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
        "mov x0, #0\n"
        "mov x8, #94\n"
        "svc #0\n"
        "1: b 1b\n");
}
