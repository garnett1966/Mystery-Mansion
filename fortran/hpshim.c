/*
 * hpshim.c -- stand-ins for the HP 1000 RTE system routines that the
 *             1981 Fortran IV Mystery Mansion (mansion.f) calls.
 *
 * WHY THIS FILE EXISTS
 *   mansion.f was written for an HP 1000 minicomputer running the RTE
 *   operating system.  Besides ordinary Fortran, it calls a handful of
 *   routines that RTE (or HP's local libraries) supplied: EXEC, RMPAR,
 *   REIO, OURTIME, MOVEAS, FREEZE and THAW (REIO is in hpio.f, the rest
 *   are here).  gfortran on Linux has never heard of them, so the
 *   linker says "undefined reference".  This file writes each of them in
 *   C so the linker can find them.  The game's own logic is left alone.
 *
 * HOW FORTRAN CALLS C (the three rules you need)
 *   1. Name: gfortran turns  CALL EXEC(...)  into a call to the C function
 *      exec_  (lower case, trailing underscore).
 *   2. Arguments: Fortran passes everything BY ADDRESS, so every C
 *      parameter is a pointer.
 *   3. A quoted string like "SB" also gets a hidden extra argument at the
 *      end: its length, as a size_t.
 *
 * TWO FACTS ABOUT THE DATA
 *   - The HP 1000 had 16-bit integers.  The edited mansion.f says
 *     IMPLICIT INTEGER*2 (I-N), so its integers are 16 bits too, and here
 *     they are int16_t.
 *   - The game sometimes passes plain numbers (EXEC(8,NAME,LU,150,0)),
 *     which gfortran stores as 32-bit integers, and sometimes INTEGER*2
 *     variables.  On a PC (little-endian) the first two bytes of a 32-bit
 *     number ARE its 16-bit value for anything under 32768, so reading every
 *     integer argument as int16_t works for both.
 *   - Text: two characters fit in one 16-bit word.  We keep them in memory
 *     order (first character in the first byte), the same way gfortran
 *     stores the 8HXXXXXXXX constants in the DATA statements and the way
 *     FORMAT(A2) prints them.  See the README for the few lines of mansion.f
 *     that were adjusted to match.
 *
 * Build:  gfortran -std=legacy -fdec -fno-align-commons \
 *                 mansion.f hpio.f hpshim.c -o mansion
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <setjmp.h>
#include <time.h>

/* The game's segments: one Fortran SUBROUTINE each (MMSA ... MMSK). */
extern void mmsa_(void), mmsb_(void), mmsc_(void), mmsd_(void),
            mmse_(void), mmsf_(void), mmsg_(void), mmsh_(void),
            mmsi_(void), mmsj_(void), mmsk_(void);

/* --------------------------------------------------------------------
 * EXEC -- the RTE "executive" call.  The first argument says what to do.
 *         Mystery Mansion only ever uses code 8.
 *
 * EXEC(8, NAME, P1, P2, P3) = "load program segment NAME and run it,
 * handing it the parameters P1..P3".
 *
 * Background: a 1981 HP 1000 had very little memory, so the game was cut
 * into overlay segments (MMSB, MMSC, ...).  Only one was in memory at a
 * time; EXEC 8 threw the current one away, loaded the next from disk and
 * jumped to it.  It never came back.  The segment picked up P1..P3 by
 * calling RMPAR.  NAME is a 3-word array holding "MM", "SB", "  ", i.e.
 * the 6-character segment name MMSB.
 *
 * Here every segment is already in memory as a SUBROUTINE, so "loading"
 * is just calling it.  The catch is "never came back": the segments call
 * each other over and over for the whole game, and if each call simply
 * called the next subroutine the call stack would grow forever.  So we
 * use C's setjmp/longjmp:
 *   - The first EXEC 8 marks a spot (setjmp) and starts a loop that runs
 *     the requested segment.
 *   - Every later EXEC 8 records which segment is wanted and jumps
 *     straight back to that spot (longjmp), throwing away the stack of
 *     the segment that called it.  That is exactly what the overlay did.
 *   - The game ends when a segment executes STOP.
 * ------------------------------------------------------------------ */

static int16_t saved_par[5] = {1, 0, 0, 0, 0};  /* what RMPAR will return */
static char    next_seg[2];                     /* e.g. 'S','B'          */
static jmp_buf segment_loop;
static int     loop_running = 0;

static void run_segment(const char *s)
{
    if (s[0] == 'S') {
        switch (s[1]) {
        case 'A': mmsa_(); return;
        case 'B': mmsb_(); return;
        case 'C': mmsc_(); return;
        case 'D': mmsd_(); return;
        case 'E': mmse_(); return;
        case 'F': mmsf_(); return;
        case 'G': mmsg_(); return;
        case 'H': mmsh_(); return;
        case 'I': mmsi_(); return;
        case 'J': mmsj_(); return;
        case 'K': mmsk_(); return;
        }
    }
    fprintf(stderr, "EXEC 8: unknown segment MM%c%c\n", s[0], s[1]);
    exit(1);
}

