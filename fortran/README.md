# Building the original Fortran with gfortran

This directory builds and runs `doc/mansion.f`, the Version 17 Fortran IV
source of Mystery Mansion, on a modern Linux machine with gfortran. The
original file in `doc/` is not changed: the build applies a patch to a copy
here.

Mystery Mansion was written by Bill Wolpert for the HP 1000 and HP 3000
minicomputers. The f2c-based C port in `src/` and the copy of the Fortran
source in `doc/` come from this repository. This directory adds only what's
needed to run that Fortran source on a current compiler, with as few changes
to the game as possible.

| File | What it is |
|---|---|
| `mansion-edits.patch` | The edits to `doc/mansion.f` (explained below) |
| `hpshim.c` | Stand-ins for the HP 1000 RTE routines EXEC, RMPAR, OURTIME, MOVEAS, FREEZE and THAW |
| `hpio.f` | Stand-in for REIO, which reads a line from the terminal |
| `Makefile` | Applies the patch and builds `./mansion` |

## Build and play

```sh
cd fortran
make
./mansion
```

This needs gfortran and `patch`. It was tested with gfortran 11.5 on Rocky
Linux 9 and gfortran 13 on Ubuntu 24.04 (both x86-64). Without make, the equivalent is:

```sh
patch -o mansion.f ../doc/mansion.f < mansion-edits.patch
gfortran -std=legacy -fdec -fno-align-commons mansion.f hpio.f hpshim.c -o mansion
```

gfortran compiles the C file too, so no separate `gcc` step is needed. Expect
about 11 "Type mismatch" warnings (see "Mixed integer sizes" below) and three
notes that the Fortran flags don't apply to C. All are harmless.

Playing:
* Type commands at the `>` prompt. Lower case is fine there; it's converted
  to capitals.
* A few YES/NO questions ("DO YOU REALLY WANT TO QUIT NOW?") are read
  directly by the game. Answer those **in capitals**, as on the upper-case
  terminals of 1981.
* Words over 8 letters are rejected ("A WORD IS TOO LONG"), as in the original.
* SUSPEND saves to `mmfreeze` in the current directory. RESTORE, as your
  first move, loads it.
* Ctrl-D at the prompt quits.

## What the shim does

The game calls a few routines that came with HP's RTE operating system rather
than with Fortran. The shim provides each one:

* **EXEC(8, NAME, ...)**: "load overlay segment NAME and run it." The HP had
  little memory, so the game was split into segments (MMSB, MMSC, ...), only
  one in memory at a time. EXEC 8 replaced the current segment and never
  returned. Here all segments are ordinary subroutines, and the shim uses
  `setjmp`/`longjmp` to return to a single dispatch loop each time. That
  discards the old segment's stack the way the overlay did. If each segment
  simply called the next, the stack would grow with every move until the
  program crashed.
* **RMPAR(IPR)**: hands the segment the parameters passed in that EXEC call.
* **REIO(BUF, 72)**: reads a typed line into BUF, two characters per word.
  It's written in Fortran (`hpio.f`) so that it shares one input buffer with
  the game's own READs. If C and Fortran both read the terminal, each takes
  lines meant for the other.
* **OURTIME(ITIM)**: time of day (seconds, minutes, hours), used to seed the
  mystery and time the game.
* **MOVEAS("XY")**: packs two characters into one 16-bit integer. HP
  Fortran IV had no CHARACTER type, so text lived in integers.
* **FREEZE / THAW**: SUSPEND and RESTORE, writing and reading the game's
  state arrays to and from `mmfreeze`.

Every routine in `hpshim.c` and `hpio.f` is commented.

## Edits to mansion.f, and why

Required by gfortran:
1. `$CONTROL` compiler directives are commented out.
2. `BLOCK DATA MMBC` is renamed `MMBCD`.
3. `DATA IXT/` becomes `DATA (IXT(I),I=1,180)/` (exactly 180 values). The
   values moved to a continuation line, because fixed-form Fortran ignores
   everything past column 72 and the last few would be silently dropped.
4. The `DO 176` loop, which changes its own loop variable (gfortran
   rejects that), is rewritten with `GOTO`s.
   `I=I-1` runs once per deleted word, after `175 CONTINUE`, matching what
   the C port does.

Needed to make it behave like the HP:

5. **16-bit integers.** HP 1000 integers were 16 bits. Every program unit
   starts with `IMPLICIT INTEGER*2 (I-N)`, and `INTEGER` became `INTEGER*2`.
   This also makes the two layouts of COMMON /MMBC/ line up: the `8H...`
   text constants are 8 bytes (4 HP words), and with 32-bit integers the block
   was 7004 bytes in one place and 4940 in another. Now both are 3504.
   `-fno-align-commons` stops gfortran from padding them apart again.
   `IABS(IP)` became `ABS(IP)`, since IABS only takes default integers.
6. **Byte order.** The HP stored "AB" in a word as A×256+B, first letter
   in the high byte. x86 and ARM are the other way round, and gfortran's
   `A2` output and `DATA 8H...` constants follow the host's order. The few
   lines that do arithmetic on letters (the magic-word scrambler near line 280,
   and the input splitter and packer near lines 388 and 406) were flipped:
   `-32 ... /256` became `-8192 ... *256`, and `(W/256)*256+32` became
   `MOD(W,256)+8192` (8192 is a space in the high byte).
7. **Out-of-range reads.** The original sometimes reads past the end of an
   array. On the HP that returned a garbage word; here it can crash. Two
   places reach far enough to crash and get a range check:
   * Before `IF(IWRD(6,IWRD(7,1)+1)...` (around line 370): skipped if
     `IWRD(7,1)` is left over from a bad command.
   * Before `DO 1010 J=IC*60-59,IC*60`: "ENTER GATE" away from the gate gave
     IC = 93. It now prints "you can't go that way" (message 1105).
   Smaller over-reads stay inside the COMMON block, whose layout now matches
   the HP's, so they read the same neighbouring data the HP did.
8. `READ(IDEV,*)IC` at the MYSTERY #? prompt gets `ERR=14020`, so typing a
   word there asks again instead of stopping the program.

Nothing else in the game is changed.

### Mixed integer sizes (the warnings)
The game passes both literal numbers like `150` (32-bit in gfortran) and
INTEGER*2 variables to the same routines. On a little-endian machine the first
two bytes of a 32-bit value hold its 16-bit value, so reading both as 16 bits
works. gfortran still warns about the mismatch. This means the build assumes
a little-endian host.

## Testing
* The game starts, picks a mystery, and handles LOOK, LIST, GET, movement,
  SCORE, HELP and QUIT. The randomised magic words come out correctly.
* SUSPEND, then RESTORE in a new game, brings back the saved state.
* 400 scripted games of 300 random commands each ran without a crash.
