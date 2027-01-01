# Findings log

## 2027-01-01: KDZ unpacked (Track B2, first half)
Input: `dump/LG_KP500_V10F_06.kdz`, sha256 07ee51a4...e2e3e1, never modified. An LG firmware package, not a dump of the owner's phone.
Everything below is in `dump/unpacked/` (git-ignored). LG's DLLs were only read, never run.

Layers:
1. KDZ = CAB encrypted with RC4; key = MD5 of a string derived from the file size. Decrypted with github.com/michaelwright235/kdz_decrypt_encrypt (9dbbf74).
2. CAB holds `V10F.wdb` (firmware) plus two Windows DLLs and two text files.
3. WDB: `tools/wdb.py V10F.wdb Inf_WebDnld.dll outdir`. Worked out from Inf_WebDnld.dll.
   - Password: decimal size of Inf_WebDnld.dll (163840), each digit's ASCII + ASCII of "113841"[i % 6]. Key = MD5(password), RC4, restarted for each record.
   - u32 header length + header {total, name len, version len, 7}; records {u32 header length, u32 stored size, header {total, name len, size, flags, name}, data}; at the end an offset table and its u32 length.
   - Data = RC4 over zlib. All 5 match their stated size and Adler-32.
4. .fls/.eep/.dfat/.flb = Infineon container: `tools/fls.py file [outdir]`. Records {u32 type, u32 size incl. 12-byte header, u32}. Type 11 = memory map, 12 = payload (28-byte header, data length at +16), 19 = the same 108 KB ARM loader in every file (probably EBL).

Contents (payload bytes):
- psi_paging 5,820: first-stage loader, ARM
- slb_paging 464,756: second-stage loader, ARM, with flash translation code (`drivers\ftl\src\...`)
- fls 10,720,340 + 16,117,760: core OS. Strings: "Nucleus PLUS - Integrator ADS v. 1.13.4", "DRV_Z350_IFXBLR_35.01.00 DUALMODE SGOLD3", "LG KP500"
- CUST.dfat 115,073,024: customer disk image with FAT, includes .PXO apps
- eep 25,960: default calibration/settings, not from a real phone

Memory map (type 11; start, size):
CODE 46400000 B00000 | CODE 46F00000 1100000 | SLB 40000000 A0000 | PSI 00090000 4000 | EBL 00082000 40000 |
CALIB 56000000 | STATIC_EEP 544FC000 | DYNAMIC_EEP 54440000 | DSP 48000000 80000 | UA 47F00000 |
ROOT_DISK 18000000 | CUST_DISK 10000000 | USER_DISK 08000000

Not in the package: ROOT_DISK and USER_DISK contents, the chip's internal boot ROM, per-phone calibration.

Checks: load addresses confirmed. About 29,000 distinct pointers in the core OS land exactly on string starts at 46400000 / 46F00000, versus about 120 to 2,100 with a shifted base.
CUST disk opens as a FAT image in 7-Zip: 2,280 files. 175 .pxo apps. 7-Zip warns "Unexpected end of archive": the disk is 133,056,000 bytes and the image stops about 18.1 MB early, which matches its 18,096,128 bytes of free space. Extraction not tried yet.

## 2027-01-01: first loader (PSI) runs in an emulator (start of B3)
`python emu/psi.py` (needs `unicorn`; `--bare` = no hardware replies, `--corrupt` = damaged flash). Full register log: `emu/psi-log.txt`.
Result: 233,815 ARM instructions from entry 90040 to the jump to the second loader (SLB) at 40000010.
Checks: PSI loads the rest of itself byte-identical; SLB in RAM is byte-identical to LG's file; with one damaged sector the hand-off fails.

What LG's code does: load own pages 1-31 > watchdog > I2C writes > copy/zero memory > MMU table, TCM at FFFF0000/FFFF2000 > clocks, SDRAM > NAND + DMA > skip bad blocks > copy SLB to 40000000 > jump.
PSI header at +30: load address, its complement, entry address, "CJKT".

Hardware: 60 registers in 8 blocks (EBU, DMAC, GPIO, SCU, CGU, STM, FCDP, I2C). All 8 sit at the PMB8876 addresses in hwdb (52f2dc9). Same address does not prove same behaviour.
Waits that need a reply: FCDP+6C (state), SCU+44 bits 4 and 8, EBU+70 bit 12 (bit meanings inferred).
EBU +50..+70 is used for SDRAM setup; compare the layout with hwdb before reusing its EBU model.
I2C+8000 gets 411162, 81662, 601762: device 62h, reg 11=41, 16=08, 17=60. Probably the power chip (not confirmed).

