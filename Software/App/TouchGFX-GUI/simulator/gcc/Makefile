# Helper macros to convert spaces into question marks and back again
e := 
sp := $(e) $(e)
qs = $(subst ?,$(sp),$1)
sq = $(subst $(sp),?,$1)

# Get name of this Makefile (avoid getting word 0 and a starting space)
makefile_name := $(wordlist 1,1000,$(MAKEFILE_LIST))

# Get path of this Makefile
makefile_path := $(call qs,$(dir $(call sq,$(abspath $(call sq,$(makefile_name))))))

# Get path where the Application is
application_path := $(call qs,$(abspath $(call sq,$(makefile_path)../..)))

.PHONY: clean assets all

ifneq ($(words $(makefile_path))$(words $(MAKEFILE_LIST)),11)
all clean assets:
$(error Spaces not allowed in path)
else

# The time zone table that Settings > Clock lists
ADDITIONAL_SOURCES := ../../Libs/Source/Components/Time/TimeZoneData.cpp ../../Libs/Source/Components/Time/TimeZoneTable.cpp
# The same extra include paths as simulator/msvs/Application.vcxproj
ADDITIONAL_INCLUDE_PATHS := ../../../SDK/Libs/Header ../../Libs/Header ../../Libs/Header/Components ../../ThirdParty/Nayuki
ADDITIONAL_LIBRARY_PATHS := 
ADDITIONAL_LIBRARIES :=
export ADDITIONAL_SOURCES ADDITIONAL_INCLUDE_PATHS ADDITIONAL_LIBRARY_PATHS ADDITIONAL_LIBRARIES

# MinGW only: unoptimised, gui/src/model/Model.cpp instantiates so many
# std::variant helpers that the section names overflow the COFF string table
# ("file too big", even with -Wa,-mbig-obj). -Og inlines most of them and
# keeps the build debuggable.
# --eval runs before the generated Makefile is read, which only appends
# (+=) to these two variables, so its flags and Designer's user_cflags are
# kept. It travels in MAKEFLAGS, so it also reaches the generated
# Makefile's own recursive make; an exported variable doesn't, because
# MSYS's sh upper-cases inherited variable names. Written without spaces,
# which MinGW make would split. Objects don't depend on these flags: after
# changing them, run "clean" first.
ifeq ($(OS),Windows_NT)
extra_make_flags := --eval=c_compiler_options+=-Og --eval=cpp_compiler_options+=-Og
endif

all: $(filter assets,$(MAKECMDGOALS))
all assets: $(filter clean,$(MAKECMDGOALS))
all clean assets:
	@$(MAKE) -r -f generated/simulator/gcc/Makefile -s $(MFLAGS) $(extra_make_flags) $@ -C "$(application_path)"
	@# UNA Watch housings for SDK/Simulator/WatchHAL.hpp (F4 cycles them).
	@# Each file is tested, so a Skins folder with none copies nothing, as
	@# the MSVS build does; a copy that fails stops the build. Needs a POSIX
	@# shell, like the generated Makefile.
	@skins="$(application_path)/../../../SDK/Utilities/Simulator/Skins"; \
	if [ "$@" = all ] && [ -d "$$skins" ]; then \
		for f in "$$skins"/landscape_*.png; do \
			if [ -e "$$f" ]; then cp "$$f" "$(application_path)/build/bin/" || exit 1; fi; \
		done; \
	fi
endif

