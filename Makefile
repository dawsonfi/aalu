.PHONY: emulator sim sim-build sim-list sim-menu sim-clean fs_link help

SDCARD      := sdcard
PROFILES    := ./scripts/sim_profiles.sh
DEVICE      ?=
SIM_PROFILE := $(if $(DEVICE),$(DEVICE),$(shell $(PROFILES) default))
SIM_ENV     := $(shell $(PROFILES) env "$(SIM_PROFILE)" 2>/dev/null)

# A recipe's command substitution hands the script a pipe on stdout, so the
# script cannot test `[ -t 1 ]` for itself; the recipe reports it instead.
EXPORT_SIM_TTY := if [ -t 0 ] && [ -t 1 ]; then SIM_TTY=1; else SIM_TTY=0; fi; export SIM_TTY;

help:
	@echo "AALU Makefile targets:"
	@echo "  make emulator          Ask for a profile at a terminal, then build and launch it"
	@echo "  make sim               Same as make emulator (asks at a terminal, default $(SIM_PROFILE))"
	@echo "  make sim DEVICE=<name> Build and launch a device profile (see make sim-list)"
	@echo "  make sim-list          List the simulator device profiles (ALL=1 adds controller variants)"
	@echo "  make sim-menu          Pick a profile interactively, then build and launch it"
	@echo "  make sim-build         Build only — produces .pio/build/<env>/program"
	@echo "  make sim-clean         Wipe simulator build caches and on-disk SD-card cache"
	@echo ""
	@echo "Profiles: asked only when stdin and stdout are both terminals. The picker"
	@echo "  needs one too, and refuses (non-zero) instead of waiting when redirected."
	@echo "  SIM_NO_PROMPT=1        use the default profile even at a terminal"
	@echo "  DEVICE=<name>          explicit profile; never asks (make sim DEVICE=x3)"
	@echo ""
	@echo "Prereq:  brew install sdl2"
	@echo "Books:   drop EPUBs into ./$(SDCARD)/ (gitignored)"

# Headline one-shot: resolve the profile (asking only when a human is present),
# build it, ensure sdcard/ exists, mount it via the fs_ symlink, then launch.
# sim-build is invoked recursively rather than as a prerequisite: make runs
# prerequisites first, so a prompt in this recipe would come after the build.
emulator: sim
sim: $(SDCARD) fs_link
	@$(EXPORT_SIM_TTY) \
	profile=$$($(PROFILES) resolve "$(DEVICE)"); status=$$?; \
	if [ $$status -ne 0 ]; then \
	  [ $$status -eq 1 ] && echo "No profile chosen." >&2; \
	  exit $$status; \
	fi; \
	$(MAKE) sim-build DEVICE="$$profile" || exit $$?; \
	env=$$($(PROFILES) env "$$profile"); \
	echo "Launching emulator (profile: $$profile, SD card: ./$(SDCARD)/) ..."; \
	./.pio/build/$$env/program

sim-build:
	@test -n "$(SIM_ENV)" || { echo "make sim: '$(DEVICE)' is not a simulator device profile"; $(PROFILES) list; exit 1; }
	pio run -e $(SIM_ENV)

sim-list:
	@$(PROFILES) list $(if $(ALL),--all)

sim-menu:
	@$(EXPORT_SIM_TTY) \
	profile=$$($(PROFILES) menu); status=$$?; \
	if [ $$status -ne 0 ]; then \
	  [ $$status -eq 1 ] && echo "No profile chosen." >&2; \
	  exit $$status; \
	fi; \
	$(MAKE) sim DEVICE="$$profile"

$(SDCARD):
	@mkdir -p $@
	@echo "Created ./$@/ — drop EPUBs here (gitignored)."

# The crosspoint-simulator hardcodes its sandbox path to ./fs_/ (see its
# HalStorage.cpp). We expose the more intuitive ./sdcard/ to the user and
# keep fs_ as a symlink. On first run, if a real fs_/ directory exists from
# an older sim run, migrate its contents into sdcard/ before replacing.
fs_link: $(SDCARD)
	@if [ -L fs_ ]; then \
	  :; \
	elif [ -d fs_ ]; then \
	  echo "Migrating ./fs_/ → ./$(SDCARD)/ (one-time) ..."; \
	  cp -R fs_/. $(SDCARD)/; \
	  rm -rf fs_; \
	  ln -s $(SDCARD) fs_; \
	elif [ -e fs_ ]; then \
	  echo "ERROR: ./fs_ exists and is not a directory or symlink — refusing to clobber."; \
	  exit 1; \
	else \
	  ln -s $(SDCARD) fs_; \
	fi

sim-clean:
	rm -rf .pio/build/simulator* .pio/libdeps/simulator* $(SDCARD)/.crosspoint
