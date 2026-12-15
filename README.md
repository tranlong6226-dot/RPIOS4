# RPi4 Bare-Metal OS (AArch64)

Một hệ điều hành **Bare-Metal 64-bit (AArch64)** được xây dựng từ đầu cho **Raspberry Pi 4 (BCM2711)**, không phụ thuộc vào thư viện chuẩn C (`-nostdlib -ffreestanding`). Hệ điều hành hỗ trợ đầy đủ phân quyền EL1/EL0, bộ nhớ ảo MMU (4KB Paging), lập lịch đa nhiệm chiếm quyền (Preemptive Multitasking), giao diện System Call (`svc #0`), hệ thống tập tin trên RAM (RamFS) và trình dòng lệnh **Mini Shell** tương tác qua UART.

---

## Tính năng chính

### 1. Khởi động & Điều khiển phần cứng (Boot & Drivers)
* **Bootloader AArch64:** Khởi tạo ở chế độ 64-bit, chuyển từ EL2 xuống EL1, dọn sạch vùng `.bss`, thiết lập bảng vector ngoại lệ (`vectors`).
* **Mini UART (PL011 / AUX):** Giao tiếp nối tiếp 115200 baud (`8N1`) phục vụ `printf` ở Kernel và I/O cho Mini Shell.
* **System Timer (1 MHz):** Phát ngắt định kỳ phục vụ bộ lập lịch và cung cấp bộ đếm thời gian hoạt động (`uptime`).

### 2. Quản lý bộ nhớ & Bảo vệ phần cứng (MMU & Paging)
* **Phân trang 4 KB (4-level Page Table):** Tách biệt hoàn toàn không gian địa chỉ ảo giữa Kernel (EL1 — `0xffff0000...`) và User (EL0 — `0x00000000...`).
* **Trình cấp phát trang vật lý:** Quản lý RAM vật lý theo từng trang 4 KB (`get_free_page` / `free_page`), hỗ trợ thống kê trực tiếp qua lệnh `mem`.
* **Nạp tiến trình User đa trang:** `move_to_user_mode()` tự động cấp phát nhiều trang 4 KB cho mã máy User Space và đặt vùng Stack tách biệt an toàn.
* **Demand Paging & Bảo vệ bộ nhớ:** Bắt lỗi `Data Abort` ở EL0 (`el0_da`). Nếu tiến trình User cố truy cập vùng nhớ Kernel trái phép, MMU lập tức chặn lại, báo `DATA_ABORT_ERROR` và Kernel tự động hủy tiến trình vi phạm mà không ảnh hưởng đến hệ thống.

### 3. Quản lý tiến trình & Lập lịch (Process & Scheduler)
* **Preemptive Scheduling:** Bộ lập lịch chiếm quyền dựa trên ngắt Timer, tự động chuyển ngữ cảnh (`cpu_switch_to`) giữa các tiến trình mà không cần tiến trình tự nhường CPU.
* **Chu trình tiến trình đầy đủ:** Hỗ trợ `fork` (sao chép không gian địa chỉ ảo), `exit` (chuyển sang `TASK_ZOMBIE` và thu hồi trang RAM), `kill <pid>` (chấm dứt tiến trình bất kỳ, bảo vệ PID 0 và PID 1).
* **Tái sử dụng slot ZOMBIE:** `copy_process()` tự động thu hồi trang `task_struct` cũ và tái sử dụng lại PID của các tiến trình đã kết thúc, tránh đầy bảng tiến trình `NR_TASKS`.

### 4. Giao diện System Call (`svc #0`)
* Giao tiếp giữa EL0 và EL1 qua thanh ghi số hiệu `w8`, tham số `x0–x7` và giá trị trả về `x0`.
* Hỗ trợ **13 System Call** (I/O, quản lý tiến trình, bộ nhớ, thời gian, RamFS).
* Kiểm tra biên `sys_call_table`: mọi lời gọi syscall không hợp lệ đều bị chặn ở `ni_sys`, báo `SYSCALL_ERROR` và tự động hủy tiến trình gọi lỗi.

