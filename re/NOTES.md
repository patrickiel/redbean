# PODxt 3.01 firmware: first-pass map

Source: your `PODxt_3_01.xtf` → `firmware/extracted/20_data.raw` (1 MB flash image, made by `tools/setup_firmware.py`; not in the repository).

| flash | dinf type | contents |
|---|---|---|
| 0x00000–0x04000 | 4 | 32-bit big-endian tables (vector-like: many `0001BA7E`), boot area |
| 0x04000–0x08000 | 1 | 2 × settings blocks (the edit buffer kept for power-up), 16-bit words (strings as `00 'P' 00 'l'`) |
| 0x08000–0x10000 | 0 | sparse config |
| 0x10000–0x1C000 | 0 | 16-bit tables (header `0000 5F10 10CD 11D0 0000 C000 ...`) |
| 0x20000–0x30008 | 0 | **8051 host program**: 8-byte header (`0000 79C4 3205 FE1D`, checksum?), then 64 KB of code at 0x20008 = code address 0. Reset `LJMP A395`. |
| 0x30000–0x86000 | 3 | **DSP modules**: table at 0x30000 of 486 × {u32 type<<24\|id, u32 addr}; addr 0x0101xxxx ↔ flash 0x20000 + (addr − 0x01000000). Blobs are high entropy (encrypted or compressed, not zlib). Model names (16-bit chars) at 0x31000. |
| 0x90000–0xE0000 | 4 | empty (model packs) |
| 0xE0000–0x100000 | 2 | presets (`Plexi Lead` ...): two 64 KB banks, one live (see Flash writes) |

## 8051 host (re/host8051.bin, re/host8051.asm: made by tools/setup_firmware.py from your .xtf)
- Dallas-style 8051: dual DPTR (0x84–0x86), CKCON 0x8E, EIE 0xE8 / EIP 0xF8; also writes SFRs 0x8F, 0xA2, 0xA6, 0xB7, 0xF7 (unknown).
- XDATA 0x0000–0x7FFF RAM. Memory-mapped I/O at 0xC000–0xC00B:
  - 0xC008/0xC009 and 0xC00A/0xC00B: **LCD, two SED1520-type controllers** (command/data), 61 columns × 4 pages each → 122 × 32 pixels.
    Commands seen: 0xB8|page, 0xC0 start line, 0xAF on.
  - 0xC002: byte stream out, framed `F0 ... F7`, written after waiting for P3.5 high (114 polls of P3.5). Link to another processor?
  - 0xC000: control (written with idata 0x27), 0xC004 read in the timer 0 ISR, 0xC006 read constantly (front-panel scan?).
- Boots and runs in the box4 MCS-51 core (sim/trace.cpp) with all I/O stubbed: it never reads flash, so it cannot be what
  loads the DSP. Open question: which processor owns the flash and decodes the DSP modules (the type-4 boot area?).

## DSP = Analog Devices SHARC (ADSP-21065L, 60 MHz)
- The POD XT Pro service manual describes a SHARC DSP plus a separate host MCU, and a forum spec quotes "POD XT DSP: 60 MHz, 180 MFLOPS".
  Both match the ADSP-21065L.
- Flash 0x10000–0x1C000 is **SHARC 48-bit code**, big-endian, 6 bytes per instruction, aligned at 0x10002 + 6k.
  - 255 `RTS` (0x0A3E00000000) and about 345 `CALL` (0x06BE…) opcodes; none outside this range.
  - Likely the DSP kernel that loads the module table at 0x30000.
- So the PODxt is 8051 host (LCD, panel, C002 link) + SHARC DSP (audio). The C002 `F0 … F7` frames are probably host→DSP messages.
- Emulation base: MAME `src/devices/cpu/sharc` (BSD-3-Clause, ADSP-2106x interpreter + disassembler).

