# Build the original 1981 Fortran IV Mystery Mansion (../doc/mansion.f)
# with gfortran.  The original file is left untouched: the build applies
# mansion-edits.patch to a copy here, then compiles it with the HP shims.

FC      ?= gfortran
FFLAGS  ?= -std=legacy -fdec -fno-align-commons

mansion: mansion.f hpio.f hpshim.c
	$(FC) $(FFLAGS) mansion.f hpio.f hpshim.c -o $@

mansion.f: ../doc/mansion.f mansion-edits.patch
	patch -o $@ ../doc/mansion.f < mansion-edits.patch

clean:
	rm -f mansion mansion.f mmfreeze

.PHONY: clean
