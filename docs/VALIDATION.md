# Kết quả kiểm tra trên máy phát triển

Baseline: `05d4a7620818c615660dade94394ac7e451345ad` (`final_version`). Toolchain: Arm GNU **15.2.Rel1**, `aarch64-none-elf`; host C compiler: MSYS2 UCRT64 GCC **14.2.0**. Python build và GNU Make đều được chạy trên Windows/MSYS2.

## Đã thực hiện và đạt

- Cross-build release và RPIOS_TEST với `-Wall -Wextra -Werror` (ngoại lệ unused-parameter cho API baseline).
- GNU Make forced rebuild cả hai variant; image SHA-256 giống hệt khi build bằng Python script với cùng toolchain/flags.
- Dry-run default target và armstub không có lệnh copy/sync/deploy.
- ELF64 little-endian AArch64, entry `_start`, LOAD segments không có W+X, ranh giới user RX/RO/RW căn page; symbol kernel không nằm trong user image.
- Image/table/boot stack/allocator không overlap; user image release 3 page, test 7 page, chưa tính lazy stack một page và guard.
- **557 checks** trong production parser, RamFS, syscall staging, mutex/semaphore và DMA với mock IRQ/scheduler/MMIO.
- Production allocator/mapping/fork/usercopy chạy trong mô hình địa chỉ 64-bit: allocation failure từng level, rollback, full metadata, duplicate VA, generation/owner, quyền ghi và buffer qua page.
- Production IRQ/timer với mock register: W1C, delayed compare/wrap, uptime 64-bit, thứ tự dispatch và mask unknown IRQ.
- Các script Python kiểm tra cú pháp; `git diff --check` đạt.

Lệnh tái lập:

```sh
python scripts/test_host.py --cc C:/msys64/ucrt64/bin/gcc.exe
python scripts/build.py --prefix /path/to/aarch64-none-elf
python scripts/build.py --prefix /path/to/aarch64-none-elf --test
make -B -j4 ARMGNU=/path/to/aarch64-none-elf
make -B -j4 TEST=1 ARMGNU=/path/to/aarch64-none-elf
python scripts/check_elf.py build/release/kernel8.elf
python scripts/check_elf.py build/test/kernel8.elf
git diff --check
```

Hash/size image và các frame lớn nhất được ghi trong [BUILD_MANIFEST.json](BUILD_MANIFEST.json). `.su` là frame tĩnh của từng hàm, không phải tổng stack của chuỗi lời gọi hoặc IRQ nesting.

## Chờ người dùng chạy trên Pi 4

Chưa chạy boot/ERET/context switch thực, TLB/cache maintenance, DMA/bus/reset/late IRQ, UART clock, stack high-water và stress dài trên board. Các lệnh `selftest`, `faulttest`, `regression`, `stress` và DMA injection chỉ được build, chưa được đánh dấu PASS phần cứng.

Xem [STABILIZATION.md](STABILIZATION.md) và `scripts/serial_regression.py`. Giữ log UART cùng thông tin board, commit, firmware/config và toolchain.

Kiểm tra riêng lỗi khởi tạo user (không dùng image này cho smoke test cần Shell):

```sh
python scripts/build.py --prefix /path/to/aarch64-none-elf --test --init-fail-after 0
```

Kỳ vọng khi nạp image injection: log `Error while moving process to user mode`, task bị thu hồi, không ERET vào context dở dang. Build lại `--test` không có option injection để lấy image test thông thường.
