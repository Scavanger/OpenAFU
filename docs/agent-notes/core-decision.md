# x86 core decision for the hybrid engine (2026-11-29)

## Measurements (Python+Unicorn prototype on the real STTNG.OVL)
- **Instruction census, executed code** (startup, title, intro, bridge with mouse clicks): 4,347 distinct basic blocks, 99 distinct mnemonics, of which 20 x87 (fadd faddp fchs fcomp fcompp fdiv fdivp fild fistp fld fld1 fldcw fldz fmul fmulp fninit fnstcw fnstsw frndint fstp). Integer set is plain flat-model 386 code plus string ops (rep movs/stos, scas), pushad/popad, pushfd/popfd, enter/leave, bswap, cli/sti/in/out/int/iretd/retf.
- **Static census over all 2,444 functions**: ~186 mnemonics, but that count includes data decoded as code (aaa/daa/arpl/movnti/fisttp etc.). Real extra x87 for 3D/space: fsqrt fsin? (fcos fpatan fptan fyl2x fldlg2 fabs fsub* fdivr* fxch fst ftst fucomp fimul fnsave/frstor).
- **Speed**: Unicorn without per-block Python hooks ~29 M instructions/s including the Python slice loop; with hooks ~5. Much of the prototype run is idle waiting on the timer. A C++ interpreter (typically 100-300 M instructions/s) is enough for a 1995 486/Pentium game.
- **Audio probe** (sttng.ini Audio=SB16, Sound/Music/Voices ON): the game loads an HMI SOS driver at run time into its own new code segment (DPMI 0000/0007/0008/0009 descriptors, rights 0xC09B) and far-calls into it; the prototype faults there (#GP), as expected. Game data has no MIDI/OPL files: all audio is digital (.vac voices ~10k files, .mac sounds, .rac ambience, FVF movies). Sound card options in the game: None SB8 SBPRO SB16 AWE32 PAS8 PAS16 MS16 ROL16 GUS16 ENS16.

## Decision
1. **Own x86 interpreter in C++** (flat 32-bit 386 + x87 subset above), written for readability, behind a narrow interface: map memory, registers, run N instructions, hooks for code address / interrupt / port. Licence: ours (GPL-3.0-or-later). No DOSBox or Unicorn code in the repo.
2. **Correctness**: lockstep comparison against Unicorn (used only locally as a test oracle, never shipped): same snapshot, step both, compare all registers after every instruction. Snapshots from several game points (startup, title, bridge, later space/combat).
3. **x87 precision**: start with host double; if lockstep shows differences that matter, switch the FPU to 80-bit soft-float (Berkeley SoftFloat 3, BSD) behind the same interface. (The game itself runs the FPU at double precision, see combat-port-plan.md.)
4. **Audio**: first plan was no Sound Blaster/DMA emulation and native replacement of the HMI SOS DIGI calls. Changed later: a Sound Blaster 16 emulation was built first (see sound.md), native sound replaces it in the native engine.
5. **Host services** (DOS file/time, DPMI, VESA banked window, mouse INT 33h and handler, timer IRQ0, keyboard IRQ1/port 0x60) ported from the prototype to C++ (`src/machine`, `src/host`).
6. **Window**: normal resizable window, option for borderless (desktop) fullscreen; never exclusive fullscreen.

## Prototype bugs found and fixed while measuring
- INT 10h 4F05: test BH as a byte (the game leaves high EBX bits set); BH=1 must return the current bank in DX. The mouse-pointer routine (Ghidra 0x34822-0x348e7) uses this; dropping it left old arrows on screen.
