# RPi4 OS — Hệ Điều Hành Bare-Metal AArch64 trên Raspberry Pi 4 (BCM2711)

**RPi4 OS** là một nhân hệ điều hành (Kernel) tự phát triển từ con số 0 (Bare-Metal, không sử dụng thư viện chuẩn C `-nostdlib` hay hệ điều hành nền), chạy trực tiếp trên kiến trúc **ARMv8-A 64-bit (AArch64)** của bo mạch phần cứng thật **Raspberry Pi 4 Model B (SoC BCM2711)**.

Dự án cài đặt đầy đủ các cơ chế cốt lõi của một hệ điều hành hiện đại: khởi động đa mức đặc quyền, quản lý bộ nhớ ảo phân trang, lập lịch đa nhiệm chiếm quyền, giao tiếp System Call, hệ thống tệp trên RAM, trình bao tương tác dòng lệnh, truyền dữ liệu DMA điều khiển bằng ngắt phần cứng và đồng bộ hóa tiến trình.

## 1. Kiến Trúc Tổng Quan Hệ Thống

### 1.1. Phân Tầng Đặc Quyền ARMv8 (Exception Levels)

Hệ điều hành tận dụng cơ chế phân mức bảo vệ phần cứng của ARMv8 để tách biệt hoàn toàn không gian nhân và không gian người dùng:

* **EL2 (Hypervisor Mode):** Mức khởi động mặc định khi GPU VideoCore bàn giao quyền điều khiển cho CPU ARM Cortex-A72. Mã khởi động (`boot.S`) cấu hình thanh ghi hệ thống và hạ mức đặc quyền xuống EL1.

* **EL1 (Kernel Space):** Toàn bộ lõi hệ điều hành hoạt động tại đây (quản lý bộ nhớ vật lý/ảo, bảng phân trang, bộ lập lịch, trình xử lý ngoại lệ/ngắt, trình điều khiển thiết bị và hệ thống tệp). Địa chỉ ảo vùng nhân được ánh xạ tại không gian cao (`VA_START = 0xffff000000000000`).

* **EL0 (User Space):** Môi trường thực thi của tiến trình người dùng (`Mini Shell` và các tiến trình con sinh ra từ `fork`). Tiến trình EL0 bị cách ly bộ nhớ thông qua thanh ghi `TTBR0_EL1`, không thể truy cập trực tiếp thanh ghi phần cứng hay vùng nhớ Kernel mà bắt buộc phải giao tiếp qua lệnh `svc #0` (System Call).

### 1.2. Bản Đồ Các Phân Hệ Lõi

```
+-------------------------------------------------------------------+
|                     USER SPACE (EL0 - TTBR0_EL1)                  |
|   [ Mini Shell ]   [ User Processes (fork) ]   [ CLI Commands ]   |
+---------------------------------+---------------------------------+
                                  |  SVC #0 (19 System Calls)
+---------------------------------v---------------------------------+
|                    KERNEL SPACE (EL1 - TTBR1_EL1)                 |
|                                                                   |
|  +-----------------------+  +----------------------------------+  |
|  |  Process & Scheduler  |  |      Memory Management (MM)      |  |
|  | - 5 Process States    |  | - Page Allocator (4KB Pages)     |  |
|  | - Preemptive RR (IRQ) |  | - 4-Level MMU Page Tables        |  |
|  | - fork / exit / sleep |  | - Copy-on-Access / Page Fault    |  |
|  +-----------------------+  +----------------------------------+  |
|                                                                   |
|  +-----------------------+  +----------------------------------+  |
|  |    Synchronization    |  |       Storage & I/O Drivers      |  |
|  | - Atomic Spinlock     |  | - RamFS (In-Memory File System)  |  |
|  | - Blocking Mutex      |  | - Interrupt-Driven DMA (Ch5/IRQ21|  |
|  | - Counting Semaphore  |  | - System Timer & Mini UART       |  |
|  +-----------------------+  +----------------------------------+  |
+-------------------------------------------------------------------+
                                  |
+---------------------------------v---------------------------------+
|             HARDWARE: Raspberry Pi 4B (BCM2711 SoC)               |
+-------------------------------------------------------------------+


```

## 2. Các Tính Năng Kỹ Thuật Đã Triển Khai

### 2.1. Quản Lý Bộ Nhớ Vật Lý & Bộ Nhớ Ảo (MMU 4KB Paging)