## SHARC kernel image (flash 0x10000)
- Header: u32 length in 16-bit words (0x5F10), u32 checksum (0x10CD11D0).
- Then sections `{u32 addr, u32 count, u16 tag}` + data; tag 2 = 32-bit DM words, tag 1 = 16-bit words, tag 3 = 48-bit PM words.
  The list ends with addr 0xFFFFFFFF.

  | addr | count | tag | what |
  |---|---|---|---|
  | DM 0xC000 | 0x29E | 2 | data |
  | 0x1A900 | 0x15CE | 1 | 16-bit data |
  | PM 0x8000 | 0x80 | 3 | interrupt vector table (reset at 0x8005: `JUMP 0x823A`; unused vectors are `RTI`) |
  | PM 0x8080 | 0x1626 | 3 | kernel code |

- DSP address map: flash at 0x01000000, 16-bit wide and word-addressed (DSP address A ↔ flash byte (A−0x01000000)×2).
  AMD program commands at 0x555/0x2AA. SDRAM at 0x02000000 (1M words, cleared at init). Host link: `F0…F7` messages
  through a ring buffer at 0x1A900.

## DSP modules (flash 0x30000 = DSP 0x01018000)
- Format and decoding: in the private notes (re/NOTES.private.md, kept out of the repository).

