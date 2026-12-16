#ifdef RPIOS_TEST
#include "sys.h"
#include "shell_parse.h"

static char payload[4096];
static char boundary[8192] __attribute__((aligned(4096)));
static const char readonly_text[] = "readonly";
static void report(int ok, const char *name) {
    call_sys_write(ok ? "[SELFTEST] PASS " : "[SELFTEST] FAIL ");
    call_sys_write((char *)name);
    call_sys_write("\n");
}
static long invalid_syscall(void) {
    register unsigned long nr __asm__("x8") = 999;
    register long result __asm__("x0") = 0;
    __asm__ volatile("svc #0" : "+r"(result) : "r"(nr) : "memory", "cc");
    return result;
}
static int matches(const char *a, const char *b, int n) {
    for (int i = 0; i < n; i++) if (a[i] != b[i]) return 0;
    return 1;
}
void user_run_tests(void) {
    char buf[512];
    report(invalid_syscall() == -38, "invalid syscall returns ENOSYS");
    report(call_sys_write((char *)0xffff000000080000UL) == -14, "kernel pointer rejected");
    report(call_sys_write((char *)0x12345000) == -14, "unmapped pointer rejected");
    call_sys_write("Literal format: %x %x %s\n");
    for (int i = 0; i < 4096; i++) payload[i] = 'A' + i % 26;
    report(call_sys_write(payload) == -14, "unterminated string rejected");
    payload[4095] = 0;
    report(call_sys_fs_write("regression.txt", payload, 4095) == 4095, "4095-byte write");
    int ok = 1;
    unsigned long offset = 0;
    for (;;) {
        int n = call_sys_fs_read_at("regression.txt", buf, sizeof(buf), offset);
        if (n < 0 || (n && !matches(buf, payload + offset, n))) { ok = 0; break; }
        if (!n) break;
        offset += (unsigned long)n;
    }
    report(ok && offset == 4095, "chunk read covers entire file");
    report(call_sys_fs_write("regression.txt", payload, 4096) < 0, "oversize write rejected");
    report(call_sys_fs_read_at("regression.txt", buf, sizeof(buf), 3584) == 511 && matches(buf, payload+3584, 511), "failed write preserved data");
    report(call_sys_fs_read_at("regression.txt", (char *)readonly_text, 8, 0) == -14, "read-only destination rejected");
    report(call_sys_fs_read_at("regression.txt", boundary+4090, 16, 0) == 15 && matches(boundary+4090, payload, 15), "copy crosses mapped pages");
    report(call_sys_fs_create("abcdefghijklmnopqrstuvwxyz123456") < 0, "32-byte filename rejected");
    report(call_sys_fs_create("abcdefghijklmnopqrstuvwxyz12345") == 0, "31-byte filename accepted");
    call_sys_fs_delete("abcdefghijklmnopqrstuvwxyz12345");
    call_sys_fs_delete("regression.txt");
    unsigned long number = 0;
    report(u_parse_unsigned("2147483648", 2147483647UL, &number) < 0 &&
           u_parse_unsigned("12junk", ~0UL, &number) < 0 &&
           u_parse_unsigned("-1", ~0UL, &number) < 0, "numeric parser boundaries");
    register unsigned long sentinel __asm__("x19") = 0x123456789abcdef0UL;
    __asm__ volatile("" : "+r"(sentinel));
    call_sys_sleep(1);
    __asm__ volatile("" : "+r"(sentinel));
    report(sentinel == 0x123456789abcdef0UL, "register survives syscall/context switch");
    call_sys_write("[SELFTEST] EL0 suite complete; use faulttest and stress for lifecycle tests.\n");
}
void user_fault_tests(void) {
    for (int mode = 0; mode < 4; mode++) {
        int pid = call_sys_fork();
        if (pid < 0) { report(0, "fault child allocation"); return; }
        if (!pid) {
            call_sys_write("[FAULTTEST] child: expected termination\n");
            if (!mode) __asm__ volatile("brk #0");
            if (mode == 1) {
                unsigned long target = (unsigned long)readonly_text;
                __asm__ volatile("strb wzr, [%0]" :: "r"(target) : "memory");
            }
            if (mode == 2) {
                volatile unsigned int instruction = 0xd65f03c0; /* ret on RW+XN stack */
                ((void (*)(void))&instruction)();
            }
            if (mode == 3) {
                unsigned long sp;
                __asm__ volatile("mov %0, sp" : "=r"(sp));
                *(volatile unsigned long *)((sp & ~4095UL)-4096) = 1;
            }
            report(0, "forbidden access returned to child");
            call_sys_exit();
        }
        call_sys_sleep(500);
    }
    /* Parent publishes the child's actual PID through RamFS after fork.
     * The child can then test self-kill without a new getpid syscall. */
    if (call_sys_fs_write("selfkill.pid", "", 0) < 0) { report(0, "self-kill coordination file"); return; }
    int pid = call_sys_fork();
    if (pid < 0) { report(0, "self-kill child allocation"); call_sys_fs_delete("selfkill.pid"); return; }
    if (!pid) {
        char text[24];
        int n;
        do { n = call_sys_fs_read("selfkill.pid", text, sizeof(text)); if (n == 0) call_sys_sleep(1); } while (n == 0);
        unsigned long self;
        if (n < 0 || u_parse_unsigned(text, 63, &self)) { report(0, "self-kill PID read"); call_sys_exit(); }
        call_sys_kill((int)self);
        report(0, "self-kill returned to EL0");
        call_sys_exit();
    }
    char text[24];
    text[0] = '0' + pid / 10;
    text[1] = '0' + pid % 10;
    text[2] = 0;
    call_sys_fs_write("selfkill.pid", text, 2);
    call_sys_sleep(500);
    call_sys_fs_delete("selfkill.pid");
    call_sys_write("[FAULTTEST] parent survived four faults and self-kill\n");
}
void user_make_big_file(void) {
    for (int i = 0; i < 4095; i++) payload[i] = 'A' + i % 26;
    payload[4095] = 0;
    report(call_sys_fs_write("big.txt", payload, 4095) == 4095, "4095-byte big.txt created");
}
void user_stress_tests(void) {
    for (int i = 0; i < 1000; i++) {
        int pid = call_sys_fork();
        if (pid < 0) { report(0, "stress fork allocation"); return; }
        if (!pid) call_sys_exit();
        call_sys_sleep(1);
        if (i % 100 == 99) call_sys_write("[STRESS] 100 more fork/exit cycles\n");
    }
    call_sys_mem();
    call_sys_write("[STRESS] 1000 fork/exit cycles complete\n");
}
#endif
