# RPIOS4 — MiniOS trên Raspberry Pi 4

Kernel bare-metal AArch64, single-core: kernel EL1, Shell và tiến trình user EL0. Nhánh sửa dựa trên `final_version`, baseline `05d4a7620818c615660dade94394ac7e451345ad`.

**Trạng thái:** bản sửa ứng viên. GNU cross-build và test host được kiểm tra trên máy phát triển. Boot, MMU/TLB và DMA trên Pi 4 cần chạy theo [hướng dẫn nghiệm thu](docs/STABILIZATION.md).

## Thay đổi

- Giữ scheduler counter-based, tick 200 ms, legacy IRQ (`enable_gic=0`), RamFS một page/file, `sync` và `prodcons`.
- Sửa exception/IRQ/timer, allocator/mapping rollback, lifecycle/reaper, usercopy, DMA ownership/timeout và giới hạn RamFS/Shell.
- User code RX; rodata RO+XN; data/BSS/stack RW+XN; stack một page có guard page.
- Giữ syscall 0–18; thêm syscall 19 đọc theo offset. `cat` đọc hết file bằng chunk nhỏ.
- Build/deploy riêng cho cả kernel và armstub.

## Build

Cần GNU AArch64 cross-toolchain và Python 3 hoặc GNU Make. Toolchain đã kiểm tra: **Arm GNU 15.2.Rel1**, target `aarch64-none-elf`.

```sh
python3 scripts/build.py
python3 scripts/build.py --test
# Khi toolchain chưa có trong PATH:
python3 scripts/build.py --prefix /path/to/bin/aarch64-none-elf
```

Windows dùng `python`, đường dẫn dạng `C:/tools/.../bin/aarch64-none-elf`. Script không cài phần mềm hoặc nạp thẻ.

Trên Linux/MSYS2 có thể dùng `make -j4`, `make TEST=1 -j4`. Prefix `aarch64-linux-gnu` cũng được hỗ trợ qua `ARMGNU` hoặc `--prefix`.

Kết quả: `kernel8.img`, `kernel8-test.img`; ELF/map/stack usage nằm trong `build/release` và `build/test`.

## Kiểm tra trên máy phát triển

```sh
python3 scripts/test_host.py --cc gcc
python3 scripts/check_elf.py build/release/kernel8.elf
python3 scripts/check_elf.py build/test/kernel8.elf
```

Host tests chạy production C với mock IRQ/scheduler/MMIO. Mô hình memory dùng kiểu địa chỉ 64-bit để tương thích Windows LLP64. Test host không thực thi lệnh đặc quyền AArch64 hoặc mô phỏng toàn bộ Pi 4.

## Nạp và chạy

Giữ firmware và `armstub-new.bin` tương thích trên thẻ. Sao lưu image/config cũ, xác nhận mount point rồi chạy:

```sh
make deploy BOOTMNT=/media/user/system-boot
make TEST=1 deploy BOOTMNT=/media/user/system-boot
```

Target đặt tên đích `kernel8-rpi4.img`. Chỉ dùng `deploy-armstub` khi chủ động cập nhật armstub. UART **115200, 8-N-1**, GPIO14 TX / GPIO15 RX / GND, mức 3.3 V. Mini UART giữ divisor 541 tương ứng VPU clock 500 MHz trên Pi 4; xác nhận clock/baud khi nghiệm thu.

## Shell

`help`, `clear`, `echo`, `uptime`, `ps`, `mem`, `fork`, `sleep`, `kill`, `stop`, `cont`, `fault`, `ls`, `touch`, `write`, `cat`, `rm`, `dmatest`, `sync`, `prodcons`.

Chỉ image test: `selftest`, `faulttest`, `stress`, `regression`, `mkbig`, `dmatimeout`, `dmaerror`, `dmacorrupt`, `dmaoffline`. Image test tự chạy test kernel và EL0 khi boot. `dmaoffline` làm kênh unavailable đến reboot.

## Syscall ABI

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

`fs_read_at(name, buf, capacity, offset)` trả số byte payload. Capacity 2–4096 gồm NUL; offset tại hoặc ngoài EOF trả 0. API đọc cũ giữ offset 0. Syscall lạ trả `-38`; user pointer sai trả `-14`. RamFS giữ tên tối đa 31 byte, payload tối đa 4095 byte.

Chi tiết 40 BUG và nghiệm thu: [docs/STABILIZATION.md](docs/STABILIZATION.md).
