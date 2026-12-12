include ../../environment/system.make
APPNAME = enterprise
CPU_DEBUGGER = 1
#
#       The ROMs are built in, as C arrays made from documents/ep128 : EXOS 2.1, EXDOS 1.3,
#       and BASIC 2.1 (the cartridge, unless another is chosen).
#
ROMDIR = $(ROOTDIR)../documents/ep128
ROMSOURCES = $(CURDIR)/exos_rom.c $(CURDIR)/exdos_rom.c $(CURDIR)/basic_rom.c
RUNDEPS = $(ROMSOURCES)
include $(BUILDENVDIR)board.make

$(CURDIR)/exos_rom.c: $(ROMDIR)/9256ds-0019_enter08-45-a.u2 $(ROOTDIR)scripts/bin2c.py
	$(PYTHON) $(ROOTDIR)scripts/bin2c.py $< $@ exosRom
$(CURDIR)/exdos_rom.c: $(ROMDIR)/exdos13.rom $(ROOTDIR)scripts/bin2c.py
	$(PYTHON) $(ROOTDIR)scripts/bin2c.py $< $@ exdosRom
$(CURDIR)/basic_rom.c: $(ROMDIR)/basic21.rom $(ROOTDIR)scripts/bin2c.py
	$(PYTHON) $(ROOTDIR)scripts/bin2c.py $< $@ basicRom

prepare: $(ROMSOURCES)