### 5. Hệ thống tập tin trên RAM (RamFS)
* Lưu trữ tập tin trực tiếp trên RAM, mỗi tập tin được cấp phát động 1 trang vật lý 4 KB qua `get_free_page()`.
* Khi xóa tập tin (`rm`), trang RAM tương ứng được giải phóng ngay lập tức qua `free_page()`, phản ánh trực tiếp trên lệnh `mem`.

### 6. Mini Shell tương tác ở EL0
* Chạy hoàn toàn ở User Mode (EL0) với giao diện màu ANSI (banner, dấu nhắc `root@rpi4:~$`, phân nhóm lệnh).
* Hỗ trợ bộ tách tham số `argc / argv` xử lý khoảng trắng thừa và báo cú pháp `Usage:` khi thiếu tham số.

---

## Cấu trúc thư mục

```text
rpios/
├── include/
│   ├── peripherals/       # Định nghĩa địa chỉ thanh ghi phần cứng (base, gpio, irq, timer)
│   ├── entry.h            # Định nghĩa mã lỗi ngoại lệ & kích thước stack frame
│   ├── esr.h              # Giải mã thanh ghi ESR_EL1
│   ├── fork.h             # Khai báo copy_process, move_to_user_mode
│   ├── mm.h / mmu.h       # Quản lý trang vật lý & cấu trúc bảng trang MMU
│   ├── ramfs.h            # Giao diện hệ thống tập tin RamFS
│   ├── sche.h             # Cấu trúc task_struct & bộ lập lịch
│   ├── sys.h              # Định nghĩa số hiệu & bảng System Call
│   ├── timer.h            # Khai báo System Timer & uptime
│   └── user.h             # Khai báo điểm vào user_process
├── src/
│   ├── boot.S             # Mã khởi động AArch64 (EL2 -> EL1, MMU init)
│   ├── entry.S            # Bảng vector ngoại lệ (IRQ, SVC, Data Abort)
│   ├── fork.c             # Tạo tiến trình, tái sử dụng ZOMBIE, nạp User Space
│   ├── kernel.c           # Hàm kernel_main & khởi tạo PID 1
│   ├── mm.c / mm.S        # Cấp phát trang, xử lý Page Fault
│   ├── mini_uart.c        # Driver UART
│   ├── ramfs.c            # Cài đặt RamFS
│   ├── sche.c / sche.S    # Bộ lập lịch & chuyển ngữ cảnh
│   ├── sys.c / user_sys.S # Bảng System Call (EL1) & wrapper svc #0 (EL0)
│   ├── timer.c            # Driver System Timer
│   ├── user.c             # Mini Shell EL0 (14 lệnh + kịch bản demo)
│   └── linker.ld          # Linker script phân vùng Kernel & User
├── armstub-new.bin        # Stub khởi động AArch64 cho Pi 4
├── config.txt             # Cấu hình boot Raspberry Pi 4
└── Makefile               # Script biên dịch & nạp tự động ra thẻ nhớ
```

---

## Hướng dẫn biên dịch & chạy trên Raspberry Pi 4

### Yêu cầu môi trường
* Cross-compiler: `aarch64-none-elf-gcc` (ARM GNU Toolchain)
* Cáp chuyển đổi USB-to-TTL (UART) nối chân TX/RX/GND của Raspberry Pi 4
* Phần mềm Terminal: `gtkterm` (hoặc `minicom` / `screen`)

### Biên dịch & nạp thẻ nhớ
Gắn thẻ nhớ (đã có phân vùng boot FAT32 mount tại `/media/<user>/system-boot`), sau đó chạy:

```bash
make clean && RPI_VERSION=4 make
```

Lệnh sẽ biên dịch mã nguồn thành `kernel8.img` và tự động sao chép thành `kernel8-rpi4.img` cùng `config.txt` vào phân vùng boot của thẻ nhớ.

