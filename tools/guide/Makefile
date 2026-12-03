# tools/guide: the field guide's C exporter.  Links the port's core objects (built by
# port/Makefile, minus legend.o: legend_dump.c compiles legend.c in itself) -- SDL-free.
#   make            -> ./legend_dump
#   make guide      -> also builds port/zeliard (the screenshots) and runs build_guide.py (GAME=../../zeliard OUT=~/sessions/zeliard/guide)
PORT   := ../../port
CC     ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wno-unused-parameter
CORE   := $(shell $(MAKE) -s --no-print-directory -C $(PORT) --eval 'guide-print-core: ; @echo $$(CORE)' guide-print-core)
OBJS   := $(addprefix $(PORT)/,$(filter-out legend.o,$(CORE)))
GAME   ?= ../../zeliard
OUT    ?= $(HOME)/sessions/zeliard/guide

all: legend_dump

core:
	$(MAKE) -C $(PORT) $(CORE)

legend_dump: legend_dump.c $(PORT)/legend.c $(PORT)/legend.h core
	$(CC) $(CFLAGS) -I$(PORT) -o $@ legend_dump.c $(OBJS) -lm

guide: legend_dump
	$(MAKE) -C $(PORT) zeliard
	python3 build_guide.py --game $(GAME) --out $(OUT)

clean:
	rm -f legend_dump

.PHONY: all core guide clean
