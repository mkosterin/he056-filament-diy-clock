CC      = sdcc
OBJCOPY = objcopy
STCGAL  = stcgal

MCU_FLAGS = -mmcs51 --model-small
FREQ_KHZ  = 11059
PORT      = /dev/cu.usbserial-110

TARGET = clock

.PHONY: all flash clean

all: $(TARGET).hex

$(TARGET).ihx: main.c
	$(CC) $(MCU_FLAGS) main.c -o $(TARGET).ihx

$(TARGET).hex: $(TARGET).ihx
	packihx $(TARGET).ihx > $(TARGET).hex

flash: $(TARGET).hex
	$(STCGAL) -P stc8g -p $(PORT) -b 2400 -t $(FREQ_KHZ) $(TARGET).hex

clean:
	rm -f *.asm *.ihx *.lk *.lst *.map *.mem *.rel *.rst *.sym *.hex

