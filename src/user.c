#include "user.h"
#include "sys.h"
#include "shell_parse.h"



#define CLR_RESET   "\033[0m"
#define CLR_BOLD    "\033[1m"
#define CLR_DIM     "\033[2m"
#define CLR_RED     "\033[1;31m"
#define CLR_GREEN   "\033[1;32m"
#define CLR_YELLOW  "\033[1;33m"
#define CLR_BLUE    "\033[1;34m"
#define CLR_MAGENTA "\033[1;35m"
#define CLR_CYAN    "\033[1;36m"

// static void u_delay(unsigned long count) {
//     while (count--) {
//         asm volatile("nop");
//     }
// }

static int u_strcmp(const char *a, const char *b) {
    while (*a && (*a == *b)) {
        a++;
        b++;
    }
    return (unsigned char)*a - (unsigned char)*b;
}

// static int u_strlen(const char *s) {
//     int n = 0;
//     while (s[n]) n++;
//     return n;
// }

// static int u_strncmp(const char *a, const char *b, int n) {
//     while (n > 0 && *a && (*a == *b)) {
//         a++;
//         b++;
//         n--;
//     }
//     if (n == 0) return 0;
//     return (unsigned char)*a - (unsigned char)*b;
// }

static void u_putc(char c) {
    char buf[2];
    buf[0] = c;
    buf[1] = '\0';
    call_sys_write(buf);
}


static void u_print_ulong(unsigned long n) {
    char buf[24];
    int i = 0;
    if (n == 0) {
        u_putc('0');
        return;
    }
    while (n > 0) {
        buf[i++] = '0' + (n % 10);
        n /= 10;
    }
    while (i > 0) {
        u_putc(buf[--i]);
    }
}


static int read_line(char *buf, int max_len) {
    int idx = 0, overflow = 0;
    while (1) {
        char c = call_sys_getc();

        // Enter (GTKTerm thuong gui '\r')
        if (c == '\r' || c == '\n') {
            buf[idx] = '\0';
            call_sys_write("\n");
            return overflow ? -1 : 0;
        }
        if (overflow) continue;

        // Backspace (0x08) hoac DEL (0x7F)
        if (c == '\b' || c == 127) {
            if (idx > 0) {
                idx--;
                call_sys_write("\b \b");
            }
            continue;
        }

        // Chi nhan ky tu in duoc
        if (c >= 32 && c < 127 && idx == max_len - 1) { overflow = 1; continue; }
        if (c >= 32 && c < 127 && idx < max_len - 1) {
            buf[idx++] = c;
            u_putc(c);
        }
    }
}

static void run_fork_demo(void) {
    int pid = call_sys_fork();
    if (pid < 0) {
        call_sys_write(CLR_RED "[ERR] fork failed!\n" CLR_RESET);
        return;
    }
    if (pid == 0) {
        for (int i = 1; i <= 10; i++) {
            call_sys_write("[Child] running step ");
            u_print_ulong(i);
            call_sys_write("/10...\n");
            call_sys_sleep(2000);
        }
        call_sys_write("[Child] done & exiting.\n");
        call_sys_exit();
    }
    call_sys_write("[Shell] spawned child process. Type 'ps' to see it!\n");
}



