#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>/devkitpro")
endif

TOPDIR ?= .
include $(DEVKITPRO)/libnx/switch_rules

#---------------------------------------------------------------------------------
# Metadata for Switch Homebrew (.nro / .nacp)
#---------------------------------------------------------------------------------
TARGET		:=	FNS-Doctor
BUILD		:=	build
SOURCES		:=	source ../common/source
INCLUDES	:=	include ../common/include
ROMFS		:=	romfs

APP_TITLE	:=	FNS Doctor
APP_AUTHOR	:=	FNS
APP_VERSION	:=	1.0.1
ICON		:=	icon.jpg

#---------------------------------------------------------------------------------
# Compiler & Linker Flags
#---------------------------------------------------------------------------------
ARCH		:=	-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE

CFLAGS		:=	-g -Wall -Wno-unused-parameter -O2 -ffunction-sections -fdata-sections \
				$(ARCH) $(DEFINES) \
				$(INCLUDE) \
				-I$(PORTLIBS)/include \
				-I$(PORTLIBS)/include/SDL2 \
				-D__SWITCH__

CXXFLAGS	:=	$(CFLAGS) -std=gnu++17 -fno-rtti -fno-exceptions

ASFLAGS		:=	-g $(ARCH)
LDFLAGS		:=	-specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,--gc-sections -Wl,-Map,$(notdir $*.map)

LIBS		:=	-lSDL2_ttf -lSDL2 \
				-lharfbuzz -lfreetype -lpng16 -lbz2 -lz \
				-lEGL -lglapi -ldrm_nouveau \
				-lpthread -lm -lnx

LIBDIRS		:=	$(PORTLIBS) $(LIBNX)

#---------------------------------------------------------------------------------
# Build boilerplate
#---------------------------------------------------------------------------------
ifneq ($(IN_BUILD_DIR),1)

export OUTPUT	:=	../$(TARGET)
export TOPDIR	:=	..

export VPATH	:=	$(foreach dir,$(SOURCES),../$(dir))

export DEPSDIR	:=	.

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))

export LD		:=	$(CXX)
export OFILES	:=	$(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)
export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I"$(CURDIR)/$(dir)") \
					$(foreach dir,$(LIBDIRS),-I"$(dir)/include") \
					-I"$(CURDIR)/$(BUILD)"

export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L"$(dir)/lib")

export NROFLAGS	:=	--icon="../$(ICON)" --nacp="../$(TARGET).nacp" --romfsdir="../$(ROMFS)"

.PHONY: $(BUILD) clean all

all: $(BUILD)

$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f ../Makefile IN_BUILD_DIR=1

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).nro $(TARGET).nacp $(TARGET).elf

else

.PHONY: all

DEPENDS	:=	$(OFILES:.o=.d)

all: $(OUTPUT).nro

$(OUTPUT).nro: $(OUTPUT).elf $(OUTPUT).nacp
	@elf2nro $< $@ $(NROFLAGS)
	@echo built ... $(notdir $@)

$(OUTPUT).elf: $(OFILES)

-include $(DEPENDS)

endif