* **Cấp phát trang vật lý (`mm.c`):** Quản lý RAM vật lý theo từng khung trang (Page Frame) kích thước **4 KB**, theo dõi trạng thái cấp phát/giải phóng qua mảng trạng thái `mem_map[]`.

* **Phân trang 4 cấp (`PGD -> PUD -> PMD -> PTE`):** Thiết lập đầy đủ bảng trang cho cả không gian Kernel (`TTBR1_EL1`) và không gian riêng biệt cho từng tiến trình User (`TTBR0_EL1`).

* **Bảo vệ bộ nhớ phần cứng:** Khi tiến trình EL0 truy cập trái phép vào địa chỉ ngoài vùng cấp phát (kiểm chứng qua lệnh `fault`), phần cứng phát ngoại lệ *Data Abort* (`SYNC_INVALID_EL0_64`), Kernel bắt lỗi an toàn và kết thúc tiến trình vi phạm mà không làm sập toàn hệ thống.

### 2.2. Quản Lý Tiến Trình & Lập Lịch Đa Nhiệm (Preemptive Scheduler)

* **Mô hình 5 trạng thái tiến trình (`sche.h`, `sche.c`):**

  1. `TASK_RUNNING`: Đang thực thi hoặc sẵn sàng nhận CPU.

  2. `TASK_SLEEPING`: Đang ngủ chờ hết thời gian (`sleep <ms>`), chờ ngắt DMA hoàn tất, hoặc chờ khóa đồng bộ (Mutex/Semaphore).

  3. `TASK_STOPPED`: Bị tạm dừng bởi tín hiệu điều khiển (`stop <pid>`) và có thể khôi phục (`cont <pid>`).

  4. `TASK_ZOMBIE`: Đã kết thúc thực thi, chờ giải phóng tài nguyên.

  5. `TASK_UNUSED`: Khe trống trong bảng quản lý tiến trình.

* **Lập lịch chiếm quyền (Preemptive Round-Robin):** Bộ định thời phần cứng (System Timer) phát ngắt định kỳ để giảm bộ đếm `counter` của tiến trình hiện tại và tự động chuyển ngữ cảnh (`cpu_switch_to` trong `sche.S`) sang tiến trình khác.

* **Nhân bản tiến trình (`fork.c`):** Hỗ trợ tạo luồng nhân (`PF_KTHREAD`) và nhân bản tiến trình người dùng (`fork`), sao chép toàn bộ không gian địa chỉ ảo sang các trang vật lý mới cho tiến trình con.

### 2.3. Giao Tiếp Ngoại Vi & Truyền Dữ Liệu DMA Bằng Ngắt (Interrupt-Driven DMA)

* **Mini UART (`mini_uart.c`):** Giao tiếp nối tiếp tốc độ `115200 baud` qua chân GPIO 14/15 phục vụ xuất nhập console với GTKTerm.

* **Hardware DMA điều khiển bằng ngắt (`dma.c`):**

  * Sử dụng **DMA Channel 5**, cấu hình **Control Block** căn lề 32-byte với chế độ truyền 128-bit (`BURST_LENGTH = 4`) và bật cờ ngắt hoàn tất (`DMA_TI_INTEN`).

  * Ánh xạ địa chỉ ảo Kernel sang **Bus Address** (`| 0xC0000000`) do bộ điều khiển DMA truy cập trực tiếp bus vật lý không qua MMU.

  * Quản lý tính nhất quán bộ nhớ đệm (Cache Coherency) thông qua các lệnh bảo trì D-Cache (`dc cvac`, `dc civac`) kết hợp hàng rào bộ nhớ `dsb sy`.

  * **Giải phóng CPU hoàn toàn:** Thay vì dùng vòng lặp thăm dò (polling) gây lãng phí CPU, tiến trình gọi DMA chủ động chuyển sang trạng thái `TASK_SLEEPING` và nhường CPU qua `schedule()`. Khi truyền xong, phần cứng kích hoạt **IRQ 21**, trình phục vụ ngắt `handle_dma_irq()` xóa cờ ngắt phần cứng và đánh thức tiến trình dậy.

### 2.4. Đồng Bộ Hóa Tiến Trình (Synchronization)

Triển khai trọn vẹn các cơ chế đồng bộ hóa trong `sync.h`, `sync.c`, `sync.S`:

* **Low-level Spinlock (`sync.S`):** Bảo vệ vùng găng cấp thấp kết hợp khóa ngắt cục bộ (`irq_disable`/`irq_enable`) và hàng rào bộ nhớ toàn cục `dmb sy` (đảm bảo tương thích ổn định trên cấu hình bộ nhớ hiện tại của BCM2711).