static void exec_command(char *cmd) {
    char *argv[16];
    int argc = u_parse_args(cmd, argv, 16);
    if (argc < 0) { call_sys_write("Error: too many arguments.\n"); return; }
    unsigned long argument = 0;
    int is_pid = argc && (!u_strcmp(argv[0], "kill") || !u_strcmp(argv[0], "stop") || !u_strcmp(argv[0], "cont"));
    int is_sleep = argc && !u_strcmp(argv[0], "sleep");
    if ((is_pid || is_sleep) && (argc != 2 || u_parse_unsigned(argv[1], is_pid ? 63UL : 0x7fffffffUL, &argument))) {
        call_sys_write("Error: expected one valid nonnegative number within range.\n"); return;
    }
    if (argc == 0) {
        return;
    }

    if (u_strcmp(argv[0], "help") == 0) {
    call_sys_write(CLR_YELLOW "\n[System & Utilities]\n" CLR_RESET);
    call_sys_write("  " CLR_CYAN "help              " CLR_RESET "- Show this help message\n");
    call_sys_write("  " CLR_CYAN "clear             " CLR_RESET "- Clear terminal screen\n");
    call_sys_write("  " CLR_CYAN "echo <text>       " CLR_RESET "- Print text to console\n");
    call_sys_write("  " CLR_CYAN "uptime            " CLR_RESET "- Show system uptime\n");
    call_sys_write("  " CLR_CYAN "dmatest           " CLR_RESET "- Benchmark Hardware DMA vs CPU copy\n");

    call_sys_write(CLR_YELLOW "\n[Process & Memory]\n" CLR_RESET);
    call_sys_write("  " CLR_CYAN "ps                " CLR_RESET "- List active processes\n");
    call_sys_write("  " CLR_CYAN "mem               " CLR_RESET "- Show physical RAM page usage\n");
    call_sys_write("  " CLR_CYAN "fork              " CLR_RESET "- Spawn a background child process\n");
    call_sys_write("  " CLR_CYAN "kill <pid>        " CLR_RESET "- Terminate a process by PID\n");
    call_sys_write("  " CLR_CYAN "fault             " CLR_RESET "- Test MMU protection (crash child)\n");
    call_sys_write("  " CLR_CYAN "sleep <ms>        " CLR_RESET "- Sleep current process for <ms>\n");
    call_sys_write("  " CLR_CYAN "stop <pid>        " CLR_RESET "- Pause a process (TASK_STOPPED)\n");
    call_sys_write("  " CLR_CYAN "cont <pid>        " CLR_RESET "- Resume a stopped process\n");

    call_sys_write(CLR_YELLOW "\n[RamFS File System]\n" CLR_RESET);
    call_sys_write("  " CLR_CYAN "ls                " CLR_RESET "- List files in RamFS\n");
    call_sys_write("  " CLR_CYAN "touch <file>      " CLR_RESET "- Create an empty file\n");
    call_sys_write("  " CLR_CYAN "write <file> <tx> " CLR_RESET "- Write text to file\n");
    call_sys_write("  " CLR_CYAN "cat <file>        " CLR_RESET "- Print file contents\n");
    call_sys_write("  " CLR_CYAN "rm <file>         " CLR_RESET "- Delete file and free RAM page\n\n");

    call_sys_write(CLR_YELLOW "\n[Synchronization]\n" CLR_RESET);
    call_sys_write("  \033[1;36msync\033[0m          - Demo Race Condition vs Blocking Mutex\n");
    call_sys_write("  \033[1;36mprodcons\033[0m      - Demo Producer-Consumer (3 Semaphores)\n");
    

    } else if (u_strcmp(argv[0], "clear") == 0) {
        call_sys_write("\033[2J\033[H");

    } else if (u_strcmp(argv[0], "echo") == 0) {
        for (int i = 1; i < argc; i++) {
            call_sys_write(argv[i]);
            if (i < argc - 1) u_putc(' ');
        }
        call_sys_write("\n");

    } else if (u_strcmp(argv[0], "uptime") == 0) {
         unsigned long ms = call_sys_uptime();
        call_sys_write("Uptime: ");
        u_print_ulong(ms / 1000);
        call_sys_write("s (");        
        u_print_ulong(ms);
        call_sys_write(" ms)\n");

    } else if (u_strcmp(argv[0], "ps") == 0) {
        call_sys_ps();

    } else if (u_strcmp(argv[0], "mem") == 0) {
        call_sys_mem();

    } else if (u_strcmp(argv[0], "fork") == 0) {
        run_fork_demo();

    } else if (u_strcmp(argv[0], "kill") == 0) {
        if (argc < 2) {
            call_sys_write("Usage: kill <pid>\n");
        } else {
            int pid = (int)argument;
            if (call_sys_kill(pid) == 0) {
                call_sys_write("Process terminated.\n");
            } else {
                call_sys_write("Error: invalid PID or protected process.\n");
            }
        }

    } else if (u_strcmp(argv[0], "fault") == 0) {
        int pid = call_sys_fork();
        if (pid == 0) {
            call_sys_write("[Child] Trying illegal write to Kernel VA...\n");
            volatile unsigned long *k = (volatile unsigned long *)0xffff000000080000;
            *k = 0xDEADBEEF;
            call_sys_exit();
        }

    } else if (u_strcmp(argv[0], "ls") == 0) {
        call_sys_fs_ls();

    } else if (u_strcmp(argv[0], "touch") == 0) {
        if (argc < 2) {
            call_sys_write("Usage: touch <file>\n");
        } else {
            int res = call_sys_fs_create(argv[1]);
            if (res == 0) call_sys_write("File created.\n");
            else if (res == -2) call_sys_write("Error: file already exists.\n");
            else call_sys_write("Error: cannot create file.\n");
        }

    } else if (u_strcmp(argv[0], "cat") == 0) {
        if (argc < 2) {
            call_sys_write("Usage: cat <file>\n");
        } else {
            char buf[512];
            unsigned long offset = 0;
            char last = 0;
            for (;;) {
                int n = call_sys_fs_read_at(argv[1], buf, sizeof(buf), offset);
                if (n < 0) { call_sys_write("Error: read failed.\n"); break; }
                if (!n) {
                    if (offset && last != '\n') call_sys_write("\n");
                    break;
                }
                call_sys_write(buf);
                last = buf[n - 1];
                offset += (unsigned long)n;
            }
        }

    } else if (u_strcmp(argv[0], "write") == 0) {
        if (argc < 3) {
            call_sys_write("Usage: write <file> <text>\n");
        } else {
            char text[256];
            int pos = 0;
            for (int i = 2; i < argc && pos < 254; i++) {
                const char *s = argv[i];
                while (*s && pos < 254) text[pos++] = *s++;
                if (i < argc - 1 && pos < 254) text[pos++] = ' ';
            }
            if (pos >= 254) { call_sys_write("Error: write text too long.\n"); return; }
            text[pos] = '\0';
            if (call_sys_fs_write(argv[1], text, pos) < 0) {
                call_sys_write("Error: write failed.\n");
            } else {
                call_sys_write("Written successfully.\n");
            }
        }

    } else if (u_strcmp(argv[0], "rm") == 0) {
        if (argc < 2) {
            call_sys_write("Usage: rm <file>\n");
        } else if (call_sys_fs_delete(argv[1]) == 0) {
            call_sys_write("File deleted.\n");
        } else {
            call_sys_write("Error: file not found.\n");
        }
    } else if (u_strcmp(argv[0], "sleep") == 0) {
        if (argc < 2) {
            call_sys_write(CLR_YELLOW "Usage: sleep <ms>\n" CLR_RESET);
        } else {
            unsigned long ms = argument;
            if (ms > 0) call_sys_sleep((unsigned long)ms);
        }

    } else if (u_strcmp(argv[0], "stop") == 0) {
        if (argc < 2) {
            call_sys_write(CLR_YELLOW "Usage: stop <pid>\n" CLR_RESET);
        } else if (call_sys_stop((int)argument) == 0) {
            call_sys_write(CLR_GREEN "[OK] Process stopped.\n" CLR_RESET);
        } else {
            call_sys_write(CLR_RED "[ERR] Cannot stop PID.\n" CLR_RESET);
        }

    } else if (u_strcmp(argv[0], "cont") == 0) {
        if (argc < 2) {
            call_sys_write(CLR_YELLOW "Usage: cont <pid>\n" CLR_RESET);
        } else if (call_sys_cont((int)argument) == 0) {
            call_sys_write(CLR_GREEN "[OK] Process resumed.\n" CLR_RESET);
        } else {
            call_sys_write(CLR_RED "[ERR] Process is not stopped.\n" CLR_RESET);
        }
#ifdef RPIOS_TEST
    } else if (u_strcmp(argv[0], "mkbig") == 0) {
        extern void user_make_big_file(void); user_make_big_file();
    } else if (u_strcmp(argv[0], "regression") == 0) {
        call_sys_regression(1);
    } else if (u_strcmp(argv[0], "dmatimeout") == 0) {
        call_sys_dma_test_mode(1);
    } else if (u_strcmp(argv[0], "dmacorrupt") == 0) {
        call_sys_dma_test_mode(4);
    } else if (u_strcmp(argv[0], "dmaerror") == 0) {
        call_sys_dma_test_mode(2);
    } else if (u_strcmp(argv[0], "dmaoffline") == 0) {
        call_sys_dma_test_mode(8);
    } else if (u_strcmp(argv[0], "selftest") == 0) {
        extern void user_run_tests(void); user_run_tests();
    } else if (u_strcmp(argv[0], "faulttest") == 0) {
        extern void user_fault_tests(void); user_fault_tests();
    } else if (u_strcmp(argv[0], "stress") == 0) {
        extern void user_stress_tests(void); user_stress_tests();
#endif
    } else if (u_strcmp(argv[0], "dmatest") == 0) {
        call_sys_dma_test();
    } else if (u_strcmp(argv[0], "sync") == 0) {
        call_sys_sync_test();
    } else if (u_strcmp(argv[0], "prodcons") == 0) {
        call_sys_prodcons_test();
    } else {
        call_sys_write("Unknown command: ");
        call_sys_write(argv[0]);
        call_sys_write("\nType 'help' for available commands.\n");
    }
}


