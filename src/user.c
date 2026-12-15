#include "user.h"
#include "sys.h"

static void u_delay(unsigned long count) {
    while (count--) {
        asm volatile("nop");
    }
}

static int u_strcmp(const char *a, const char *b) {
    while (*a && (*a == *b)) {
        a++;
        b++;
    }
    return (unsigned char)*a - (unsigned char)*b;
}

static int u_strlen(const char *s) {
    int n = 0;
    while (s[n]) n++;
    return n;
}

static int u_strncmp(const char *a, const char *b, int n) {
    while (n > 0 && *a && (*a == *b)) {
        a++;
        b++;
        n--;
    }
    if (n == 0) return 0;
    return (unsigned char)*a - (unsigned char)*b;
}

static void u_putc(char c) {
    char buf[2];
    buf[0] = c;
    buf[1] = '\0';
    call_sys_write(buf);
}

static void read_line(char *buf, int max_len) {
    int idx = 0;
    while (1) {
        char c = call_sys_getc();

        // Enter (GTKTerm thuong gui '\r')
        if (c == '\r' || c == '\n') {
            buf[idx] = '\0';
            call_sys_write("\n");
            return;
        }

        // Backspace (0x08) hoac DEL (0x7F)
        if (c == '\b' || c == 127) {
            if (idx > 0) {
                idx--;
                call_sys_write("\b \b");
            }
            continue;
        }

        // Chi nhan ky tu in duoc
        if (c >= 32 && c < 127 && idx < max_len - 1) {
            buf[idx++] = c;
            u_putc(c);
        }
    }
}

static void run_fork_demo(void) {
    int pid = call_sys_fork();
    if (pid < 0) {
        call_sys_write("fork failed!\n");
        return;
    }
    if (pid == 0) {
        for (int i = 0; i < 5; i++) {
            call_sys_write("[Child] running in background...\n");
            u_delay(2000000);
        }
        call_sys_write("[Child] done & exiting.\n");
        call_sys_exit();
    }
    call_sys_write("[Shell] spawned child process. Type 'ps' to see it!\n");
}

static void exec_command(char *cmd) {
    if (cmd[0] == '\0') {
        return;
    }

    if (u_strcmp(cmd, "help") == 0) {
        call_sys_write("Available commands:\n");
        call_sys_write("  help              - Show this help message\n");
        call_sys_write("  clear             - Clear terminal screen\n");
        call_sys_write("  echo <text>       - Print text to console\n");
        call_sys_write("  ps                - List active processes\n");
        call_sys_write("  mem               - Show physical RAM page usage\n");
        call_sys_write("  fork              - Spawn a short-lived child process\n");
        call_sys_write("  fault             - Test MMU protection (crash child process)\n");
        call_sys_write("  ls                - List files in RamFS\n");
        call_sys_write("  touch <file>      - Create an empty file\n");
        call_sys_write("  write <file> <tx> - Write text to file\n");
        call_sys_write("  cat <file>        - Print file contents\n");
        call_sys_write("  rm <file>         - Delete file and free RAM page\n");

    } else if (u_strcmp(cmd, "clear") == 0) {
        call_sys_write("\033[2J\033[H");
    } else if (u_strncmp(cmd, "echo ", 5) == 0) {
        call_sys_write(cmd + 5);
        call_sys_write("\n");
    } else if (u_strcmp(cmd, "echo") == 0) {
        call_sys_write("\n");
    } else if (u_strcmp(cmd, "ps") == 0) {
        call_sys_ps();
    } else if (u_strcmp(cmd, "mem") == 0) {
        call_sys_mem();
    } else if (u_strcmp(cmd, "fork") == 0) {
        run_fork_demo();
    } else if (u_strcmp(cmd, "fault") == 0) {
        // Fork ra tien trinh con roi co tinh ghi vao Kernel de Shell khong bi chet
        int pid = call_sys_fork();
        if (pid == 0) {
            call_sys_write("[Child] Trying illegal write to Kernel VA...\n");
            volatile unsigned long *k = (volatile unsigned long *)0xffff000000080000;
            *k = 0xDEADBEEF;
            call_sys_exit();
        }

    } else if (u_strcmp(cmd, "ls") == 0) {
        call_sys_fs_ls();
    } else if (u_strncmp(cmd, "touch ", 6) == 0) {
        int res = call_sys_fs_create(cmd + 6);
        if (res == 0) {
            call_sys_write("File created.\n");
        } else if (res == -2) {
            call_sys_write("Error: file already exists.\n");
        } else {
            call_sys_write("Error: cannot create file.\n");
        }
    } else if (u_strncmp(cmd, "cat ", 4) == 0) {
        char buf[512];
        int n = call_sys_fs_read(cmd + 4, buf, sizeof(buf));
        if (n < 0) {
            call_sys_write("Error: file not found.\n");
        } else {
            call_sys_write(buf);
            if (n > 0 && buf[n - 1] != '\n') {
                call_sys_write("\n");
            }
        }
    } else if (u_strncmp(cmd, "write ", 6) == 0) {
        char *args = cmd + 6;
        char *space = args;
        while (*space && *space != ' ') space++;
        if (*space == '\0' || *(space + 1) == '\0') {
            call_sys_write("Usage: write <filename> <text>\n");
        } else {
            *space = '\0';
            char *fname = args;
            char *text = space + 1;
            int n = call_sys_fs_write(fname, text, u_strlen(text));
            if (n < 0) {
                call_sys_write("Error: write failed.\n");
            } else {
                call_sys_write("Written successfully.\n");
            }
        }
    } else if (u_strncmp(cmd, "rm ", 3) == 0) {
        if (call_sys_fs_delete(cmd + 3) == 0) {
            call_sys_write("File deleted.\n");
        } else {
            call_sys_write("Error: file not found.\n");
        }


    } else {
        call_sys_write("Unknown command: ");
        call_sys_write(cmd);
        call_sys_write("\nType 'help' for available commands.\n");
    }
}

void user_process(void) {
    char cmd[128];

    call_sys_write("\n========================================\n");
    call_sys_write("   RPi4 Bare-Metal OS - Mini Shell EL0  \n");
    call_sys_write("   Type 'help' to list commands         \n");
    call_sys_write("========================================\n");

    while (1) {
        call_sys_write("rpi4> ");
        read_line(cmd, sizeof(cmd));
        exec_command(cmd);
    }
}