void exec_(int16_t *code, int16_t *name, int16_t *p1, int16_t *p2,
           int16_t *p3)
{
    if (*code != 8) {
        /* Other codes (1 = read, 2 = write, 11 = time, ...) are not
         * used by this game; complain loudly if one ever turns up. */
        fprintf(stderr, "EXEC code %d is not implemented\n", *code);
        exit(1);
    }

    /* Remember the parameters for the next RMPAR.  The game calls
     * EXEC(8,NAME,0,0,0) when it has nothing to pass; P1 is the terminal
     * number (LU), and the C port by Garnett keeps the old LU in that
     * case, so we do the same. */
    if (*p1 != 0)
        saved_par[0] = *p1;
    saved_par[1] = *p2;
    saved_par[2] = *p3;
    saved_par[3] = 0;
    saved_par[4] = 0;

    memcpy(next_seg, &name[1], 2);      /* NAME(2) holds "SB", "SC", ... */

    if (loop_running)
        longjmp(segment_loop, 1);       /* back to the loop below */

    loop_running = 1;
    setjmp(segment_loop);               /* every longjmp lands here */
    run_segment(next_seg);

    /* A segment always ends with another EXEC 8 or STOP, so we should
     * never get here. */
    fprintf(stderr, "segment MM%c%c returned unexpectedly\n",
            next_seg[0], next_seg[1]);
    exit(1);
}

/* --------------------------------------------------------------------
 * RMPAR(IPR) -- "Return My PARameters": copy the 5 parameter words that
 * came with the last EXEC 8 into the 5-word array IPR.
 * ------------------------------------------------------------------ */
void rmpar_(int16_t *ipr)
{
    memcpy(ipr, saved_par, sizeof saved_par);
}

/* REIO (read a line from the terminal) is in hpio.f, written in Fortran
 * so that all keyboard input goes through one Fortran buffer. */

/* --------------------------------------------------------------------
 * OURTIME(ITIM) -- the current time of day, in the layout of RTE's
 * EXEC 11 time call:
 *   ITIM(1) = hundredths of a second (we give 0)
 *   ITIM(2) = seconds   ITIM(3) = minutes   ITIM(4) = hours
 *   ITIM(5) = day of the year
 * The game uses it to seed its random numbers and to time your play.
 * ------------------------------------------------------------------ */
void ourtime_(int16_t *itim)
{
    time_t now = time(NULL);
    struct tm *t = localtime(&now);

    itim[0] = 0;
    itim[1] = (int16_t) t->tm_sec;
    itim[2] = (int16_t) t->tm_min;
    itim[3] = (int16_t) t->tm_hour;
    itim[4] = (int16_t) (t->tm_yday + 1);
}

/* --------------------------------------------------------------------
 * MOVEAS("XY") -- turn a 2-character string into one 16-bit word.
 * (HP Fortran had no CHARACTER type, so text lived in integers.)
 * The quoted string arrives as a pointer plus a hidden length.
 * ------------------------------------------------------------------ */
int16_t moveas_(const char *s, size_t len)
{
    char two[2] = {' ', ' '};
    int16_t word;

    if (len > 0) two[0] = s[0];
    if (len > 1) two[1] = s[1];
    memcpy(&word, two, 2);              /* memory order, like DATA 2HXY */
    return word;
}

/* --------------------------------------------------------------------
 * FREEZE / THAW -- the SUSPEND and RESTORE commands.  They save (or load)
 * the arrays that describe your game to a file called "mmfreeze" in the
 * current directory, in the same order Garnett's C port uses.
 *
 * Return values the game understands:
 *   -1        success
 *   52        (THAW) no saved game found
 *   0..999    an error number, printed in the game's error message
 * ------------------------------------------------------------------ */
#define FREEZE_FILE "mmfreeze"

/* word counts of IVRBX(4,8), IROM(99), IRES(17), IVEN(107), IXT(360),
 * ITST(40), IWP(4) */
static const int part_words[7] = {32, 99, 17, 107, 360, 40, 4};

static int16_t freeze_thaw(int saving, int16_t *a[7])
{
    FILE *f = fopen(FREEZE_FILE, saving ? "wb" : "rb");

    if (f == NULL)
        return (int16_t) (!saving && errno == ENOENT ? 52 : errno % 1000);

    for (int i = 0; i < 7; i++) {
        size_t want = (size_t) part_words[i];
        size_t got  = saving ? fwrite(a[i], 2, want, f)
                             : fread(a[i], 2, want, f);
        if (got != want) {
            fclose(f);
            return 1;
        }
    }
    return fclose(f) == 0 ? -1 : (int16_t) (errno % 1000);
}

int16_t freeze_(int16_t *ivrbx, int16_t *irom, int16_t *ires, int16_t *iven,
                int16_t *ixt, int16_t *itst, int16_t *iwp)
{
    int16_t *a[7] = {ivrbx, irom, ires, iven, ixt, itst, iwp};
    return freeze_thaw(1, a);
}

int16_t thaw_(int16_t *ivrbx, int16_t *irom, int16_t *ires, int16_t *iven,
              int16_t *ixt, int16_t *itst, int16_t *iwp)
{
    int16_t *a[7] = {ivrbx, irom, ires, iven, ixt, itst, iwp};
    return freeze_thaw(0, a);
}