## Emulation status (sim/)
- `sim/sharc/`: ADSP-21065L core. MAME's ADSP-2106x interpreter (sharcops/compute/dma, BSD-3), plus:
  - our glue `sharc_core.cpp` (21065L memory map: IOP 0x00–0xFF, block 0 0x8000, block 1 0xC000, short words 0x10000/0x18000,
    external through callbacks; vectors at 0x8000 + 4·bit);
  - `compute_mul_generic` (MAME only had 7 multiplier ops).
  - speed (`sharcfast.hxx`, `run_simple()` in `sharc_core.cpp`): each block 0 word is a cell {word, handler}. A handler is
    chosen on the word's first execution (`decode_fast`) and reset by any write to the cell. The common forms have
    handlers specialised at compile time on direction and compute kind; the float multiply/add forms on data registers and
    internal RAM have "leaf" handlers that check first (NaN, infinity, denormal, address outside RAM, watched address) and
    otherwise hand the untouched instruction to its `sharcop_*` handler, which defines the result. Instructions that only
    move or compute data are marked simple (`PM_SIMPLE`, bit 63 of the cell's word) and run in `run_simple()`, which makes
    run()'s per-instruction checks (interrupts, pipeline, delayed MODE1, idle) once per run and handles counter-loop ends
    in place. Output is bit-identical to the plain interpreter; about 1.75x its speed.
  - a handler gets its cell, not the pc: at a loop end the pc is already the loop's top when the instruction executes.
- `sim/poddsp.{h,cpp}`: DSP board. Kernel loaded from the flash sections, reset at 0x8004, 1536 cycles per frame.
  - SPORT DMA: chain pointers 0x63 (SPORT0 RX, ping-pong, PCI → IRQ bit 10), 0x53 (TX0), 0x6B, 0x7B; TCB at cp+0x8000 (II, IM, C, CP).
    The live II register (CP−3) must be readable: the audio ISR uses IOP 0x60 to pick the half-buffer.
  - SRCTL bit 30 reports RX full once enabled (the boot waits on it).
  - Vectors: 0x8010 → 0x9338 (bit 4), 0x8020 → 0x80CD (bit 8, IRQ0 = host byte at 0x00200000), 0x8028 → 0x90F5 (bit 10, audio).
    The audio ISR runs the processing list at DM 0x1B7B8.
- Host link (verified):
  - 8051 writes C002 (waits for P3.5 = latch free) → DSP IRQ0, which reads 0x00200000.
  - DSP waits for FLAG1, writes 0x00200000 → 8051 INT1 (vector 0x13 → DB8A), which reads C002.
  - C004 + INT0 (6DDE) is MIDI input, not the DSP.
- `sim/podxt_run.cpp` (8051 + DSP): boot handshake `F0 63 F7` / `F0 55 59 F7` → `F0 54 59 06 F7`; status queries 55/57/5F;
  flash reads `F0 6E <addr> F7` + `F0 6F 3D F7` → `F0 6D 3D <data> F7`. The LCD draws the signal-chain screen around 6 s.
  - The DSP's module decrypt routine runs.
  - Audio: about −25 dB pass-through at boot, then silent once the host takes over.
  - Next: front-panel model (C006 read and write, P3.4, P1.x), check what the 0x6E reads target, find why output stays muted.

## Running the whole unit (sim/podmachine)
- The host CPU is a **Philips 80C51MX** part: the firmware uses its A5-prefixed universal-pointer instructions
  (EMOV A,@PRi+d = A5 48+4i+d, EMOV @PRi+d,A = A5 58+4i+d, ADD PRi,#1..4 = A5 68+4i+d, d=0 means 4). PR0 = R3:R2:R1
  (Keil generic pointers: R3 0x80+ code, 0x7F internal RAM/EDATA, 0x00 XDATA). Without them every string reads garbage.
  Source: Philips "51MX Architecture Reference" (keil.com/dd/docs/datashts/philips/51mx_arch_ism.pdf).
- C004 / INT0 is the USB chip, not a MIDI UART: packets are a header byte (bit 7 set, not 0x8F), 0x20 | (n-1), then n
  MIDI bytes. CCs and program changes sent this way work (CC 13 Drive, 17 Chan Vol, 18 Reverb, PC changes preset).
- DSP IOSTAT (IOP 0x2F) bit 6 (FLAG10 input) must read high, or the kernel keeps the output gain ramped to 0 (0x95D7).
- The kernel main loop (PM 0x826F) busy-polls the host ring; the emulator skips the rest of a slice there when idle.
- The 8051 fetches 13 full-screen bitmaps from flash 0x8000 + 0x200 n through the DSP (6E/6F 3D -> 6D 3D, 16-bit words
  packed 6+6+4 bits): boot and status screens.

## Front panel (8051, C006)
- Buttons: DA01 reads C006 twice with P1.3 low (SAVE, COMP, STOMP, MOD, DELAY, CAB/AIR, TUNER on bits 0..6) and P1.4 low
  (EDIT, soft 1..4, TAP on bits 0..5), active low, into a 13-bit word; B832 maps it to a button code through a Keil
  switch table (codes 0..12 follow the factory test list at 0x7E54: CHAN A-D, EDIT, SAVE, TUNER, TAP, COMP, STOMP, MOD,
  DELAY, CAB/AIR; some two-button combinations have their own codes).
- Encoders: with neither row selected, C006 gives four quadrature encoders on bit pairs 0/1 (AMP MODELS), 2/3 (SELECT),
  4/5 (EFFECT TWEAK), 6/7 (EFFECTS), sampled by the timer 0 ISR into a buffer that 5923 decodes. Rest = both lines high;
  11 -> 10 -> 00 -> 01 -> 11 (b1b0) is one detent clockwise (Select: 1A -> 1B), the reverse counter-clockwise
  (Select: 1A -> Manual Mode).
- LEDs: the timer 0 ISR writes iram 72h & 73h to C006: bit 1 DELAY, 2 MOD, 3 STOMP, 4 COMP, 5 CAB/AIR, 6 TUNER, 7 SAVE.
  The TAP LED is P1.7, pulse-width modulated (iram 14h = brightness 0..16).
- The pots (Drive ... Reverb) are not on this bus; in the plugin they reach the firmware as their MIDI CCs.

## SHARC core additions
- MAME lacks TRUNC (ALU 0xCD/0xDD), fixed (Rx+Ry)/2 (0x09), RND, MANT, and the fixed-point multifunction forms
  (0x06, 0x08-0x0A, 0x0C-0x0E, 0x10-0x12, 0x14-0x16). The tuner needs TRUNC (PM 0x9000); added in sim/sharc.

## Second SFR bank (A5 prefix + direct operand)
- An A5 prefix before an instruction with a direct SFR operand (MOV/ORL/ANL/CLR/SETB ...) addresses a second SFR bank,
  not the normal one (ignoring the prefix wrote SP, PCON, TH0 and DPTR1). The firmware's serial transmitter lives there:
  alt 81h = transmit data, alt 80h bit 1 = transmit done; interrupt vector 0x43 (enable E8h.2) drains the 256-byte queue
  at XDATA 1500h (write index 1Dh, read index 1Bh, busy 2Bh.0). Without "transmit done" the queue fills on the first
  few edits and the main loop spins at E6D2 forever.
- The standard UART (SBUF) transmit interrupt is its own vector 0x3B (enable E8h.1); receive stays on 0x23. Its queue
  sits at XDATA via C6AE (indexes 0Eh/0Bh, busy 2Ah.2) and hangs the main loop at DC32 if TI never comes.
- AUXR1 (A2h) bit 0 is DPS: timer 1's ISR (AAAA) brackets its queue writes with INC A2h to use the second DPTR. Without
  it the ISR clobbers DPTR mid-send (e.g. "F0 1A F7" instead of "F0 55 1A F7") and the 8051 waits for a DSP reply forever.

## Flash writes (SAVE, the edit buffer)
- The chip behaves as an AMD Am29LV800**BB** (bottom boot, 16-bit): sectors 16, 8, 8, 32 KB, then 64 KB. The two 8 KB
  sectors are the settings blocks, the last two 64 KB sectors the preset banks. Unlock `AA@555 55@2AA`, then `A0`
  (program), `80 … 30` (sector erase), `20` (unlock bypass: `A0` + data per word, `90 00` to leave), `B0`/`30` (erase
  suspend/resume). Completion by data polling (read until the word matches).
- Timer 0 (MODE2 0x1A0 at PM 0x8263: TIMEN0, high-priority interrupt; IOP 0x28 width 0x800, 0x29 period 0x2000) drives
  bulk programming: PM 0x9323 enters bypass and unmasks IMASK bit 4, the ISR at 0x9338 programs one word per tick.
- SAVE (8051 sends the edit buffer as `56`/`5C` messages, then `F0 60 <dest> F7`): the DSP copies the live bank into
  the other one with the new preset, writes `1969` in the last word (0xFFFE) of the new bank, erases the old one.
  Boot (PM 0x9370) picks the bank holding data; with both, the one with `1969`, and erases the other (power-cut safe).
- Edit buffer: DM 0xC28F counts audio blocks (2441/s) and resets on every parameter change. At 0x4000 (6.7 s still)
  the state machine at PM 0x939A (B910 = state, dispatch table DM 0x1B911) erases the other settings block, writes
  0xC0 words, `1969` at +0xFF and clears the old block's marker. Boot (PM 0x9384) loads the block marked `1969`.
  0x939A only runs from the kernel's main loop: the emulator's idle skip must let the loop make one pass per frame.

## MIDI CCs and SysEx (checked in the sim)
- The DSP's parameter table (DM 0x1B9F8 + cc, `PodMachine::param`) holds every CC, not only the amp knobs, and presets,
  the panel's buttons and MIDI all set it: CC 22 gate, 25 stomp, 26 comp, 28 delay, 36 reverb, 43 wah, 50 mod and
  63 EQ (the EQ soft key lights) read back as 0 / 127.
- CC 4 (wah position) moves the sound only with wah on (CC 43). CC 7 (volume pedal) at 0 mutes the output.
- CC 64 = 127 is a tap: five taps change CC 30/62 (delay time) and 89/90 (tempo); param(64) stays 0.
- The alt serial port (`onMidiOut`) sends `F0 03 04 61 01`, `F0 03 04 00 00`, `F0 03 04 61 00` over and over, even with
  no MIDI in. That looks like the FBV pedal board's protocol rather than MIDI out.
- SysEx header parser at 6980–6B90: manufacturer `00 01 0C`, then `03`. The guessed edit-buffer request
  `F0 00 01 0C 03 75 F7` gets no answer on the alt port, the UART (SBUF) or C004 (only periodic `81` writes there):
  either the request is wrong or the answer leaves by a route the sim does not model yet.
