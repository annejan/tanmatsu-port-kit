# SPDX-FileCopyrightText: 2024 Nicolai Electronics
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: CC0-1.0
#
# tanmatsu-port-kit: the badge targets of a Tanmatsu port's Makefile.
#
#   include path/to/tanmatsu-port-kit/port-kit.mk
#
# at the end of the Makefile, after APP_SLUG, APP_TITLE, APP_REVISION, BUILD,
# DEVICE, IDF_SOURCE and IDF_PARAMS are set, and with the Makefile's own
# badgelink, install, install-metadata, install-sd, run, flash, flashmonitor,
# erase and monitor targets removed: this file has them.
#
# A Tanmatsu app goes onto the badge over badgelink, through the launcher's
# USB mode, never over a serial port. On a Tanmatsu, idf.py flash writes over
# the bootloader and the launcher, and badgelink goes with them; and
# /dev/ttyACM0 can be the radio's console, which resets the radio and the
# running badge when it is opened. So flash, flashmonitor and erase refuse
# for DEVICE=tanmatsu. Reading the P4's console is welcome: monitor needs its
# tty named (P4PORT) and does not reset the chip.
#
# From tanmatsu-snes (Makefile, 8a0f99a: badgelink, install, install-metadata,
# install-sd, run) and tanmatsu-c64 (Makefile, 6a1c065: BADGELINKPORT and the
# serial guard), which both come from Nicolai Electronics' tanmatsu-template
# (CC0-1.0).

BADGELINK_DIR ?= badgelink
APP_DIR ?= /int/apps/$(APP_SLUG)
SD_APP_DIR ?= /sd/apps/$(APP_SLUG)
APP_EXECUTABLE ?= application.bin
BIN ?= $(BUILD)/application.bin

# Badgelink finds the badge over libusb by itself. Set BADGELINKPORT to a tty
# or to host:port (a badgenet proxy) to reach it another way.
BADGELINKPORT ?=
BADGELINK_CONN := $(if $(BADGELINKPORT),$(if $(shell echo '$(BADGELINKPORT)' | grep -E '^[^/]+:[0-9]+$$'),--tcp,--port) $(BADGELINKPORT))
BADGELINK := cd $(BADGELINK_DIR)/tools && ./badgelink.sh $(BADGELINK_CONN)

# Badgelink refuses a slug longer than 47 bytes.
.PHONY: tpk-check-slug
tpk-check-slug:
	if [ -z "$(APP_SLUG)" ]; then echo "Set APP_SLUG (com.<owner>.<game>, lower case)." >&2; exit 1; fi
	if [ $$(printf '%s' "$(APP_SLUG)" | wc -c) -gt 47 ]; then echo "APP_SLUG $(APP_SLUG) is longer than 47 bytes: badgelink refuses it." >&2; exit 1; fi

# Badgelink: install on the badge through the launcher's USB mode
.PHONY: badgelink
badgelink:
	rm -rf $(BADGELINK_DIR)
	git clone https://github.com/badgeteam/esp32-component-badgelink.git $(BADGELINK_DIR)
	cd $(BADGELINK_DIR)/tools; ./install.sh

# An upload replaces the app of the same slug. AppFS deletes the old copy
# before it looks for room, so an upload that fails for lack of room has
# already removed it. `badgelink/tools/badgelink.sh appfs usage` shows the
# room. The badge may be shared with other sessions: agree on who holds it.
.PHONY: install
install: tpk-check-slug build install-metadata
	$(BADGELINK) appfs upload $(APP_SLUG) "$(APP_TITLE)" $(APP_REVISION) $(abspath $(BUILD)/application.bin)

# metadata/ is optional: only the files that are there go up. "fs mkdir" on
# a folder that exists fails; that is fine here.
.PHONY: install-metadata
install-metadata: tpk-check-slug
	if [ -f metadata/metadata.json ]; then \
		($(BADGELINK) fs mkdir $(APP_DIR)) || true; \
		for f in metadata.json icon16.png icon32.png icon64.png; do \
			if [ -f metadata/$$f ]; then ($(BADGELINK) fs upload $(APP_DIR)/$$f $(abspath metadata)/$$f) || exit 1; fi; \
		done; \
	fi

# Install on the SD card instead of in AppFS. The launcher lists the app from
# $(SD_APP_DIR) and copies the binary into AppFS when it starts. BIN= names
# another binary, such as a release download. "fs mkdir" on a folder that
# exists makes badgelink time out, hence "fs stat" first. After a new binary
# on the card: "appfs delete $(APP_SLUG)", or the launcher starts the old copy.
.PHONY: install-sd
install-sd: tpk-check-slug $(if $(filter $(BUILD)/application.bin,$(BIN)),build)
	for dir in /sd/apps $(SD_APP_DIR); do \
		($(BADGELINK) fs stat $$dir > /dev/null 2>&1) || ($(BADGELINK) fs mkdir $$dir); \
	done; \
	for f in metadata.json icon16.png icon32.png icon64.png; do \
		if [ -f metadata/$$f ]; then ($(BADGELINK) fs upload $(SD_APP_DIR)/$$f $(abspath metadata)/$$f); fi; \
	done; \
	$(BADGELINK) fs upload $(SD_APP_DIR)/$(APP_EXECUTABLE) $(abspath $(BIN))

# Starts the app by its slug. The badge then leaves USB mode: the next upload
# needs the launcher again (leave the app, press the purple diamond).
.PHONY: run
run: tpk-check-slug
	$(BADGELINK) start $(APP_SLUG)

# Serial flashing, for boards without a launcher. Refused on a Tanmatsu.
.PHONY: tpk-no-serial
tpk-no-serial:
	if [ "$(DEVICE)" = "tanmatsu" ]; then echo "Refusing to flash a Tanmatsu over serial: idf.py flash overwrites the bootloader and the launcher, and /dev/ttyACM* may be the radio's console, which crashes the badge when esptool opens it. Use 'make install' and 'make run'. To read the console: make monitor P4PORT=<the tty p4port.sh prints>." >&2; exit 1; fi

.PHONY: flash
flash: tpk-no-serial build
	source "$(IDF_SOURCE)" && idf.py $(IDF_PARAMS) flash -p $(PORT)

.PHONY: flashmonitor
flashmonitor: tpk-no-serial build
	source "$(IDF_SOURCE)" && idf.py $(IDF_PARAMS) flash -p $(PORT) monitor

.PHONY: erase
erase: tpk-no-serial
	source "$(IDF_SOURCE)" && idf.py $(IDF_PARAMS) erase-flash -p $(PORT)

# The P4's console, read without a reset (--no-reset keeps DTR and RTS low).
# On a Tanmatsu, name the P4's tty: the C6 radio's console has the same USB
# id, so a guess is refused. The tanmatsu skill's scripts/p4port.sh prints it
# (learned once in BadgeLink mode):
#   make monitor P4PORT=$(p4port.sh)
# scripts/p4console.py reads it without ESP-IDF.
.PHONY: monitor
monitor:
	if [ "$(DEVICE)" = "tanmatsu" ]; then \
		if [ -z "$(P4PORT)" ]; then echo "make monitor on a Tanmatsu needs the P4's tty: make monitor P4PORT=<the tty p4port.sh prints> (tanmatsu skill, scripts/p4port.sh). /dev/ttyACM0 may be the radio's console." >&2; exit 1; fi; \
		source "$(IDF_SOURCE)" && idf.py $(IDF_PARAMS) -p "$(P4PORT)" monitor --no-reset; \
	else \
		source "$(IDF_SOURCE)" && idf.py $(IDF_PARAMS) monitor -p $(PORT); \
	fi
