# DonOS
A Toy OS made from scratch

## Guide

### Dependencies
To build and run DonOS, you will need the following tools installed on your host system (Linux/WSL recommended):

* **`make`**: Build automation tool.
* **`nasm`**: Netwide Assembler for bootloader and kernel assembly.
* **`gcc`**: GNU C Compiler (must support 32-bit cross-compilation, e.g., `gcc-multilib` on Debian/Ubuntu).
* **`binutils`**: Provides the `ld` linker with `elf_i386` support.
* **`mtools`**: Utilities to manipulate FAT12 floppy disk images (`mformat`, `mcopy`, `mmd`).
* **`qemu-system-x86`**: Emulator providing `qemu-system-i386` for testing and debugging.
* **`zip`**: Required for packaging the source code.

### Building
Compile the bootloader, stage 2, and kernel, and generate the bootable floppy image (`build/main_floppy.img`):
```bash
make
```

### Running
Launch the operating system in the QEMU emulator:
```bash
make run
```

### Debugging
Run the OS in QEMU with debugging enabled (paused at startup, logs CPU resets and interrupts to `qemu.log`):
```bash
make debug
```

### Cleaning Build Files
Remove all compiled object files, binaries, and the `build/` directory:
```bash
make clean
```
