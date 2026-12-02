# runtime/platform

| File | What it is |
|---|---|
| `platform.h` | The operating system interface the rest of the runtime uses |
| `linux.c`, `linux_int.h` | Linux: threads, preemption through signals, fibers; the header is what the `linux_*.c` parts share |
| `linux_sync.c` | Linux: clock, locks and condition variables on futex |
| `linux_fs.c` | Linux: files and file system (atomic write, rename without replace) |
| `linux_share.c` | Linux: guest pages the GPU shares (`PlatShared`): a memfd with a udmabuf the driver imports, mapped over a guest range with the write watch kept; refused with host pages larger than 4 KiB |
| `linux_mem.c` | Linux: virtual memory, write watching with userfaultfd (Linux 6.7+), fault handler; `plat_mem_poke` writes through the protection via `/proc/self/mem`. Host pages larger than the guest's 4 KiB (Apple silicon: 16 KiB; `plat_page_size`, `MKW_HOST_PAGE_KIB` to try it on a 4 KiB kernel): each gets the most permissive protection of its guest pages, a decommit zeroes the guest pages of a host page it cannot drop, and the write watch reports a host page as its guest pages, resetting only the ones a range covers whole |
| `linux_sys.c` | Linux: process, local IPC (Unix sockets), desktop, libraries, machine load (CPU, temperature, GPU) and desktop shortcut |
| `win32.c`, `win32_int.h` | Windows: threads, preemption (SuspendThread), fibers, clock, locks; the header is what the `win32_*.c` parts share |
| `win32_fs.c` | Windows: files and file system (UTF-16 paths) |
| `win32_mem.c` | Windows: virtual memory and write watching (`MEM_WRITE_WATCH`) |
| `plat_jmp.h`, `win32_jmp.c` | Non-local jumps (a guest thread's exit, a guest longjmp into a live setjmp owner): on Windows our own `plat_setjmp`/`plat_longjmp` instead of ucrtbase's, whose `longjmp` fast-failed with 0xC0000409/0xD at the first thread exit on some Windows 11 machines; glibc's on Linux |
| `win32_sys.c` | Windows: process, local IPC (named pipes), desktop and libraries |
| `win32_load.c` | Windows: machine load (CPU, PDH for temperature and GPU) and desktop shortcut |
| `win32_census.c` | Windows: the C heaps' totals and the census of committed private memory by allocation and heap block size (`MKW_PRIV_LOG`) |
| `common.c`, `fp_x86.h` | Common parts, including absolute high-resolution pacing deadlines, and x86 floating point control |
| `common.c`, `fp_x86.h` | Common parts, x86 floating point control |
| `ps5.c`, `ps5_int.h` | PS5: threads (stacks in direct memory, sized from a measurement), interruption by signal, fibers, affinity; the header is what the `ps5*.c` parts share |
| `ps5_main.c` | PS5: the title's entry (arguments and settings from `args.txt`, the log file, the splash, the exit through the shell; `--ps5-pad-test`, `--ps5-tone-test`) |
| `ps5_mem.c` | PS5: reservations, direct memory backed at the first touch per 16 KiB page, the 4 KiB guest state, faults and crashes |
| `ps5_fault_guard.c` | PS5: the early-read watch's sibling-read emulation (a faulting load, CMP or TEST decoded, its bytes read, the instruction skipped) with the code read from the title's own executable (its text cannot be read in memory), and a guarded copy; from mkw-pit-stop (MIT) |
| `ps5_frontend.c` | PS5: stand-ins for the parts of the SDL3 front end a console has no use for (keyboard, mouse, start screen) |
| `ps5_ui_stub.cpp` | PS5: the native start screen and in-game menu (`ui/shell`, `ui/pages`, `ui/overlay`, not built for the console) answered inertly: nothing wanted or drawn, no documents or textures kept, the registry's questions declined with a reason |
| `ps5_window.c` | PS5: the window back end (`gfx_wsys.h`) on the one display through RADV's `VK_KHR_display` |
| `ps5_sdl.c` (with `../ps5_sdl/SDL3/SDL.h`) | PS5: the SDL3 subset `input/input.c` and `audio/audio_mixer.c` call, on scePad and sceAudioOut |
| `ps5_vk.c` | PS5: the Vulkan entry points the runtime calls by name, each asking the linked-in RADV for its own (written by the port's generator script from RADV's `vulkan_core.h`) |
| `ps5_sync.c` | PS5: clock, locks and condition variables (`linux_sync.c` on FreeBSD's `_umtx_op`) |
| `ps5_fs.c` | PS5: files and file system (`linux_fs.c`; no `renameat2`, the temporary directory under `/data`) |
| `ps5_sys.c` | PS5: process, libraries, time zone, randomness; no desktop, clipboard, child processes or load counters |
| `ps5_compat.h` | PS5: declarations the payload SDK's headers lack for functions the console has (`pthread_getname_np`); `build.py --target ps5` includes it first in every file |
| `mkw.rc`, `mkw.manifest` | `mkw.exe`'s manifest (UTF-8 code page, from totk-pc-recomp); `build.py --target windows` |
