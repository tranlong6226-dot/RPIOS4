# RPIOS4 - Bare-Metal Operating System for Raspberry Pi 4

A 64-bit bare-metal operating system kernel written from scratch in C and AArch64 Assembly for the **Raspberry Pi 4 Model B (BCM2711 / Cortex-A72)**, inspired by Sergey Matyukevich's *Raspberry Pi OS* tutorial and *Low Level Devel*.

---

## Features & Current Progress
- [x] **Bootstrapping (`boot.S`, `linker.ld`):** Multi-core initialization, `.bss` section clearing, stack setup, and entry to `kernel_main()`.
- [x] **Hardware Drivers (`gpio.c`, `mini_uart.c`):** Direct MMIO register manipulation (`0xFE000000` peripheral base) and Mini-UART serial communication at `115200` baud.
- [x] **Formatted Output (`printf.c`):** Custom `printf` implementation over UART for kernel debugging.
- [x] **Exception Handling & Interrupts (`entry.S`, `irq.c`, `timer.c`):** Exception vector table (`VBAR_EL1`), GIC-400 interrupt controller setup, and ARM Generic Timer interrupts.
- [x] **Process Scheduler (`sche.c`, `fork.c`):** Preemptive multitasking, task creation (`copy_process`), and AArch64 context switching (`cpu_switch_to`).
- [ ] **User Space & System Calls:** Privilege separation (`EL1` Kernel vs `EL0` User mode) and `svc` syscall interface.
- [ ] **Virtual Memory Management:** MMU activation and 4-level page table mapping.

---

## Prerequisites

### Software
- **Cross-Compiler:** Arm GNU Toolchain (`aarch64-none-elf-gcc`)
- **Build Tools:** `make`, `binutils`
- **Serial Terminal:** `gtkterm`, `minicom`, or `screen` (at `115200` baud)
- **Emulator (Optional):** `qemu-system-aarch64` (v9.0+ for `raspi4b` support)

### Hardware Setup (Raspberry Pi 4 + CH340 USB-to-TTL)
Ensure the USB-to-TTL adapter jumper is set to **3.3V** logic level. Connect only 3 wires (do **not** connect VCC/5V):

| CH340 USB-to-TTL | Raspberry Pi 4 GPIO Header | Function |
| :--- | :--- | :--- |
| **GND** | **Pin 6** (GND) | Common Ground |
| **RXD** | **Pin 8** (GPIO 14 / TXD1) | Pi TX -> PC RX |
| **TXD** | **Pin 10** (GPIO 15 / RXD1) | PC TX -> Pi RX |

---

## Build & Run

### 1. Build the Kernel
Update `BOOTMNT` in `Makefile` to match your microSD mount path (e.g., `/media/long/system-boot`), then run:
```bash
make
```
This compiles the source files into `kernel8.img` and copies it alongside `config.txt` to the boot partition.

### 2. Boot on Raspberry Pi 4
Ensure the FAT32 boot partition of the microSD card contains:
- `start4.elf`
- `fixup4.dat`
- `bcm2711-rpi-4-b.dtb`
- `config.txt` (`enable_uart=1`, `arm_64bit=1`, `kernel=kernel8-rpi4.img`)
- `kernel8-rpi4.img`

Open a serial monitor on your host machine before powering on the Pi 4:
```bash
sudo chmod 666 /dev/ttyUSB0
gtkterm -p /dev/ttyUSB0 -s 115200
```

### 3. Run on QEMU (Optional)
```bash
qemu-system-aarch64 -M raspi4b -kernel kernel8.img -serial null -serial stdio
```

---

## References
- Sergey Matyukevich - *Raspberry Pi OS* (`s-matyukevich/raspberry-pi-os`)
- Low Level Devel - *Raspberry Pi Bare Metal Tutorial*
- Broadcom *BCM2711 ARM Peripherals Datasheet*
