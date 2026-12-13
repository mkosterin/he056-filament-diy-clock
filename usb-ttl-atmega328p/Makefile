MCU      = atmega328p
F_CPU    = 16000000UL
PORT     = /dev/cu.usbserial-110
BAUD     = 57600
PROGRAMMER = arduino

TARGET   = firmware
SRCS     = $(wildcard *.c *.cpp)
OBJS     = $(patsubst %.c,%.o,$(patsubst %.cpp,%.o,$(SRCS)))

CC       = avr-gcc
CXX      = avr-g++
OBJCOPY  = avr-objcopy
SIZE     = avr-size
AVRDUDE  = avrdude

CFLAGS   = -mmcu=$(MCU) -DF_CPU=$(F_CPU) -Os -Wall -Wextra -ffunction-sections -fdata-sections
CXXFLAGS = $(CFLAGS) -std=c++17 -fno-exceptions -fno-rtti
LDFLAGS  = -mmcu=$(MCU) -Wl,--gc-sections

.PHONY: all flash monitor clean

all: $(TARGET).hex

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(TARGET).elf: $(OBJS)
	$(CC) $(LDFLAGS) $(OBJS) -o $@
	$(SIZE) --format=avr --mcu=$(MCU) $@

$(TARGET).hex: $(TARGET).elf
	$(OBJCOPY) -O ihex -R .eeprom $< $@

flash: $(TARGET).hex
	$(AVRDUDE) -v -p $(MCU) -c $(PROGRAMMER) -P $(PORT) -b $(BAUD) -D -U flash:w:$<:i

monitor:
	screen $(PORT) $(BAUD)

clean:
	rm -f $(OBJS) $(TARGET).elf $(TARGET).hex

