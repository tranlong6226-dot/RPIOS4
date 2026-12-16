# Ổn định final_version — đối chiếu 40 BUG

Baseline `05d4a7620818c615660dade94394ac7e451345ad`. Tài liệu đầu vào viết cho `dmatest`; bản sửa chuyển các invariant phù hợp sang `final_version`, giữ mutex/semaphore và syscall 17–18.

## Quy ước

**H:** test host tự động với mock. **S:** kiểm tra source/build/ELF/ABI. **B:** đã chuẩn bị test board, **chưa chạy Pi 4 trong phiên triển khai**. Có bản sửa không đồng nghĩa runtime PASS. Các lệnh thực sự đã chạy được ghi trong `VALIDATION.md`.

## Ma trận thay đổi

| BUG | Bản sửa | Kiểm tra |
|---|---|---|
| 01 | EL0 synchronous error dùng frame hiện có, không push lần hai | S, B: faulttest |
| 02 | BRK/exception EL0 không hỗ trợ chỉ kết thúc child | S, B: faulttest |
| 03 | Giữ IRQ masked khi lấy ESR/FAR và xử lý fault | S, B: fault log |
| 04 | Dispatch hữu hạn, mask nguồn lạ đúng bank, log một lần/nguồn | H: host_irq; B: timer + DMA |
| 05 | Ghi mask W1C riêng cho Timer 1/3 | H: host_irq |
| 06 | Re-arm compare bị trễ, xử lý wrap 32-bit | H: host_irq |
| 07 | ESR/ELR dùng `%lx`, printf có long support | S, B: fault log |
| 08 | Metadata index 0, ghi trước khi tăng count | H: memory suite |
| 09 | Kiểm tra capacity data/table riêng; giữ giới hạn 16 | H: full metadata |
| 10 | Không publish PA0; rollback descriptor/page/count | H: fail-after-N |
| 11 | IRQ save/restore quanh check/set bitmap | H: IRQ model; B: concurrency |
| 12 | Check alignment/range/double free; debug generation/owner | H: invalid/stale/wrong-owner free |
| 13 | Lazy allocation chỉ một page stack, có guard | H: usercopy bounds; B: faulttest |
| 14 | User RX/RO+XN/RW+XN, usercopy kiểm tra quyền | H: permission model; S: ELF; B: faulttest |
| 15 | Fork fail cleanup address space chưa publish | H: real fork code với allocation failure |
| 16 | Chuyển current/TTBR0/SP khi IRQ masked, guard preempt_count | S, B: sentinel + stress |
| 17 | Một reaper trên stack task khác, chặn destroy TTBR0 active | S, B: stress + mem |
| 18 | Self-kill không trở lại EL0 | S, B: faulttest phối hợp PID qua RamFS |
| 19 | Stop chỉ runnable không giữ tài nguyên; cont chỉ STOPPED | S, B: stop/cont |
| 20 | Syscall lạ trả ENOSYS, giữ frame | S, B: selftest syscall 999 |
| 21 | `printf("%s", io_buf)` thay user-controlled format | H: syscall staging; B: echo literal |
| 22 | Không dereference raw user VA; check range/overflow/mapping/RW | H: usercopy/staging; B: selftest |
| 23 | Init user lỗi phải exit; tạo Shell lỗi dừng có log | S, B: startup allocation injection |
| 24 | DMA chờ deadline timer 2 giây, không ngủ vô hạn | H: missing notification; B: dmatimeout |
| 25 | Owner giữ buffer/control block xuyên cả benchmark | H: contender trong khi owner chờ |
| 26 | Reaper đợi DMA/sync reference; bảo vệ kernel worker | H: handoff; S, B: regression |
| 27 | Không poll RESET không đọc được; check idle/reset hoặc quarantine | H: stuck/reset/outstanding writes; B: dmaoffline |
| 28 | Verify từng lượt; lỗi lượt giữa không bị lượt cuối che | H: corrupt lượt 12/64; B: dmacorrupt |
| 29 | Tên 1–31 byte, check index, không dùng files[-1] | H: tên biên/full slots |
| 30 | RamFS API tự serialize; syscall bảo vệ staging buffer | H: nested guards; B: 2000 CRUD |
| 31 | Reject ngoài 0–4095 trước tạo/sửa file | H: 0/4095/4096/negative/OOM; B: selftest |
| 32 | cat dùng read_at với chunk 512 byte đến EOF | H: offset đến 4095; B: mkbig + cat |
| 33 | Reject input/argv quá dài; parse số đầy đủ và overflow | H: parser; B: UART overflow |
| 34 | ABI/stack assertions, canary, high-water trong ps bản test | S: .su; B: stress |
| 35 | Linker kiểm tra overlap; allocator dùng RAM firmware báo | S: ELF; B: boot/mem |
| 36 | DSB/ISB/TLBI khi đổi PGD/rollback active; từ chối remap | S, H: rollback model; B: TLB stress |
| 37 | Build/deploy riêng, cả armstub; đổi AUX header cho Windows | S: GNU build/Make dry-run |
| 38 | Tách elapsed và task CPU time, loại ngủ/preemption | S, B: dmatest |
| 39 | Cast 64-bit trước nhân ms × 1000 | S, B: sleep/uptime |
| 40 | Snapshot ps/mem/ls nhất quán trước khi in | S, B: statistics under stress |