FCDP = NAND controller at F7200000, no register documentation in hwdb. Inferred from PSI:
- +14 command word: 01xxxxxx NAND command; 01000000 = 00h and 01800030 = 30h, 0232cccc column in 16-bit words, 00pppppp page, 040004nn read nn words (84h = 528 bytes), C2000000 start/continue, C1000000 end
- +6C state: 0 idle, 1 wants next word, 2 or 4 data word ready at F7208000, 8 finished; +78 acknowledge; +3C ECC result (0 = clean)
- +2C bit 4: also transfer the 16 spare bytes. Large reads go through DMA channel 1 (F3000120..130), FCDP as flow controller
NAND layout: 2048+64 byte pages, 16-bit, 64 pages per block; sector = 512+16. Block 0: PSI, one sector per page. First good block from 1: SLB, sector 0 = header (size at +8), data from sector 4, sector 255 of each block skipped. Spare byte 5 = FF means good block.

Simulated or assumed: boot ROM behaviour, starting stack (A8000), SLB header words 0 and 4, all register replies, no bit errors, no timing.

## 2027-01-01: second loader (SLB) runs until it needs a prepared flash
`python emu/slb.py` continues from psi.py in the same emulator. Options: `--bare`, `--chip BA98`, `--fcdp ID`, `--blocks N`, `--path`, `--dis ADDR LEN`, `--mem ADDR WORDS`. Log: `emu/slb-log.txt`.
Result: 636,293 code blocks, then LG's own error stop (endless loop at 4001DB48, in the function at 4001DB28). 84 registers used, 61 not seen in the first loader.

What it does: stacks, GPIO pins > exception vectors at address 0 (so RAM is needed there) > I2C power chip > GPTU0 timer, VIC, SCU > copies its NAND driver to on-chip RAM (85F64..) > identifies the NAND > scans all 2,048 blocks for its tables > error 4.

Stalls answered:
1. RAM at 0. 2. I2C: matches hwdb I2Cv2, modelled from that. 3. STM+10: free-running timer. 4. FCDP ID at +8: accepts F00FC021 or F00FC022 only (PMB8876 has ..12, PMB8878 has ..22). 5. NAND ID from its list of 12.
Final stop, not answered: flash has no bad-block/FTL tables. A table block has spare byte 9 = 0E in sector 0 (tables read from sectors 0 and 1); block scan is in bbr_startup.c.

NAND chips listed at 8796C (ID = device,maker): 35EC 36EC 46EC 76EC 78EC A1EC B1EC BAEC F598 B198 BA98 BAAD. Three are 256 MB, 16-bit, large page: BAEC Samsung, BA98 Toshiba, BAAD Hynix. Which one the KP500 has is unknown; results are the same for all three.

FCDP, confirmed from the SLB driver (corrects the PSI notes):
- 01w000cc command, bit 23 = wait until ready; 02rcxxxx address with r row and c column cycles, raw row word follows if r>0; 03000400+n write n words; 04000400+n read n words; 05000000 read status to +28 (C0 = ready, no error)
- +2C: data size << 16, bit 2 data ECC, bit 3 spare ECC, bit 4 always set by SLB and then data comes 4 words at a time. +3C data ECC result, +40 spare ECC result, +30/34/38 sizes, +44..58 timing, F7204000 write window
- Long reads: DMA channel 3 feeds command words to +14, channel 1 moves data by linked list. Modelled but NOT exercised yet; same for write and erase.

I2C device 31h (8-bit 62h) gets 57 transfers, about 20 registers. Probably the power chip. Its registers start as 0 here; real values unknown.
SLB also contains the text "Toshiba LS030B" next to display data: probably the LCD panel.

Controls: unknown NAND ID or controller ID gives error 3 and no scan; `--bare` stalls on I2C; PSI tests still pass.
Not real: register values at reset, timer speed, interrupts (none delivered), blank flash apart from the two loaders.

Next idea: the type-19 loader in every firmware file (108 KB, runs at 00082000 by the memory map) contains the same bbr/ftl code and partition-table writing. Run it against the simulated NAND, playing LG's flashing tool, so that LG's code creates the tables and writes the firmware.

