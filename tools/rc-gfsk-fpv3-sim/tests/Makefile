# tests/Makefile -- host tests for the FPV3 GFSK RC simulator.
#
#   make -C tools/rc-gfsk-fpv3-sim/tests test
#   make -C tools/rc-gfsk-fpv3-sim/tests test CC="zig cc"
#   make -C tools/rc-gfsk-fpv3-sim/tests clean
#
# Compiles the firmware's sniffer_main.c with -DSIM_BUILD and the small
# nRF52840 mock in this directory; no hardware or radio is used.

CC ?= cc
CFLAGS := -O1 -g -Wall -Wextra -Wno-unused-parameter -std=c11 -DSIM_BUILD
FW := ..
INCLUDES := -I$(FW) -I.
COMMON := hw_sim.c sim_regs.c $(FW)/sniffer_main.c $(FW)/sniffer_core.c \
          $(FW)/crypto_sim.c $(FW)/libc_min.c
EXE :=
ifeq ($(OS),Windows_NT)
  EXE := .exe
endif
TESTS := sim_opt_test$(EXE) sim_crsf_stress$(EXE)

.PHONY: all test clean

all: $(TESTS)

sim_opt_test$(EXE): sim_opt_test.c $(COMMON) sim.h $(FW)/hw.h $(FW)/sniffer_core.h
	$(CC) $(CFLAGS) $(INCLUDES) sim_opt_test.c $(COMMON) -o $@

sim_crsf_stress$(EXE): sim_crsf_stress.c $(COMMON) sim.h $(FW)/hw.h $(FW)/sniffer_core.h
	$(CC) $(CFLAGS) $(INCLUDES) sim_crsf_stress.c $(COMMON) -o $@

test: $(TESTS)
	./sim_opt_test$(EXE)
	./sim_crsf_stress$(EXE)

clean:
	rm -f $(TESTS) sim_opt_test.pdb sim_crsf_stress.pdb
