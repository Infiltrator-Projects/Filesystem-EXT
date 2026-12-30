# SPDX-License-Identifier: GPL-3.0-or-later
CXX ?= g++
PROFILE ?= portable
ifeq ($(PROFILE),portable)
OPT := -O2 -march=x86-64 -mtune=generic
OUT := build
else ifeq ($(PROFILE),aggressive)
OPT := -O3 -march=native -mtune=native -flto
OUT := build/native
else
$(error Unknown profile)
endif
MODULE := $(OUT)/EXT.so
CONTRACT := include/infiltratr/filesystem_module_v2.h
WARN := -Wall -Wextra -Wpedantic -Werror
BASE := -std=c++20 -Iinclude $(WARN)
FLAGS := $(BASE) $(OPT) -mno-red-zone -mgeneral-regs-only -fcf-protection=none \
         -ffunction-sections -fdata-sections -ffreestanding -nostdinc -isystem "$(shell $(CXX) -print-file-name=include)" \
         -fno-builtin -fno-tree-loop-distribute-patterns -fPIC -fvisibility=hidden \
         -fno-exceptions -fno-rtti -fno-stack-protector -fno-threadsafe-statics
LINK := -shared -nostdlib -Wl,--gc-sections,-z,nopack-relative-relocs,-z,max-page-size=4096,-z,defs,-Bsymbolic,-z,relro,-z,now,-z,noexecstack

.PHONY: all check-module check-reference media test clean
all: $(MODULE)
$(OUT):
	mkdir -p $@
$(OUT)/bytes.o: cpp20/bytes.cpp Makefile | $(OUT)
	$(CXX) $(FLAGS) -fno-lto -c $< -o $@
$(MODULE): cpp20/provider.cpp $(OUT)/bytes.o Makefile $(wildcard cpp20/*.hpp) include/ext_format.h include/ext_native.h $(CONTRACT) | $(OUT)
	$(CXX) $(FLAGS) $< $(OUT)/bytes.o $(LINK) -o $@
check-module: $(MODULE)
	bash standalone/audit-elf.sh "$<"
	readelf -d $< > $(OUT)/dynamic.txt
	! grep -F NEEDED $(OUT)/dynamic.txt
	nm -D --undefined-only $< > $(OUT)/imports.txt
	test ! -s $(OUT)/imports.txt
	nm -D --defined-only $< > $(OUT)/exports.txt
	test "$$(awk '{print $$3}' $(OUT)/exports.txt)" = infiltrator_filesystem_api_v2
	@echo "PASS no shared library dependencies or unresolved symbols, one Common V2 export"
check-reference:
	sha256sum --strict -c reference/SOURCES.sha256
media: check-reference | $(OUT)
	bash tests/media.sh $(OUT)
$(OUT)/reader: tests/reader.cpp $(CONTRACT) | $(OUT)
	$(CXX) $(BASE) -O2 $< -ldl -o $@
$(OUT)/geometry: tests/geometry.cpp tests/host.hpp include/ext_format.h $(CONTRACT) | $(OUT)
	$(CXX) $(BASE) -O2 $< -ldl -o $@
test: check-module media $(OUT)/reader $(OUT)/lifecycle $(OUT)/geometry
	$(OUT)/reader $(MODULE) $(OUT)/0.96c.img $(OUT)/1.2.13.img $(OUT)/2.0.img
	$(OUT)/lifecycle $(MODULE)
	$(OUT)/geometry $(MODULE)
clean:
	rm -rf $(OUT)

$(OUT)/exchange: tests/linux/exchange.cpp tests/host.hpp include/ext_format.h include/ext_native.h $(CONTRACT) | $(OUT)
	$(CXX) $(BASE) -O2 $< -ldl -o $@
.PHONY: exchange
exchange: $(MODULE) $(OUT)/exchange
	bash tests/linux/boot.sh

$(OUT)/lifecycle: tests/lifecycle.cpp tests/host.hpp include/ext_format.h include/ext_native.h $(CONTRACT) | $(OUT)
	$(CXX) $(BASE) -O2 $< -ldl -o $@
