C ----------------------------------------------------------------------
C  hpio.f -- REIO, the HP 1000 "read a line from the terminal" routine,
C            for the Fortran IV Mystery Mansion.  Part of the HP shim;
C            the other routines are in hpshim.c.
C
C  Why this one is in Fortran and not C: the game also reads answers
C  itself with READ(IDEV,...) (for example "DO YOU WANT A HINT?").  If C
C  and Fortran both read the keyboard, each keeps its own buffer of
C  typed-ahead text and they steal lines from each other.  Doing every
C  read through Fortran unit 5 keeps them in one queue.
C
C  CALL REIO(IBUF,N) reads one line into IBUF, two characters per
C  16-bit word, first character in the first byte.  The game uses at
C  most 72 characters.  Lower-case letters become capitals, because the
C  game's vocabulary is all capitals (1981 terminals had no lower case).
C  End of input (Ctrl-D) ends the game.
C ----------------------------------------------------------------------
      SUBROUTINE REIO(IBUF,N)
      IMPLICIT NONE
      INTEGER*2 IBUF(36),N
      CHARACTER*72 LINE
      INTEGER I,K
C     N is ignored: the game always passes 72 and its buffer holds 72.
C     Show a prompt and leave the cursor on the same line.
      WRITE(6,'(A)',ADVANCE='NO') '> '
      READ(5,'(A)',END=900) LINE
C     Upper-case the line.  A short line is padded with spaces by READ.
      DO 10 I=1,72
      K=ICHAR(LINE(I:I))
      IF(K.GE.97.AND.K.LE.122) LINE(I:I)=CHAR(K-32)
   10 CONTINUE
C     Pack two characters into each word.  TRANSFER copies the bytes
C     unchanged, so "LO" becomes the word whose bytes are L then O.
      DO 20 I=1,36
      IBUF(I)=TRANSFER(LINE(2*I-1:2*I),IBUF(1))
   20 CONTINUE
      RETURN
  900 WRITE(6,'(A)') ' '
      STOP
      END
