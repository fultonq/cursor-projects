# Ridgeway / BLBG — portable Makefile for macOS (Apple Silicon) and Linux/WSL.
UNAME_S := $(shell uname -s 2>/dev/null || echo Unknown)
UNAME_M := $(shell uname -m 2>/dev/null || echo unknown)

ifeq ($(UNAME_S),Darwin)
  # Apple Silicon Homebrew lives in /opt/homebrew; Intel often /usr/local
  BREW_PREFIX := $(shell brew --prefix 2>/dev/null)
  ifneq ($(BREW_PREFIX),)
    export PATH := $(BREW_PREFIX)/bin:$(PATH)
    export PKG_CONFIG_PATH := $(BREW_PREFIX)/lib/pkgconfig:$(PKG_CONFIG_PATH)
  endif
  CC ?= clang
else
  CC ?= gcc
endif

CFLAGS  := -std=c17 -Wall -Wextra -Wpedantic -O2
LDFLAGS :=
NCFLAGS := $(shell pkg-config --cflags ncursesw 2>/dev/null || pkg-config --cflags ncurses 2>/dev/null)
NCLIBS  := $(shell pkg-config --libs ncursesw 2>/dev/null || pkg-config --libs ncurses 2>/dev/null)
SDLFLAGS := $(shell pkg-config --cflags sdl2 SDL2_ttf 2>/dev/null)
SDLLIBS  := $(shell pkg-config --libs sdl2 SDL2_ttf 2>/dev/null)

BIN     := blbg
BIN_SDL := blbg-sdl
BIN_SHOP := ridgeway
BIN_SHOP_TEST := shop/tests/test_shop
GEN     := tools/gen_market_data
DATA    := data/market.dat

SHOP_SRCS := shop/src/main.c shop/src/db.c shop/src/ui.c \
             shop/src/config.c shop/src/audit.c shop/src/validate.c \
             shop/src/womodule.c shop/src/invoice.c shop/src/receipt.c \
             shop/src/search.c shop/src/platform.c shop/src/netcomms.c
SHOP_HDRS := shop/include/db.h shop/include/ui.h shop/include/config.h \
             shop/include/audit.h shop/include/validate.h shop/include/version.h \
             shop/include/womodule.h shop/include/invoice.h shop/include/receipt.h \
             shop/include/search.h shop/include/platform.h shop/include/netcomms.h
SHOP_CORE := shop/src/db.c shop/src/config.c shop/src/audit.c shop/src/validate.c \
             shop/src/womodule.c shop/src/invoice.c shop/src/receipt.c \
             shop/src/search.c shop/src/platform.c shop/src/netcomms.c

.PHONY: all data clean run run-sdl run-shop test test-shop install-shop seed-shop doctor

all: $(BIN_SHOP)

doctor:
	@echo "OS=$(UNAME_S) ARCH=$(UNAME_M)"
	@echo "CC=$(CC)"
	@$(CC) --version | head -1
	@echo -n "pkg-config sdl2: "; pkg-config --modversion sdl2 2>/dev/null || echo MISSING
	@echo -n "pkg-config SDL2_ttf: "; pkg-config --modversion SDL2_ttf 2>/dev/null || echo MISSING
	@echo -n "python3: "; python3 --version 2>/dev/null || echo MISSING
	@echo "SDLFLAGS=$(SDLFLAGS)"
	@echo "See docs/PLATFORMS.md for macOS M4 Max and Win11 WSL setup."

seed-shop:
	python3 shop/tools/gen_seed.py -o shop/data

$(BIN): src/main.c src/market.c src/ui.c src/widget.c include/market.h include/ui.h include/widget.h
	$(CC) $(CFLAGS) -Iinclude $(NCFLAGS) -o $@ src/main.c src/market.c src/ui.c src/widget.c $(NCLIBS) -lm

$(BIN_SDL): src/sdl_main.c src/sdl_ui.c src/market.c include/market.h include/sdl_ui.h
	$(CC) $(CFLAGS) -Iinclude $(SDLFLAGS) -o $@ src/sdl_main.c src/sdl_ui.c src/market.c $(SDLLIBS) -lm

$(BIN_SHOP): $(SHOP_SRCS) $(SHOP_HDRS)
	@if [ -z "$(SDLFLAGS)" ]; then echo "ERROR: SDL2 not found via pkg-config. Run make doctor / scripts/bootstrap-*.sh"; exit 1; fi
	$(CC) $(CFLAGS) -Ishop/include $(SDLFLAGS) -o $@ $(SHOP_SRCS) $(SDLLIBS) -lm

$(BIN_SHOP_TEST): shop/tests/test_shop.c $(SHOP_CORE) $(SHOP_HDRS)
	$(CC) $(CFLAGS) -Ishop/include -o $@ shop/tests/test_shop.c $(SHOP_CORE) -lm

test test-shop: $(BIN_SHOP_TEST)
	./$(BIN_SHOP_TEST)

$(GEN): tools/gen_market_data.c include/market.h
	$(CC) $(CFLAGS) -Iinclude -o $@ tools/gen_market_data.c -lm

data: $(DATA)

$(DATA): $(GEN)
	mkdir -p data
	./$(GEN) $(DATA)

run: $(BIN) $(DATA)
	./$(BIN) $(DATA)

run-sdl: $(BIN_SDL) $(DATA)
	./$(BIN_SDL) $(DATA)

run-shop: $(BIN_SHOP)
	./$(BIN_SHOP) --config shop/shop.conf.example

PREFIX ?= /usr/local
install-shop: $(BIN_SHOP)
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 755 $(BIN_SHOP) $(DESTDIR)$(PREFIX)/bin/ridgeway

clean:
	rm -f $(BIN) $(BIN_SDL) $(BIN_SHOP) $(BIN_SHOP_TEST) $(GEN)
	rm -rf shop/data-test-tmp $(BIN_SHOP).dSYM