static void print_banner(void) {
    call_sys_write("\033[2J\033[H"); // Tự xóa log boot cũ cho sạch màn hình
    call_sys_write(CLR_CYAN);
    call_sys_write("  ____  ____  _ _  _      ___  ____  \n");
    call_sys_write(" |  _ \\|  _ \\(_) || |    / _ \\/ ___| \n");
    call_sys_write(" | |_) | |_) | | || |_  | | | \\___ \\ \n");
    call_sys_write(" |  _ <|  __/| |__   _| | |_| |___) |\n");
    call_sys_write(" |_| \\_\\_|   |_|  |_|    \\___/|____/ \n");
    call_sys_write(CLR_RESET);
    call_sys_write(CLR_DIM " --------------------------------------------\n" CLR_RESET);
    call_sys_write("  Arch   : " CLR_GREEN "AArch64 (BCM2711)" CLR_RESET " | Mode: " CLR_YELLOW "EL0 User\n" CLR_RESET);
    call_sys_write("  Memory : " CLR_GREEN "MMU 4KB Paging" CLR_RESET "    | FS  : " CLR_YELLOW "RamFS\n" CLR_RESET);
    call_sys_write(CLR_DIM " --------------------------------------------\n" CLR_RESET);
    call_sys_write("  Type " CLR_CYAN "'help'" CLR_RESET " to list available commands.\n\n");
}



void user_process(void) {
    char cmd[128];

    print_banner();
#ifdef RPIOS_TEST
    extern void user_run_tests(void);
    user_run_tests();
#endif

    while (1) {
        call_sys_write(CLR_GREEN "root@rpi4" CLR_RESET ":" CLR_BLUE "~" CLR_RESET "$ ");
        if (read_line(cmd, sizeof(cmd))) {
            call_sys_write("Error: input too long; command discarded.\n");
            continue;
        }
        exec_command(cmd);
    }
}