* **Blocking Mutex (`mutex_t`):** Khi tài nguyên đang bị khóa, tiến trình yêu cầu không lặp chờ bận (busy-wait) mà được xếp vào hàng đợi FIFO nội bộ, chuyển sang `TASK_SLEEPING` (với `wake_time_ms = ~0ULL` để tránh bị Timer đánh thức nhầm) và nhường CPU cho tiến trình khác.

* **Counting Semaphore (`semaphore_t`):** Hỗ trợ đầy đủ hai thao tác nguyên tử `sem_wait()` (P) và `sem_signal()` (V) cùng hàng đợi tiến trình chờ.

* **Kiểm chứng thực nghiệm:**

  * `sync`: Cho 2 tiến trình cộng dồn cùng biến đếm (kỳ vọng `200`). Khi tắt khóa xảy ra *Race Condition* (mất cập nhật, chỉ đạt `100/200`); khi bật Blocking Mutex đạt chính xác `200/200`.

  * `prodcons`: Giải quyết bài toán kinh điển **Producer – Consumer** trên bộ đệm vòng 4 ô với 10 gói dữ liệu sử dụng 3 đối tượng đồng bộ (`mutex`, `empty`, `full`), đảm bảo tổng dữ liệu sản xuất và tiêu thụ khớp nhau tuyệt đối (`550 == 550`).

### 2.5. Hệ Thống Tệp Trên RAM (RamFS) & Mini Shell

* **RamFS (`ramfs.c`):** Quản lý danh sách tệp tin trực tiếp trên bộ nhớ RAM, cấp phát động trang nhớ 4 KB cho nội dung từng tệp, hỗ trợ tạo, ghi, đọc và xóa tệp thu hồi trang RAM.

* **Mini Shell (`user.c`):** Giao diện dòng lệnh chạy hoàn toàn ở chế độ **EL0 User Mode**, phân tách tham số dòng lệnh (`argc`, `argv`) và gọi xuống Kernel thông qua bảng 19 lời gọi hệ thống.

## 3. Cấu Trúc Mã Nguồn Dự Án

```
rpios/
├── Makefile                    # Kịch bản biên dịch chéo AArch64 và nạp kernel8-rpi4.img
├── config.txt                  # Cấu hình khởi động Firmware Raspberry Pi 4 (arm_64bit=1)
├── include/                    # Các tệp tiêu đề (Header files)
│   ├── dma.h                   # Khai báo API truyền dữ liệu và kiểm thử DMA
│   ├── fork.h                  # Khai báo nhân bản tiến trình và ngữ cảnh CPU
│   ├── gpio.h                  # Cấu hình chân giao tiếp phần cứng GPIO
│   ├── irq.h                   # Khai báo bảng vector ngắt và điều khiển IRQ
│   ├── mini_uart.h             # Giao tiếp nối tiếp UART
│   ├── mm.h                    # Quản lý trang vật lý và phân trang MMU
│   ├── mmu.h                   # Định nghĩa thuộc tính trang nhớ và thanh ghi MAIR/TCR
│   ├── printf.h                # Định dạng chuỗi in ra console Kernel
│   ├── ramfs.h                 # Cấu trúc dữ liệu và API hệ thống tệp RamFS
│   ├── sche.h                  # Cấu trúc PCB (task_struct) và trạng thái lập lịch
│   ├── sync.h                  # Cấu trúc Spinlock, Blocking Mutex, Counting Semaphore
│   ├── sys.h                   # Định nghĩa mã số và nguyên mẫu 19 System Calls
│   ├── sysregs.h               # Định nghĩa thanh ghi hệ thống ARMv8 (SCTLR, HCR, SPSR...)
│   ├── timer.h                 # Bộ định thời hệ thống
│   ├── user.h                  # Khai báo hàm không gian người dùng
│   ├── utils.h                 # Các hàm tiện ích hợp ngữ (put32, get32, delay...)
│   └── peripherals/            # Ánh xạ thanh ghi ngoại vi BCM2711 (Base 0xFE000000)
│       ├── base.h, dma.h, gpio.h, irq.h, mini_uart.h, timer.h
└── src/                        # Mã nguồn cài đặt (C và ARMv8 Assembly)
    ├── boot.S                  # Khởi tạo BSS, hạ mức EL2 -> EL1, kích hoạt MMU
    ├── linker.ld               # Kịch bản liên kết bộ nhớ Kernel tại địa chỉ ảo cao
    ├── kernel.c                # Điểm vào chính của Kernel (kernel_main), khởi tạo các phân hệ
    ├── entry.S                 # Bảng vector ngoại lệ (Exception Vector Table) & xử lý SVC
    ├── irq.S, irq.c            # Điều phối ngắt phần cứng (Timer IRQ, DMA5 IRQ 21)
    ├── timer.c                 # Trình điều khiển System Timer tạo nhịp lập lịch
    ├── mm.S, mm.c              # Cài đặt phân trang ảo 4 cấp và cấp phát trang nhớ
    ├── sche.S, sche.c          # Bộ lập lịch chiếm quyền và chuyển đổi ngữ cảnh thanh ghi
    ├── fork.c                  # Xử lý nhân bản tiến trình EL0 và luồng nhân EL1
    ├── sync.S, sync.c          # Cài đặt khóa đồng bộ hóa và 2 kịch bản sync / prodcons
    ├── dma.c                   # Cài đặt DMA Channel 5 dùng ngắt IRQ 21 và kiểm thử hiệu năng
    ├── ramfs.c                 # Cài đặt thao tác tệp tin trên RAM
    ├── mini_uart.c, gpio.c     # Trình điều khiển cổng nối tiếp Mini UART
    ├── printf.c, utils.S       # Thư viện xuất chuỗi định dạng và thao tác thanh ghi
    ├── sys.c                   # Bảng ánh xạ 19 hàm xử lý System Call trong Kernel
    ├── user_sys.S              # Các hàm cầu nối EL0 nạp thanh ghi w8 và gọi svc #0
    └── user.c                  # Chương trình Mini Shell chạy ở chế độ EL0


```