### Kết nối Serial & khởi chạy
```bash
sudo chmod 666 /dev/ttyUSB0
gtkterm -p /dev/ttyUSB0 -s 115200
```
Cắm thẻ nhớ vào Raspberry Pi 4 và cấp nguồn để vào thẳng giao diện **Mini Shell EL0**.

---

## Danh sách lệnh trên Mini Shell

| Nhóm | Lệnh | Mô tả |
| :--- | :--- | :--- |
| **Hệ thống** | `help` | Hiển thị danh sách lệnh theo nhóm |
| | `clear` | Xóa sạch màn hình terminal |
| | `echo <text>` | In chuỗi văn bản ra console |
| | `uptime` | Hiển thị thời gian hệ thống đã chạy (s / ms) |
| **Tiến trình & RAM** | `ps` | Liệt kê bảng tiến trình (`PID`, `STATE`, `COUNTER`, `PRIO`, `USER_PAGES`) |
| | `mem` | Thống kê số trang RAM vật lý (Total / Used / Free) |
| | `fork` | Tạo tiến trình con chạy nền song song |
| | `kill <pid>` | Kết thúc tiến trình theo PID (chặn xóa PID 0 & PID 1) |
| | `fault` | Tạo tiến trình con cố ghi vào vùng nhớ Kernel để test bảo vệ MMU |
| **RamFS** | `ls` | Liệt kê các tập tin hiện có và dung lượng (byte) |
| | `touch <file>` | Tạo tập tin rỗng mới (cấp 1 trang RAM 4 KB) |
| | `write <file> <text>` | Ghi nội dung văn bản vào tập tin |
| | `cat <file>` | Đọc và in nội dung tập tin |
| | `rm <file>` | Xóa tập tin và giải phóng trang RAM 4 KB |
| **Demo (tùy chọn)** | `demo_sched` | Chạy 3 tiến trình song song chứng minh Preemptive Scheduler |
| | `demo_sys` | Kiểm thử chuỗi System Call hợp lệ và bắt lỗi `SYSCALL_ERROR` |

---

## Kịch bản kiểm thử nhanh (Demo)

1. **Đa nhiệm chiếm quyền (Scheduler):**
   * Gõ `fork` 2–3 lần liên tiếp $\rightarrow$ gõ `ps` để thấy nhiều tiến trình ở trạng thái `RUNNING` cùng lúc.
   * Gõ `kill 2` để dừng ngang PID 2; chờ các tiến trình còn lại tự thoát rồi gõ `ps` để xác nhận trạng thái `ZOMBIE` và `USER_PAGES = 0`.
2. **Bảo vệ bộ nhớ (MMU) & Tái sử dụng PID:**
   * Gõ `fault` $\rightarrow$ Kernel bắt lỗi `DATA_ABORT_ERROR`, hủy tiến trình con trong khi Mini Shell vẫn hoạt động bình thường.
   * Gõ `fork` tiếp theo rồi `ps` $\rightarrow$ tiến trình mới tái sử dụng lại đúng slot PID cũ.
3. **RamFS & Quản lý bộ nhớ vật lý:**
   * Gõ `mem` $\rightarrow$ `touch test.txt` $\rightarrow$ `write test.txt xin chao rpi4` $\rightarrow$ `cat test.txt` $\rightarrow$ `mem` (`Used pages` tăng thêm 1 trang 4 KB) $\rightarrow$ `rm test.txt` $\rightarrow$ `mem` (`Used pages` giảm về mức cũ).

---

## Định hướng phát triển tiếp theo
* [ ] Xây dựng lớp **VFS (Virtual File System)** chuẩn hóa giao diện tệp.
* [ ] Viết driver **EMMC / SD Card** và hỗ trợ đọc/ghi hệ thống tập tin **FAT32** lưu trữ dữ liệu bền vững.
* [ ] Tích hợp **Mailbox & Framebuffer** xuất giao diện đồ họa ra màn hình HDMI.