## Lifecycle và tương thích

Chỉ scheduler reaper thu hồi zombie; fork chỉ dùng slot NULL. IRQ masked xuyên context switch; first-run cân bằng preempt_count rồi bật IRQ cho kernel worker. User ERET dùng SPSR đã lưu.

Mutex/semaphore giữ reference khi enqueue/handoff; mutex bàn giao owner, semaphore bàn giao token. Queue đủ NR_TASKS. Overflow/duplicate là invariant violation có panic, không để task ngủ ngoài queue. Không schedule khi giữ guard. Demo chặn chạy chồng dữ liệu tĩnh, rollback nếu không tạo đủ cặp worker.

PID 0/1 được bảo vệ. Kill/stop kernel worker, DMA owner hoặc task giữ/chờ tài nguyên bị từ chối. Không có waitpid; PID tái sử dụng sau reaping. Không hỗ trợ stop sleeping task.

## DMA và phép đo

Firmware phải cấp Channel 5. Khi traffic chưa xác nhận dừng, quarantine kênh và buffer BSS đến reboot. IRQ chỉ đánh thức request active; reset/clear trạng thái cũ trước request mới. Đây vẫn là driver benchmark một request.

64 × 64 KiB mỗi phương thức; 8 MiB được verify qua CPU và DMA. Elapsed DMA gồm setup/cache maintenance/IRQ/scheduler wait. Task CPU time gồm IRQ chạy trên stack task, không gồm thời gian switch ra; idle vẫn có thể chạy lúc DMA chờ. Không gọi số đo này là CPU utilization toàn máy. Cache giữ tắt/Normal-NC như baseline.

## Nghiệm thu Pi 4

1. Sao lưu image/config cũ. Nạp `kernel8-test.img` dưới tên `kernel8-rpi4.img`; giữ firmware/armstub tương thích. Mở UART log trước khi cấp nguồn.
2. Boot phải có kernel SELFTEST PASS, các EL0 PASS và prompt. Không được có PANIC hoặc SELFTEST FAIL.
3. Chạy `selftest`, `faulttest`, `regression`, `sync`, `prodcons`, `stress`; xem `ps`/`mem` khi mọi child đã kết thúc. Stress gồm 1000 fork/exit, có thể mất vài phút do tick 200 ms.
4. `mkbig`, `cat big.txt`, `rm big.txt`: đọc đủ 4095 byte. Tên 31 byte hợp lệ, 32 byte lỗi. Dòng >127 byte hoặc >16 argv phải lỗi, không thực thi prefix bị cắt.
5. `dmatest`: integrity PASS và 64 completion. `dmatimeout`: ERROR/TIMEOUT rồi prompt, timer vẫn chạy. `dmaerror`: lỗi có chủ đích. `dmacorrupt`: integrity FAIL. Chạy `dmaoffline` cuối cùng; kênh unavailable đến reboot.
6. Xem cột STACK_USED(test) trong ps và `.su` từ build. Canary không được hỏng. TLB/cache/IRQ phải nghiệm thu trên board.
7. Boot 20 lần, lưu commit/board/toolchain/config/UART. Chạy hỗn hợp 30 phút; sau đó lặp smoke test trên image thường.

Capture/regression cần pyserial trên máy nối Pi:

```sh
python3 -m pip install pyserial
python3 scripts/serial_regression.py --port /dev/ttyUSB0 --log uart-test.log
python3 scripts/serial_regression.py --port /dev/ttyUSB0 --log uart-stress.log --minutes 30
```

Windows dùng cổng COM của Pi. Script không nạp image hoặc điều khiển nguồn. Bật Pi sau khi capture bắt đầu để giữ boot log. PANIC/FAIL hoặc timeout làm script dừng và giữ log; lỗi DMA có chủ đích được phân loại theo lệnh test.

## Giới hạn

- Chưa chạy Pi trong phiên triển khai; host mock không thay cho nghiệm thu B.
- Metadata tối đa 16 user page và 16 table page; user stack 4 KiB. Không thêm heap tổng quát, SMP, networking hoặc filesystem theo block.
- RX/RO/RW được tách cho EL0; EL1 direct map giữ boot baseline. Không tuyên bố kernel W^X đầy đủ.
- Owner/generation là kiểm tra debug cho các đường quản lý nội bộ. Raw free dành cho kernel caller tin cậy, không xác thực stale pointer nếu caller tự lấy lại generation hiện tại.
- RamFS không snapshot nội dung xuyên nhiều read_at; sửa file giữa các chunk có thể thay đổi dữ liệu lần đọc sau.
- Mini UART giữ divisor baseline; kiểm tra VPU clock/baud trên board. Mailbox timeout/RAM response sai dừng boot có log.

Tham khảo: [BCM2711](https://datasheets.raspberrypi.org/bcm2711/bcm2711-peripherals.pdf), [Mailbox property interface](https://github.com/raspberrypi/firmware/wiki/Mailbox-property-interface), [UART configuration](https://www.raspberrypi.com/documentation/computers/configuration.html).