## 4. Danh Sách System Calls (19 Lời Gọi Hệ Thống)

| Mã (`w8`) | Tên Syscall | Hàm Kernel (`sys.c`) | Chức năng | 
| ----- | ----- | ----- | ----- | 
| `0` | `SYS_WRITE_NUMBER` | `sys_write` | Xuất chuỗi ký tự ra cổng Mini UART | 
| `1` | `SYS_MALLOC_NUMBER` | `sys_malloc` | Cấp phát trang nhớ động 4 KB cho tiến trình | 
| `2` | `SYS_CLONE_NUMBER` | `sys_clone` | Nhân bản tiến trình hiện tại (`fork`) | 
| `3` | `SYS_EXIT_NUMBER` | `sys_exit` | Kết thúc tiến trình và giải phóng tài nguyên | 
| `4` | `SYS_PS_NUMBER` | `sys_ps` | Liệt kê danh sách tiến trình và trạng thái hiện tại | 
| `5` | `SYS_KILL_NUMBER` | `sys_kill` | Hủy tiến trình theo mã định danh `PID` | 
| `6` | `SYS_SLEEP_NUMBER` | `sys_sleep` | Đưa tiến trình vào trạng thái `TASK_SLEEPING` theo mili-giây | 
| `7` | `SYS_MEMINFO_NUMBER` | `sys_meminfo` | Thống kê số lượng trang RAM vật lý đã dùng / còn trống | 
| `8` | `SYS_UPTIME_NUMBER` | `sys_uptime` | Lấy thời gian hoạt động của hệ thống tính từ lúc khởi động | 
| `9` | `SYS_FS_LS_NUMBER` | `sys_fs_ls` | Liệt kê các tệp hiện có trong RamFS | 
| `10` | `SYS_FS_CREATE_NUMBER` | `sys_fs_create` | Tạo tệp tin rỗng mới trong RamFS | 
| `11` | `SYS_FS_WRITE_NUMBER` | `sys_fs_write` | Ghi nội dung văn bản vào tệp tin | 
| `12` | `SYS_FS_READ_NUMBER` | `sys_fs_read` | Đọc và hiển thị nội dung tệp tin | 
| `13` | `SYS_FS_RM_NUMBER` | `sys_fs_rm` | Xóa tệp tin và thu hồi trang RAM đã cấp phát | 
| `14` | `SYS_STOP_NUMBER` | `sys_stop` | Tạm dừng thực thi tiến trình (`TASK_STOPPED`) | 
| `15` | `SYS_CONT_NUMBER` | `sys_cont` | Tiếp tục thực thi tiến trình đang bị tạm dừng | 
| `16` | `SYS_DMA_TEST_NUMBER` | `sys_dma_test` | Chạy kiểm thử truyền dữ liệu DMA bằng ngắt IRQ 21 | 
| `17` | `SYS_SYNC_TEST_NUMBER` | `sys_sync_test` | Chạy kiểm thử Race Condition vs. Blocking Mutex | 
| `18` | `SYS_PRODCONS_TEST_NUMBER` | `sys_prodcons_test` | Chạy kiểm thử bài toán Producer – Consumer bằng Semaphore | 

