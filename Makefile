.PHONY: clean run


ifeq ($(OS),Windows_NT)
    HOST := windows
else
    HOST := $(shell uname -s | tr '[:upper:]' '[:lower:]')
endif

# If target platform isn't specified, default to current OS
ifndef $(PLAT)
    PLAT := $(HOST)
endif


default: $(PLAT)

# Shortcuts for default platform
sdl2:
	$(MAKE) $(PLAT) BUILD_SDL2=1
sdl3:
	$(MAKE) $(PLAT) BUILD_SDL3=1
terminal:
	$(MAKE) $(PLAT) BUILD_TERMINAL=1
release:
	$(MAKE) $(PLAT) RELEASE=1


ifeq ($(HOST),linux)
    JOBS := $(shell nproc)
else ifeq ($(HOST),darwin)
    JOBS := $(shell sysctl -n hw.logicalcpu)
else ifeq ($(HOST),windows)
    JOBS := $(NUMBER_OF_PROCESSORS)
endif
# default to 1 job across all cores
# (if -j is provided without an argument, make tries building EVERYTHING all at once)
ifeq ($(strip $(JOBS)),)
    JOBS := 1
endif


# Build for the specified platform
#   "$(filter-out $@, $(MAKECMDGOALS))" is used to get all goals except the current one
# that way, e.g. "make freebsd clean" invokes freebsd makefile with 'clean' goal
define make_platform
	$(MAKE) -f $(1) $(filter-out $@,$(MAKECMDGOALS)) -j $(JOBS)
endef

linux:
	$(call make_platform,misc/makefiles/linux.mk)
windows:
	$(call make_platform,misc/makefiles/windows.mk)

# Mobile systems
android:
	$(call make_platform,misc/android/Makefile)

###########################################################
# Global shared/common makefile rules
###########################################################
# Cleans up built files (except when clean goal is from e.g 'make freebsd clean')
ifeq ($(MAKECMDGOALS),clean)
clean:
	$(MAKE) $(PLAT) clean
else
clean:
	@echo "NOTE: Skipping 'clean' due to not being the only goal (all goals: $(MAKECMDGOALS))"
endif

# Compiles for platform and then runs it
ifeq ($(MAKECMDGOALS),run)
run:
	$(MAKE) $(PLAT) run
else
run:
	@echo "NOTE: Skipping 'run' due to not being the only goal (all goals: $(MAKECMDGOALS))"
endif

# Compiles for platform and then produces a distributable version
ifeq ($(MAKECMDGOALS),dist)
dist:
	$(MAKE) $(PLAT) dist
else
dist:
	@echo "NOTE: Skipping 'dist' due to not being the only goal (all goals: $(MAKECMDGOALS))"
endif