## 2027-01-01: LG's flasher prepares the simulated flash; the loader draws the LG boot logo
`python emu/flash.py psi slb` runs LG's flashing program (type-19 element, same code in all five files, loads at 00082000) against a blank simulated NAND and saves `dump/sim/nand.pkl` (private, LG data). Hardware models moved to `emu/models.py`.
Then `python emu/psi.py --nand dump/sim/nand.pkl` and `python emu/slb.py --nand dump/sim/nand.pkl --blocks 6000000` boot from it.

Packets: u16 2, u16 command, u16 length, data, u16 sum of command+length+data bytes, u16 3. Every command gets a reply with the same number.
- 204 sec-pack (800h bytes, type-15 element), 805 erase (start, end), 806 erase check, 802 set address, 804 write (reply = running 16-bit XOR, restarts at 802), 205 end-pack. Also 803 read, 809 partition config, 82 baud, 84/85 chip info, 86 settings. Error strings end in a loop at 82050.
- Order used: PSI, SLB, core, EEP; per file sec-pack, erase, write, end-pack.

Sec-pack: 30C partition table, 28 entries of 9 words from 310: region id, first block, end block, count, spare-area first, spare-area end, type, flags, extra; 70C load addresses; 780 load map (address, room, length, 0).
Flash map (blocks of 128 KB, 800h = 256 MB, so a 256 MB chip): 0 PSI | 1-8 SLB (id 10) | 9-52D one area shared by 1 (core, 46400000), 3 (CUST disk, 10000000), B, 29, 2A, 2B, 11 | 54E-7A1 area with 2, 4, 5, 7, 8, A, C | 7CC-7E4 id 9 | 7E7-7E9 id 30 | 7F7-7FA ids 6 (EEP, 544FC000) and 12. Flag bit 4 = an 80h-byte copy of the load map is written in front (that is the SLB header guessed earlier; the guess at +8 = length was right).