## 5. Tập Lệnh Hỗ Trợ Trên Mini Shell (`EL0`)

### Nhóm Tiện Ích Hệ Thống

* `help`: Hiển thị danh sách toàn bộ câu lệnh hỗ trợ.

* `clear`: Xóa màn hình terminal (gửi mã điều khiển ANSI).

* `echo <text>`: In chuỗi văn bản ra màn hình.

* `uptime`: Hiển thị thời gian hệ thống đã vận hành.

* `dmatest`: Đo hiệu năng sao chép 4 MB (64 × 64 KB) giữa CPU 64-bit và phần cứng DMA Channel 5 dùng ngắt IRQ 21, kiểm tra tính toàn vẹn từng byte.

### Nhóm Quản Lý Tiến Trình & Bộ Nhớ

* `ps`: Hiển thị bảng tiến trình (`PID`, trạng thái `RUNNING`/`SLEEPING`/`STOPPED`, bộ đếm lập lịch).

* `mem`: Hiển thị thông tin sử dụng bộ nhớ vật lý (tổng số trang, số trang đang dùng, số trang trống).

* `fork`: Tạo một tiến trình con chạy nền song song với Shell.

* `sleep <ms>`: Cho tiến trình Shell ngủ trong khoảng thời gian `<ms>` mili-giây.

* `stop <pid>` / `cont <pid>`: Tạm dừng và khôi phục hoạt động của tiến trình theo `PID`.

* `kill <pid>`: Kết thúc tiến trình theo `PID`.

* `fault`: Cố tình tạo tiến trình con truy cập vùng nhớ trái phép để kiểm chứng cơ chế bảo vệ của MMU.

### Nhóm Hệ Thống Tệp RamFS

* `ls`: Liệt kê danh sách tệp trong RamFS kèm kích thước.

* `touch <file>`: Tạo một tệp trống mới.

* `write <file> <text>`: Ghi dữ liệu vào tệp.

* `cat <file>`: Đọc nội dung tệp ra màn hình.

* `rm <file>`: Xóa tệp và trả lại trang RAM cho bộ cấp phát.

### Nhóm Đồng Bộ Hóa Tiến Trình

* `sync`: Chạy đối chiếu trực tiếp hai tiến trình cập nhật đồng thời biến đếm dùng chung trong trường hợp không có khóa (lộ lỗi Race Condition) và có Blocking Mutex.

* `prodcons`: Chạy mô phỏng bài toán Producer – Consumer trên bộ đệm vòng 4 phần tử điều phối bởi 3 Semaphore/Mutex.

## 6. Hướng Dẫn Biên Dịch & Chạy Trên Phần Cứng Thật

### Yêu Cầu Môi Trường

* Trình biên dịch chéo ARM64: `aarch64-none-elf-gcc` (hoặc `aarch64-linux-gnu-gcc`), `make`.

* Phần cứng: Bo mạch **Raspberry Pi 4 Model B**, thẻ nhớ microSD định dạng FAT32 (đã có sẵn firmware khởi động `start4.elf`, `fixup4.dat` và `config.txt`), cáp chuyển đổi USB-to-TTL nối chân UART (`GPIO 14 - TXD`, `GPIO 15 - RXD`, `GND`).

### Các Bước Biên Dịch & Nạp

1. **Biên dịch mã nguồn và tạo tệp ảnh Kernel:**

   ```
   make clean && RPI_VERSION=4 make
   
   
   ```

   Tệp ảnh nhị phân `kernel8-rpi4.img` sẽ được tạo ra và sao chép vào phân vùng `system-boot` của thẻ nhớ.

2. **Kết nối Terminal nối tiếp (GTKTerm / Minicom / Screen):**

   * Cổng giao tiếp: `/dev/ttyUSB0`

   * Cấu hình truyền thông: `115200 8-N-1` (Baudrate `115200`, 8 data bits, No parity, 1 stop bit, tắt Flow Control).

3. **Khởi động:** Cắm thẻ nhớ vào Raspberry Pi 4 và cấp nguồn. Giao diện biểu ngữ `RPi4 OS` cùng dấu nhắc lệnh `root@rpi4:~$` sẽ hiển thị ngay trên màn hình Terminal.

