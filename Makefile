TOOLCHAIN := .tools/sysroot/usr/bin
CC        := $(TOOLCHAIN)/arm-none-eabi-gcc
AS        := $(TOOLCHAIN)/arm-none-eabi-as
LD        := $(TOOLCHAIN)/arm-none-eabi-gcc
OBJCOPY   := $(TOOLCHAIN)/arm-none-eabi-objcopy
SIZE      := $(TOOLCHAIN)/arm-none-eabi-size

TARGET    := build/super_hexagon
ROM       := $(TARGET).gba
ELF       := $(TARGET).elf
MAP       := $(TARGET).map

# Use sysroot for newlib/libgcc without relying on system paths
NEWLIB_INC := .tools/sysroot/usr/arm-none-eabi/include
NEWLIB_LIB := .tools/sysroot/usr/arm-none-eabi/lib

ARCH_FLAGS := -mcpu=arm7tdmi -mtune=arm7tdmi -mthumb-interwork
CFLAGS     := $(ARCH_FLAGS) -mthumb -O2 -Wall -Wextra -Wno-unused-parameter \
              -ffunction-sections -fdata-sections -nostdlib -ffreestanding \
              -Isrc -Iassets/extracted -isystem $(NEWLIB_INC)
ARM_CFLAGS := $(ARCH_FLAGS) -marm -O3 -Wall -Wextra -Wno-unused-parameter \
              -ffunction-sections -fdata-sections -nostdlib -ffreestanding \
              -Isrc -Iassets/extracted -isystem $(NEWLIB_INC)
ASFLAGS    := $(ARCH_FLAGS) -Iassets/extracted
LDFLAGS    := $(ARCH_FLAGS) -nostartfiles -nostdlib -T gba.ld \
              -Wl,--gc-sections -Wl,-Map=$(MAP)

C_SRCS   := src/main.c src/game.c src/palettes.c src/waves.c \
            src/obj_font.c src/sram.c src/math_lut.c \
            src/math_lut_data.c assets/extracted/font_data.c \
            assets/extracted/beat_data.c
ARM_SRCS := src/raster.c src/audio.c
S_SRCS   := src/crt0.s src/span_arm.s assets/extracted/audio_data.S

OBJS := $(patsubst %.c,build/%.o,$(C_SRCS)) \
        $(patsubst %.c,build/%.o,$(ARM_SRCS)) \
        $(patsubst %.S,build/%.o,$(patsubst %.s,build/%.o,$(S_SRCS)))

.PHONY: all clean assets check test

all: $(ROM)

assets: assets/extracted/audio_manifest.h assets/extracted/font_data.h assets/extracted/beat_data.h assets/extracted/logo_data.h

assets/extracted/audio_manifest.h assets/extracted/font_data.h assets/extracted/beat_data.h: tools/extract_assets.py
	python3 tools/extract_assets.py

assets/extracted/logo_data.h: tools/extract_logo.py
	python3 tools/extract_logo.py

$(ROM): $(ELF) tools/fix_rom.py
	$(OBJCOPY) -O binary $(ELF) $@
	python3 tools/fix_rom.py $@
	@echo "=== ROM SIZE ==="
	@ls -lh $@
	@$(SIZE) $(ELF)

$(ELF): $(OBJS) gba.ld
	@mkdir -p $(dir $@)
	$(LD) $(OBJS) $(LDFLAGS) -lgcc -o $@

# Hot ARM IWRAM files compiled with -marm -O3
build/src/raster.o: src/raster.c src/raster.h src/gba.h src/math_lut.h
	@mkdir -p $(dir $@)
	$(CC) $(ARM_CFLAGS) -c $< -o $@

build/src/audio.o: src/audio.c src/audio.h src/gba.h assets/extracted/audio_manifest.h
	@mkdir -p $(dir $@)
	$(CC) $(ARM_CFLAGS) -c $< -o $@

build/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/%.o: %.s
	@mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -c $< -o $@

build/%.o: %.S assets/extracted/audio_manifest.h
	@mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -c $< -o $@

check: $(ROM)
	python3 tools/check_rom.py $(ROM)

clean:
	rm -rf build
