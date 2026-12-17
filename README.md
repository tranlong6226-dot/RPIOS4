# RPIOS4 — MiniOS trên Raspberry Pi 4

Kernel bare-metal AArch64, single-core: kernel EL1, Shell và tiến trình user EL0. Bản này được thu gọn từ `fix/final-version-stability` tại commit `40533a1`: bỏ bộ kiểm thử bổ sung và giữ toàn bộ chức năng gốc.

Người dùng đã xác nhận bản trước boot thành công trên Pi 4. Image sau cleanup cần được nạp lại để xác nhận trên board.

## Chức năng

- Scheduler counter-based, tick 200 ms, quản lý fork/exit/sleep/stop/cont và tự thu hồi zombie.
- MMU với user code RX, rodata RO+XN, data/stack RW+XN; stack một page có guard page.
- Legacy IRQ (`enable_gic=0`), System Timer, Mini UART polling, DMA Channel 5 và các demo đồng bộ hóa.
- RamFS một page/file: tên tối đa 31 byte, payload tối đa 4095 byte; `cat` đọc theo chunk đến EOF.
- Giữ các kiểm tra bảo vệ kernel: usercopy, giới hạn cấp phát/mapping, rollback, invalid/double free, stack canary và ABI/layout assertions.

## Build

Cần GNU AArch64 cross-toolchain và Python 3 hoặc GNU Make. Toolchain dùng khi phát triển: Arm GNU **15.2.Rel1**, target `aarch64-none-elf`.

```sh
python3 scripts/build.py
# Nếu toolchain chưa có trong PATH:
python3 scripts/build.py --prefix /path/to/bin/aarch64-none-elf
# Hoặc:
make -j4
```

Windows dùng `python`, đường dẫn dạng `C:/tools/.../bin/aarch64-none-elf`. Có thể dùng prefix `aarch64-linux-gnu` qua `--prefix` hoặc `ARMGNU`.

Chỉ tạo image **`kernel8.img`**. ELF, map và thông tin frame tĩnh nằm trong `build/release`. Python builder tự kiểm tra ELF; khi dùng Make có thể chạy:

```sh
python3 scripts/check_elf.py build/release/kernel8.elf
```

`make` và `armstub` chỉ build. Sao lưu image/config đang chạy được và xác nhận mount point trước khi nạp:

```sh
make deploy BOOTMNT=/media/user/system-boot
```

Image được chép dưới tên `kernel8-rpi4.img` như `config.txt`. Giữ firmware và `armstub-new.bin` tương thích trên thẻ; chỉ dùng `deploy-armstub` khi chủ động cập nhật armstub.

## Shell và kiểm tra sau khi nạp

Giữ các lệnh: `help`, `clear`, `echo`, `uptime`, `ps`, `mem`, `fork`, `sleep`, `kill`, `stop`, `cont`, `fault`, `ls`, `touch`, `write`, `cat`, `rm`, `dmatest`, `sync`, `prodcons`.

UART **115200, 8-N-1**, GPIO14 TX / GPIO15 RX / GND, mức 3.3 V. Mini UART giữ divisor 541, tương ứng VPU clock 500 MHz trên Pi 4; cấu hình clock/baud cần khớp với board đang dùng.

Sau boot, thử `ps`, `mem`, `uptime`; tạo/ghi/đọc/xóa file; chạy `fork` rồi đợi child kết thúc. `fault` phải chỉ kết thúc child và Shell tiếp tục. `dmatest`, `sync`, `prodcons` giữ nguyên để demo project.

## Syscall ABI

Giữ 20 syscall số **0–19**:

| Số | Syscall | Số | Syscall |
|---|---|---|---|
| 0 | write | 10 | fs_delete |
| 1 | fork | 11 | kill |
| 2 | exit | 12 | uptime |
| 3 | getc | 13 | sleep |
| 4 | ps | 14 | stop |
| 5 | mem | 15 | cont |
| 6 | fs_ls | 16 | dma_test |
| 7 | fs_create | 17 | sync_test |
| 8 | fs_read | 18 | prodcons_test |
| 9 | fs_write | 19 | fs_read_at |

`fs_read_at(name, buf, capacity, offset)` trả số byte payload, capacity 2–4096 gồm chỗ cho NUL; tại/ngoài EOF trả 0. API đọc cũ giữ offset 0. Syscall lạ trả `-38`; user pointer sai trả `-14`.