## 7. Phân Chia Vai Trò Thành Viên (Nhóm 5 Người)

Hệ thống được phân tách theo 5 phân hệ kiến trúc độc lập, tương ứng với 5 thành viên trong nhóm:

| Thành viên | Vai trò chính | Tệp mã nguồn phụ trách | Nhiệm vụ cốt lõi | Lệnh demo phụ trách | 
| ----- | ----- | ----- | ----- | ----- | 
| **Thành viên 1** *(Leader)* | **Boot, Ngoại lệ & Driver nền tảng** | `boot.S`, `entry.S`, `linker.ld`, `Makefile`, `kernel.c`, `irq.c`, `irq.S`, `timer.c`, `mini_uart.c`, `gpio.c`, `printf.c`, `utils.S`, `sysregs.h` | Khởi động AArch64, hạ đặc quyền `EL2 -> EL1 -> EL0`, bảng vector ngoại lệ, cấu hình Legacy IRQ Controller, System Timer 1 MHz, driver Mini UART và tích hợp toàn nhân. | Quá trình Boot, `uptime`, tổng quan hệ thống | 
| **Thành viên 2** | **Quản lý bộ nhớ ảo & MMU** | `mm.c`, `mm.S`, `mm.h`, `mmu.h` | Cấp phát trang vật lý 4 KB (`get_free_page`/`free_page`), thiết lập bảng trang 4 cấp chuẩn ARMv8, cô lập không gian địa chỉ từng tiến trình (`TTBR0_EL1`), xử lý Page Fault / Data Abort (`do_mem_abort`). | `mem`, `fault` | 
| **Thành viên 3** | **Tiến trình, Lập lịch & Syscall** | `sche.c`, `sche.S`, `sche.h`, `fork.c`, `sys.c`, `sys.h` | Thiết kế `task_struct`, bộ lập lịch chiếm quyền (Preemptive) đủ 5 trạng thái, chuyển ngữ cảnh (`cpu_switch_to`, `ret_from_fork`), cơ chế `fork()` và bảng 19 System Call (`svc #0`). | `fork`, `ps`, `sleep`, `stop`, `cont`, `kill` | 
| **Thành viên 4** | **I/O nâng cao (DMA) & Đồng bộ hóa** | `dma.c`, `dma.h`, `peripherals/dma.h`, `sync.c`, `sync.S`, `sync.h` | Điều khiển phần cứng DMA Channel 5 dùng ngắt cứng **IRQ 21**, ánh xạ Bus Address (`0xC0000000`), bảo trì D-Cache (`dc cvac`/`dc civac`), cài đặt Blocking Mutex, Counting Semaphore (`TASK_SLEEPING` + `dmb sy`), demo Race Condition & Producer–Consumer. | `dmatest`, `sync`, `prodcons` | 
| **Thành viên 5** | **Hệ thống tệp (RamFS) & Mini Shell** | `ramfs.c`, `ramfs.h`, `user.c`, `user.h`, `user_sys.S` | Xây dựng hệ thống tệp RamFS cấp phát trang động, viết tầng cầu nối syscall phía User (`user_sys.S`), xây dựng Mini Shell chạy ở `EL0` (tách `argc`/`argv`, giao diện ANSI), tổng hợp tài liệu & kịch bản kiểm thử. | `help`, `ls`, `touch`, `write`, `cat`, `rm`, `echo`, `clear` | 

### Điểm Giao Cắt Kỹ Thuật Giữa Các Phân Hệ

* **TV 1** $\leftrightarrow$ **TV 3:** `entry.S` lưu/khôi phục `sp_el0` khi vào/ra ngoại lệ, trong khi `sche.S` chuyển đổi Kernel Stack (`sp_el1`) giữa các tiến trình.

* **TV 1** $\leftrightarrow$ **TV 4:** Định tuyến ngắt **IRQ 21** được đăng ký trong `src/irq.c` và gọi trực tiếp tới trình phục vụ `handle_dma_irq()` trong `src/dma.c`.

* **TV 3** $\leftrightarrow$ **TV 4:** Cả DMA và Mutex/Semaphore đều sử dụng chung trạng thái `TASK_SLEEPING` (kèm `wake_time_ms = ~0ULL`) của Scheduler để ngủ chờ sự kiện mà không tiêu tốn CPU.

* **TV 2** $\leftrightarrow$ **TV 5:** RamFS gọi trực tiếp `get_free_page()` và `free_page()` từ bộ quản lý bộ nhớ vật lý mỗi khi tạo mới hoặc xóa tệp tin.