Flash tags LG wrote in spare byte 9 of each block: 00 PSI, 10 SLB, 0E table, 09 region 9.
LCD: two panel types, chosen by a GPIO pin (F43001B8 area); pin reads 0 here. Panel setup logged by slb.py. Draw routine 400021FC(panel, x0, y0, x1, y1, pixels, picture flag), RGB565 to F7108000. Result: `shots/slb-screen.png`, black with the LG logo and www.lgmobile.com.
Corrected: the DIF "stall" at +A8 was the send-queue level, not a stall; psi.py's detector now ignores reads with a write in between.
Not real: cable, ECC, bad blocks, timing, interrupts, panel registers (picture position comes from LG's draw arguments).

## The core system runs: our own ARM926 emulator in C (`emu/core/`)
State on 2027-01-01. LG's core OS (Nucleus RTOS) boots, turns on its MMU, mounts the flash, starts its tasks, pages code in from flash on demand and then idles in WFI. No LG error report is raised any more. **No picture from the core yet** (0 LCD frames); the only real screen so far is the loader's logo.

Why C: Python/Unicorn was too slow and cannot deliver guest interrupts or page faults. Compiler: `pip install ziglang` (`python -m ziglang cc`), which can also target WebAssembly later. Speed 60-170 million instructions/s.

**Files**
- `cpu.c/.h` ARM926EJ-S interpreter (ARM, Thumb, MMU, exceptions). `difftest.c/.py` compares random single instructions with Unicorn: 29,482 agree, 0 unexplained differences. Not covered by that test: unaligned words (the reference lacks the ARM926 rotate), PC operands, base-in-list and `^` block transfers, CP15, exceptions.
- `soc.c/.h` chip and events, `periph.h` register replies, `main.c` runner, `build.sh` builds `dump/sim/core.exe`.
- `mkstate.py` turns the hand-off pickle into `dump/sim/state.bin`. `go.sh MS [opts]` runs and prints LG's error reports; `see.sh` also disassembles the stopping point; `disa.py DUMP a|t START END` disassembles a `-dump` file.
- Options: `-t ADDR[:n]` log calls, `-m ADDR WORDS`, `-ring N`, `-log FILE` all registers touched, `-dump FILE`, `-fb FILE`, `-i2c -dsp -lcd`.

**Rebuild from nothing**
1. `python emu/flash.py psi slb fls eep --out dump/sim/full.pkl` (6 min, full core firmware on simulated flash)
2. `python emu/slb.py --nand dump/sim/full.pkl --blocks 30000000 --save dump/sim/handoff.pkl` (45 s). Hand-off reached at 4640112C; core part A in RAM is identical to LG's file. Part B (46F00000) is not loaded: it is the demand-paged part.
3. `python -I emu/core/mkstate.py dump/sim/handoff.pkl dump/sim/state.bin`, `sh emu/core/build.sh`, `sh emu/core/go.sh 6000`

**Replies the core needed, in order** (PMB8877 facts not in hwdb are marked *)
- F45000C8 bits 13/14/15 = three PLLs locked*. F4400044: write 1, wait for bit 4*.
- EBU F0000058: set bit 12 -> wait bit 11, set bit 10 -> wait bit 9*. F0000070: set bit 14 -> wait bit 12*.
- RTC F4700014 bit 15 = access possible.
- DSP F6001000 = 0x901 or 0x902 (idle/boot id; picks a patch table, we say 0x902). Flags: +1C set, +20 clear, +24 status; SCU F4400030 bit n rings bell n, DSP clears flag n. Boot commands at F6001004: 0/1 load block, 2 start. The DSP itself is NOT emulated, only acknowledged.
- TPU F6400014 bit 16 = RF serial busy, must read 0.

**Addresses in the core**
- Fatal error: 469E3968 (r0 code, r1 line, r2 source file); asserts 4654D6B0, 4695D18C, 5B28. After a fatal error it reads 9000000C on purpose.
- Nucleus: current thread FFFF2408, execute task FFFF2404, scheduler FFFF01B4, idle WFI at 6388/63A8, error-tagged init at 4661C8E0. Code from 46E36538 is copied to 13AC8, 46E3707C to 1460C.
- Vectors at FFFF0000; IRQ entry FFFF0A60 reads F280000C (number, priority 16-19, mask 24-27), dispatches through FFFF2008[irq]; that table holds one common handler FFFF0AD8. The real handler comes from byte map 40232F28[irq] -> pointer table 40232FD4. Abort handlers 46839570 (data), 46839670 (fetch) do the paging. VIC priority setter 469FB120(irq, prio).
- FFFF0B10 acknowledges F49000FC.

**Open now**
- Interrupt numbers of PMB8877 differ from PMB8876 for some timers: priorities set for 74, 79, 82, 84, 95, 98, 105, 112-115, but enabled requests are F40000F0, F40000E4, F49000F4, F4A000F8, F47000F0, F4D000F0/F4/FC, F44000F4/F8/FC. Match each registered handler to the register it acknowledges. Until then timers never fire and the phone stays idle.
- GPTU timers, CAPCOM and TPU frame timer do not count yet. Touch (ADC or I2C) not looked at.
- The CUST disk (115 MB `dfat`, probably holding the UI files) is not on the simulated flash yet.

### Update: the phone software boots to the idle (home screen) manager
- Fast flasher: `python emu/core/mkebl.py psi slb fls eep dfat`, `sh emu/core/build.py`, `dump/sim/ebl.exe dump/sim/ebl.state dump/sim/packets.bin dump/sim/full.nand`. 50 s for everything including the CUST disk; for psi+slb+fls+eep the flash is byte-identical to the one from `flash.py` (6 min). `go.sh` now loads `full.nand` over the state's flash.
- The FCDP (flash) "done" interrupt is 148. Writing the next command word must first drop the line.
- Without the CUST disk, PalFlex finds no config file, NvDB asks for an unknown setting, PalFS_BackupRecord's 124 KB stack table overflows the MMI_WISE stack and everything collapses. With the disk this does not happen.
- At about 11 s phone time `[IDLEMGR] memory free` is logged from a module loaded at 45C80000; MMI_WISE then waits for messages.
- main.c options: `-w ADDR` memory watch, `-ab N` aborts shown, `-abp N` print path at abort N, `-nand FILE`. `stk.py DUMP START END` lists return addresses on a stack.
- The boot does not stop by accident: the phone sits in LG's CHARGING screen mode (PwrOn.pxo, view 6). Chain: startup cause 4 (table 46AC4914, bitmap byte 41E43D16; bit 0 = cause 0Bh, bit 1 = cause 4) → word 40135BB0 (bit 3 = normal, bit 2 = charging, bit 1 = other) → PhoneMngr byte 426EA437 (2 = charging) → event 1A5E0 with 13882 (charging) instead of 13880 (normal start).
- `-say ADDR` formats LG's own log calls: 46591C6C, 46515178, 46578C6C, 4664EBAE. `-cov FILE` lists executed code. `xref.py`, `fun.py`, `stk.py` find callers.

### Old "resume here" list (all done since, see the end of this file)
State: LG's core, Nucleus tasks and UI start; no LG error reports up to 60 s of phone time. NO picture yet: the LCD controller model has received 0 frames from the core, nothing can be touched.
This section replaces the older "Open now" list where they disagree (timers, flash interrupt and CUST disk are done).

Next step, in order:
1. Make the phone start normally instead of in charging mode. The handler at 464424F8 sets startup bit 1 (cause 4) on message 21004F. It sets bit 0 (cause 0Bh, which has bit 3 = normal) on message 210052. Inferred, not proven: bit 0 = power key, bit 1 = charger. Find who sends these two (computed from the code at 46442528, not yet confirmed by a search) and which power chip register (I2C device 31h, registers 00, 05, 06 read as 0 at boot) or pin they look at; then answer "power key pressed, no charger".
   Shortcut to test the idea first: force word 40135BB0 to 8 after 2127 ms, or byte 426EA437 to 1 after 10903 ms.
2. Check that event 1A5E0 then carries 13880, and whether pixels arrive (`lcd frames` in the runner output, `-fb FILE` = raw RGB565 240x400).
3. If still no picture: display transfers end in 46930B50 / 46944568 (writes to F7108000, interrupt 156). The display task `gddsdl` waits for messages. Display setup itself ran (46944328 at 2070 and 2128 ms).
4. Then touch input, a live window, later the browser (WASM) build.
Seen but not looked into: "RecMngr.bin file creation fail" at 6.15 s.

Quick start (Git Bash, project folder; needs Python packages ziglang, numpy, capstone):
- `sh emu/core/build.sh`, then `sh emu/core/go.sh 12000 -say 46591c6c -say 46578c6c -t 46555162:400 -dump dump/sim/m.bin` (about 15 s; 46555162 = UI events, r1 = type, r2/r3 = parameters)
- Tools that take the dump: `disa.py DUMP a|t START END`, `tasks.py DUMP`, `xref.py DUMP ADDR`, `fun.py DUMP ADDR LEVELS [-t]`, `stk.py DUMP START END`
- Needed files, all in `dump/sim/` (private): `state.bin`, `full.nand`; rebuild steps are above.

### Update: real power-key start (no memory poking)
- Startup reasons: 210052 = alarm clock (RTC), 21004F = charger (CHR), 210045 = power key (KEY, cause 6), 210055 = test, 210054 = accessory. No reason at all = the phone switches itself off.
- Charger pin: GPIO F43000A0 bit 9, high = nothing plugged in. Power key: byte SRAM 8004 = 1 or 5, left there by the boot stage (our direct start never ran it, so `soc_load` writes it).
- The absent Bluetooth chip's serial input (DMA source F1008004) used to "complete" endlessly; now it stays silent.
- `-poke MS ADDR VALUE` forces a word; `ran.sh` = disassembly with * on code that ran; `climb.py DUMP ADDR N` = callers, marked RAN.
- PwrOn then starts UsimMngr, which waits for event 0C80 with 82DD/82DE (SIM status).
- Save states: `-save FILE` at the end of a run, `-from FILE` to continue (checked: identical memory and logs, 21 s becomes 2 s). `dump/sim/s9.sav` = 9.0 s, interface just initialised. `-call MS ADDR R0 R1 R2 R3` runs one of the phone's own functions; `-task TASK FROM TO FILE` traces one task's path.
- No-SIM path: modem should call `UtaSimInfoIndCb` 464fe317(ptr to 0x28 bytes); byte 0: 2 = no card, 3 = card ok, 5 = card error (handler 465b284a; after 1000 ms sends UI event 2AF8 with status 5 / 3). The modem never calls it yet, because the SIM task never powers the SIM interface. Driver callback 4647a0ed (-> 1F0007) alone does not help.
- **SOLVED: modem timers.** CAPCOM0 (F4000000) T1 (+48) is a 16-bit counter at 4096 Hz with CC4 (+60) as alarm (request F40000E4); it drives every SDL timer, including the interface's 50 ms WISE_TIMER. Now emulated in soc.c (`cc_*`). Result: the phone calls `UtaSimInfoIndCb` itself at 9792 ms ("no card"), WISE timers run, PwrOn goes on to the power-on animation at 11853 ms. Save state: `dump/sim/s12.sav` (format KP5SAV2; s9.sav is outdated).
- The "RESUME HERE" guess that bit 0 is the power key was wrong: bit 0 is the alarm clock. Framebuffer: GDI struct 41e992c0, pixels 41ca4348, 240x400 RGB565; refresh 465a0176 -> 4670c420 -> display driver.
- **FIRST PICTURE (2027-01-01)**: power-on animation plays from 12.3 s, LG logo from 14.4 s (`dump/sim/first_pictures.png`, read straight from the framebuffer; the LCD controller itself still gets 0 frames). At 17147 ms the phone crashes: "Flash Erase Fail When RecMngr.bin File Open" -> fatal abort 469e3968.
- **SOLVED: crash at 17 s.** Drive F: (writable) was formatted but had no folders; on real phones LG's factory tools create them. `emu/core/folders.txt` (154 folders named in the firmware) were created by the phone's own mkdir (469e3494) with `-calls 6000 469e3494 emu/core/folders.txt -outnand dump/sim/phone.nand`; `go.sh` now uses `phone.nand`. File system requests: 469eb6d0(.., n), n = 6 mkdir, 9 open, 26 format.
- New tools: `who.py DUMP ADDR LEVELS` (all callers, ARM and Thumb), `shot.py DUMP OUT.png` (screen picture), `-call MS ADDR :text ...`.
- **BOOT COMPLETE (2027-01-01)**: at about 24 s the phone shows "Touchpad calibration - Tap centre of the cross" (first-start screen) and redraws it forever. Save state `dump/sim/s32.sav`, picture `dump/sim/shot.png`. Lesson: `F:/LGAPP/Media/Java/version` must NOT exist as a folder (it is a file; missing = Java apps get installed on first start; a folder there crashes the phone at 19 s). folders.txt now has 136 folders.
- NEXT: touch input.
- **TOUCH WORKS (2027-01-01).** LG's driver `key_ts.c` (HISR 467b0ecc, interrupt 467b11b4 = line 53 / F44000F4). Chip answers like a TSC2007 at I2C 48h: command C0 = X, D0 = Y, 12 bits. Pen pin is GPIO 35h = F43001B4, bit 9 low = down. Default calibration at 4012777c+0C: X 3700..260, Y 3820..265 (x = (3700-raw)*100/1433). Sampled every ~65 ms. 4646e97c(x,y,kind) reports to the UI: event 6F, r2 0 down / 1 up, r3 = y<<16|x. Test: `-tap MS X Y HOLD_MS`; tap 120,200 arrived as 120,200.
- **HOME SCREEN (2027-01-01).** Real firmware, touched live: 5 calibration crosses (120,200 / 20,20 / 20,380 / 220,380 / 220,20), twice, then Yes > Saved > idle screen with petals wallpaper, clock, dock, "No SIM card inserted". Save state: `dump/sim/home.sav` (made with phone.nand).
- **Live window**: `python emu/phone.py`, open http://127.0.0.1:8500 (also in `.claude/launch.json` as kp500). `emu/phone.py` starts `core.exe -live LOG`; pictures leave on stdout, touches enter on stdin; Save button writes `dump/sim/my.sav`, which is used at the next start. Log: `dump/sim/live.txt`. Runs at about 100% of real speed on this PC.
- **SOLVED: crash after 165 s.** The 26 MHz clock F4B00010 is 32 bits and wraps at 165.19 s; F4B0002C must give the upper half captured at the last read. Was always 0, LG's cpu_load.c asserted.
- **Calendar clock** F4700000 now ticks (T14 = 4096 Hz, CNT = sec/min/hour/day fields reloading from REL, interrupt F47000F0). Date is still 01/01/2009 00:00 at first start.
- **Buttons** (keypad F4D00000, +18/+1C bits low = pressed, press IRQ +F0, release +FC; table 46a6c158). Positions: 3 camera, 5 lock, 19 and 27 volume, 21 running apps, 22 End/power, 29 call, 39 also opens the dialler (probably C). Test: `-key MS POSITION HOLD_MS`.
- **Headset pin** F43000F4 bit 9 high = nothing plugged in (acc.c, 467ae938 debounces; interrupt F41000D8). `-irq MS F41000D8` makes an old save state look again. `dump/sim/home2.sav` = home screen without headset icon.
- phone.py runs its own copy (`phone_core.exe`), so the emulator can be rebuilt while it runs.
- LG assert function: 469e3968 (code, line, file name). After it: read of 9000000c.
- **SOUND WORKS (2027-01-01).** Pressing volume on the home screen previews the ring tone; recording `dump/sim/first-sound.wav`. How it goes:
  - ARM -> signal processor: 46a0ab60(command, words, data) copies to F600100A (command) + F600100C.. and rings bell F4400030. `emu/core/dspcmd.py DUMP` lists all senders (names of the source files come out approximate). `-dsp` prints each command.
  - Command 2D = PCM stream (aud_pcm_playback.c, 46841018): word 0 = 1 start / 2 buffer filled / 0 stop; 1 = frames; 2 = rate code (0..8 = 8, 11.025, 12, 16, 22.05, 24, 32, 44.1, 48 kHz); 3 = 0 mono / 2 stereo. Samples lie at F600224C (pointer 40344334), 16 bit, 276 stereo frames a time at 44.1 kHz.
  - After start and after each buffer the signal processor must ask for the next one: request F4400414 = interrupt 62 (AUD_TEAK_INT6). Lines 59..64 are F4400408..F440041C; I had them on F44000D8.. by mistake. Others: INT4 = 408, INT5 (midi) = 410, INT7 = 418.
  - `-pcm FILE` records, `sound.py FILE OUT.wav` converts. Live: packet 'A' (44.1 kHz stereo) -> `/sound` -> Web Audio. `emu/listen.py PORT SECONDS OUT.wav [inputs]` tests a live phone; `PHONE_PORT=8501 python emu/phone.py STATE` runs a second, separate one. Live and offline recordings are identical sample for sample.
  - Volume inside a menu makes no sound, on the home screen it does. The phone goes to sleep by itself; the first press then only wakes it. End's release is always reported about 1 s late by the firmware (also with long holds).
  - NOT done: midi synthesiser (command 2C / interrupt 61), tones (command 0E, 14), volume and equaliser commands (11, 1A, 34..) are ignored, so sound always leaves at full level; microphone.
  - `build.sh` now makes two programs: `core.exe` (hooks, for investigating) and `fast.exe` (no hooks, 1.5x faster, identical behaviour), which the live window uses. Consequence: `live.txt` no longer holds the firmware's own log lines.
  - Old saves work: the live start raises F41000D8 once so the phone looks at the headset pin again. `my.before-sound.sav` = the save from before this change.

## Lights, colours, frame, speed (1 January 2027)
**Lights.** `464f84ee(light, level, 0)` sets a light. Light 0 = screen (level in RAM 4013a514: 10 awake, 3 dim or lock screen, 0 asleep). Light 1 = key lamps: GPIO 9Dh = F43001BC bit 9, 1 = on. Light 2 is an empty stub. The service manual (key board, LD101-LD103) has three identical white LEDs on that one line, so the End key's orange lamp has no switch of its own: it is a white LED behind a tinted window and goes on and off with the keys (the tint is inferred from photos plus parts list). On the lock screen the firmware keeps the key lamps off and the screen at 3. Live window: packet 'L' (keys, screen level) -> header X-Lights.

**Frame.** Measured from a front-on product photo, in millimetres on 55.4 x 106.5 with a 39.2 x 65.3 screen; see `emu/phone.html`. Front keys: Call 29, Multitasking 21, End 22. Left: volume up 19, down 27. Right: lock 5 (upper), camera 3 (lower). No clear key on the real phone, so position 39 is gone from the page.
Official colours: Black, Vandyke Brown, Anodizing Silver, Elegant Gold, Delicious White (blue sides), Pink (grey sides). Also seen in product photos: black with red sides, black and gold limited edition. Vandyke Brown's exact tone is a guess, no good photo found.

**Speed.** `mkops.py` writes `ops.h` (one function per instruction shape, each starts the next by tail call, preserve_none). Code page cache in the TLB style. Same run: 3.6 s -> 2.6 s, memory byte-identical. Three firmware loops run natively (`hle_*` in cpu.c): 475cb500 four-pixel blend, 46faec4c RGB565 to 32 bit, 47603604 text compare. `-hletest 41ca4000` compares them with LG's code on 6000 random cases (0 wrong), `-nohle` switches them off. Opening the menu: 26% fewer instructions.
The live window picks the phone's clock itself, 83 to 250 MHz, by how far phone time lags behind real time. Menu opening in real time: about 1.9-2.3 s before, mostly 1.3-1.8 s now.
Tools: `bench.sh EXE..` (speed and memory fingerprint), `feel.py EXE` (real menu times), `prof.py` with -DPROF (firmware hot spots), `hprof.h` with -DHPROF -g -lwinmm -ldbghelp (emulator hot spots). Tried without gain: -mcpu=native, -O2. Next real step would be translating blocks to PC code (JIT), which is also what a browser-only WASM build would want.

## Setup in one command, Prism page, restart (2027-01-01)
- `setup_phone.py` does everything from the KDZ to the home screen. The calibration looks at the screen: it taps the cross without a red dot, then Yes (58,286). Fixed times lost a tap now and then.
- Restart = the live emulator loads `boot.sav` (the state at power-on) but keeps the flash as it is (`soc_keep`), so what the phone stored stays. The black first 11.5 s of the start run as fast as the computer can.
- The page uses the Prism kit, copied to `emu/kit`. The phone frames have no LG logo. Screenshots are drawn in the page: the canvas itself, or the SVG with the canvas on it.
- `emu/core/main.c` compiles for x86_64-linux-gnu and aarch64-macos (`ZIG_TARGET`), but has only been run on Windows.
- `.gitignore` leaves out everything that isn't named in it. Track A (`app`, `shim`, `test`, `setup.sh`, `out`) is not in the public part, as it is built on LG's files.
- Tested from an empty folder with only the public files and the KDZ: 282 s from `setup_phone.py` to the home screen; `state.bin` came out identical.
- The camera is not emulated and won't be: opening it hangs the phone on a striped "Loading" picture, and End does nothing. Restart gets out of it.

## SIM, network, calls, messages, memory card, battery (2027-01-01)
The radio side is not emulated. The phone's requests to its modem software are trapped and answered natively, and the real callbacks are called (`emu/core/ctl.h`, `calls.h`). Live commands: `do sim NAME|NUMBER`, `do sim -`, `signal`, `battery`, `call`, `hangup`, `answer`, `sms HEX`, `sd FILE`, `sd -`, `info`. Packet 'E' tells the window what happened.
- SIM: reader F6100000, interrupts 128-131; `sim.h` is a small virtual card. The carrier name is EF_SPN with display byte 0. It is read only at the start: taking the card out live shows "SIM Card removed. Turn on after inserting SIM", and putting one in live gives "Inactive USIM". So the window always restarts for it.
- Registration is reported from 16 s of phone time on. The phone lowers the bars by one per report, hence the repeats.
- Calls: table 41d741dc (10 x 45h: index, modem id, state). Traps 465d5638 dial, 465d5764 answer, 46603320 hang up, 466033c4 hold, 465d57ec swap, 465d57a8 retrieve, 465d586e join, 465d582a split, 465d58ec/5974 tones. Callbacks are Thumb (address | 1), otherwise a task dies. Names and arguments are in `calls.h`.
- Messages: 466b5d94 send, 46595959 arrive, 46595545 result. `emu/sms.py` does the air format both ways (7 bit and Unicode, long ones in parts); run it for a self-check.
- Memory card: PL180 at F7301000, interrupt 152, change interrupt F44000B8, switch pin F43001E0 bit 9 (low = card in). The phone reads the pin three times, 20 ms apart. `emu/fat.py` makes the image; the phone reads and writes it. Add Files in the window takes the card out, writes with `fat.py`, and puts it back in, so the phone reads it anew. In the Polish menus: Rozrywka, Moje pliki, Karta pamięci. Checked: JPEG with accents in its name, WAV (opens in the player), TXT, a 30 MB file.
- Battery: message 2F44h, level at +0Ch: 5 full, 4, 3, 2 empty, 1 and 0 "Low battery".
- Tested on the Polish phone in the window: SIM, name, Polish text, 285-character text in two parts, call declined, answered, second call with the first on hold, hang up, signal, battery, card, save and load with both cards. On the English one: sending, outgoing call picked up, ended by either side. NOT tested: joining calls, transfer, key tones in a call, sending long or accented texts from the phone. No voice in calls.
- Linux and macOS builds were not repeated after this change.
