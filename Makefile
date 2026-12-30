TARGET  := bbdemake
OBJS    := src/main.o

PREFIX  := arm-vita-eabi
CC      := $(PREFIX)-gcc
CFLAGS  := -Wl,-q -Wall -O3 -fsingle-precision-constant -std=gnu11

LIBS    := -L$(VITASDK)/$(PREFIX)/lib \
           -lvitaGL -lvita2d \
           -lSceKernelThreadMgr_stub -lSceDisplay_stub \
           -lSceGxm_stub -lSceCtrl_stub -lSceSysmodule_stub \
           -lSceCommonDialog_stub -lSceAudioOut_stub \
           -lm -lc

all: $(TARGET).vpk

$(TARGET).vpk: $(TARGET).velf
	vita-pack-vpk -s param.sfo -b $(TARGET).eboot.bin -a $(TARGET).velf $@

$(TARGET).eboot.bin: $(TARGET).velf
	vita-make-fself -c $< $@

%.velf: %.elf
	vita-elf-create $< $@

$(TARGET).elf: $(OBJS)
	$(CC) $(CFLAGS) $^ $(LIBS) -o $@

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) *.elf *.velf *.vpk *.eboot.bin
