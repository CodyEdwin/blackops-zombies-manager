# Black Ops Zombies Manager - build system
#
# Targets:
#   make all        build GTK manager, 32-bit injector.exe and mod menu DLL
#   make manager    Linux GTK 3 launcher only
#   make injector   32-bit Windows injector helper only
#   make modmenu    32-bit Windows Dear ImGui overlay DLL only
#   make test       build and run C unit tests
#   make clean      remove build/
#
# Requirements: gcc, make, pkg-config, GTK 3 dev headers, mingw-w64-gcc (gcc,
# g++, windres) and xxd.

CC        ?= gcc
WINCC     ?= i686-w64-mingw32-gcc
WINCXX    ?= i686-w64-mingw32-g++
PKG_CONFIG?= pkg-config
XXD       ?= xxd
WINDRES   ?= i686-w64-mingw32-windres

BUILD     := build
BIN       := $(BUILD)/bin
OBJ       := $(BUILD)/obj
GEN       := $(BUILD)/gen

GLIB_CFLAGS := $(shell $(PKG_CONFIG) --cflags glib-2.0)
GLIB_LIBS   := $(shell $(PKG_CONFIG) --libs glib-2.0)
GTK_CFLAGS  := $(shell $(PKG_CONFIG) --cflags gtk+-3.0)
GTK_LIBS    := $(shell $(PKG_CONFIG) --libs gtk+-3.0)

COMMON_CPPFLAGS := -Isrc/common -Isrc/manager -Isrc/injector -Isrc/modmenu

MANAGER_CFLAGS := -std=c11 -D_GNU_SOURCE -O2 -g \
                  -Wall -Wextra -Wpedantic -Wshadow -Wformat=2 -Wstrict-prototypes \
                  -Wmissing-prototypes -Wpointer-arith -Wcast-qual \
                  $(shell $(PKG_CONFIG) --cflags glib-2.0 gtk+-3.0) \
                  $(COMMON_CPPFLAGS) -MMD -MP

WIN_CFLAGS     := -std=c11 -O2 -g -Wall -Wextra -Wpedantic -Wshadow -Wformat=2 \
                  -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN $(COMMON_CPPFLAGS) -MMD -MP
WIN_CXXFLAGS   := -std=c++17 -O2 -g -Wall -Wextra -Wpedantic -Wshadow -Wformat=2 \
                  -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -fno-exceptions -fno-rtti \
                  -Isrc/modmenu -Isrc/common -Ithird_party/imgui \
                  -Ithird_party/imgui/backends -Ithird_party/imgui/misc/cpp -MMD -MP
IMGUI_CXXFLAGS := $(WIN_CXXFLAGS) -Wno-unused-parameter -Wno-missing-field-initializers \
                  -Wno-cast-function-type -Wno-unused-function

# --------------------------------------------------------------------------
# Source lists
# --------------------------------------------------------------------------

MANAGER_SRCS := \
    src/manager/main.c \
    src/manager/zm_paths.c \
    src/manager/zm_config.c \
    src/manager/zm_maps.c \
    src/manager/zm_launch.c \
    src/manager/zm_process.c \
    src/manager/zm_launcher.c \
    src/manager/zm_ui_theme.c \
    src/manager/zm_ui.c \
    src/manager/zm_ui_maps.c \
    src/manager/zm_ui_hotkeys.c \
    src/manager/zm_ui_settings.c \
    src/manager/zm_ui_about.c

MANAGER_OBJS := $(patsubst src/manager/%.c,$(OBJ)/manager/%.o,$(MANAGER_SRCS))
CSS_GEN_C    := $(GEN)/zm_css.c
CSS_GEN_OBJ  := $(OBJ)/manager/zm_css.o

CORE_SRCS := \
    src/manager/zm_paths.c \
    src/manager/zm_config.c \
    src/manager/zm_maps.c \
    src/manager/zm_launch.c \
    src/manager/zm_process.c
CORE_OBJS := $(patsubst src/manager/%.c,$(OBJ)/manager/%.o,$(CORE_SRCS))
TEST_CORE_OBJ := $(OBJ)/tests/test_manager_core.o

INJECTOR_SRCS := \
    src/injector/main.c \
    src/injector/process.c \
    src/injector/injection.c \
    src/injector/log.c
INJECTOR_OBJS := $(patsubst src/injector/%.c,$(OBJ)/injector/%.o,$(INJECTOR_SRCS))

MODMENU_SRCS := \
    src/modmenu/dllmain.cpp \
    src/modmenu/log.cpp \
    src/modmenu/config.cpp \
    src/modmenu/hotkeys.cpp \
    src/modmenu/memory.cpp \
    src/modmenu/game_bridge.cpp \
    src/modmenu/cheats.cpp \
    src/modmenu/hooks.cpp \
    src/modmenu/overlay.cpp \
    src/modmenu/mod_menu.cpp \
    src/modmenu/world.cpp \
    src/modmenu/aimbot.cpp \
    src/modmenu/esp.cpp \
    src/modmenu/memory_cheats.cpp \
    src/modmenu/dvar_tunables.cpp \
    src/modmenu/jump_boost.cpp \
    src/modmenu/chams.cpp \
    src/modmenu/lobby.cpp \
    src/modmenu/game_modes.cpp
MODMENU_OBJS := $(patsubst src/modmenu/%.cpp,$(OBJ)/modmenu/%.o,$(MODMENU_SRCS))
MODMENU_RES_OBJ := $(OBJ)/modmenu/modmenu_res.o

IMGUI_SRCS := \
    third_party/imgui/imgui.cpp \
    third_party/imgui/imgui_draw.cpp \
    third_party/imgui/imgui_tables.cpp \
    third_party/imgui/imgui_widgets.cpp \
    third_party/imgui/backends/imgui_impl_dx9.cpp \
    third_party/imgui/backends/imgui_impl_win32.cpp \
    third_party/imgui/misc/cpp/imgui_stdlib.cpp
IMGUI_OBJS := $(patsubst third_party/imgui/%.cpp,$(OBJ)/imgui/%.o,$(IMGUI_SRCS))

# --------------------------------------------------------------------------
# Phony targets
# --------------------------------------------------------------------------

.PHONY: all manager injector modmenu zmtool test clean dirs

all: manager injector modmenu zmtool

manager: $(BIN)/zombies-manager $(BIN)/blackops-zombies-manager.svg

injector: $(BIN)/injector.exe

modmenu: $(BIN)/zombies_modmenu.dll

# Unofficial modding CLI (mode scaffolding/validation + FastFile header info).
zmtool: $(BIN)/zmtool

$(BIN)/zmtool: tools/zmtool/zmtool.c | dirs
	$(CC) -std=c11 -D_GNU_SOURCE -O2 -g -Wall -Wextra -Wpedantic -Wshadow -Wformat=2 \
	    -Wstrict-prototypes -Wmissing-prototypes $< -o $@ -lz

test: $(BIN)/test_manager_core
	$(BIN)/test_manager_core

dirs:
	@mkdir -p $(BIN) $(GEN) $(OBJ)/manager $(OBJ)/injector $(OBJ)/modmenu \
	          $(OBJ)/imgui/backends $(OBJ)/imgui/misc/cpp $(OBJ)/tests

clean:
	rm -rf $(BUILD)

# --------------------------------------------------------------------------
# Generated CSS embedded in the manager
# --------------------------------------------------------------------------

$(CSS_GEN_C): assets/style.css | dirs
	$(XXD) -i -n zm_embedded_css $< > $@

$(CSS_GEN_OBJ): $(CSS_GEN_C) | dirs
	$(CC) -O2 -c $< -o $@

# --------------------------------------------------------------------------
# Linux GTK 3 manager
# --------------------------------------------------------------------------

$(BIN)/zombies-manager: $(MANAGER_OBJS) $(CSS_GEN_OBJ) | dirs
	$(CC) $(CFLAGS) $(MANAGER_OBJS) $(CSS_GEN_OBJ) -o $@ $(GTK_LIBS) $(GLIB_LIBS)

$(OBJ)/manager/%.o: src/manager/%.c | dirs
	$(CC) $(MANAGER_CFLAGS) -c $< -o $@

$(BIN)/blackops-zombies-manager.svg: assets/blackops-zombies-manager.svg | dirs
	cp $< $@

# --------------------------------------------------------------------------
# Native core unit tests
# --------------------------------------------------------------------------

$(OBJ)/tests/test_manager_core.o: tests/test_manager_core.c | dirs
	$(CC) -std=c11 -D_GNU_SOURCE -O2 -g -Wall -Wextra -Wpedantic -Wshadow \
	      $(GLIB_CFLAGS) $(COMMON_CPPFLAGS) -MMD -MP -c $< -o $@

$(BIN)/test_manager_core: $(TEST_CORE_OBJ) $(CORE_OBJS) | dirs
	$(CC) $(CFLAGS) $^ -o $@ $(GLIB_LIBS)

# --------------------------------------------------------------------------
# 32-bit Windows injector helper
# --------------------------------------------------------------------------

$(BIN)/injector.exe: $(INJECTOR_OBJS) | dirs
	$(WINCC) $(WIN_CFLAGS) $(INJECTOR_OBJS) -o $@ -static-libgcc -lpsapi -lshell32

$(OBJ)/injector/%.o: src/injector/%.c | dirs
	$(WINCC) $(WIN_CFLAGS) -c $< -o $@

# --------------------------------------------------------------------------
# 32-bit Windows mod menu DLL
# --------------------------------------------------------------------------

$(MODMENU_RES_OBJ): src/modmenu/modmenu.rc src/modmenu/font_resources.h \
                    assets/fonts/AlegreyaSans-Regular.ttf assets/fonts/AlegreyaSans-Bold.ttf | dirs
	$(WINDRES) -I src/modmenu -I assets/fonts -i $< -o $@

$(BIN)/zombies_modmenu.dll: $(MODMENU_OBJS) $(MODMENU_RES_OBJ) $(IMGUI_OBJS) src/modmenu/zombies_modmenu.def | dirs
	$(WINCXX) $(WIN_CXXFLAGS) -shared -o $@ $(MODMENU_OBJS) $(MODMENU_RES_OBJ) $(IMGUI_OBJS) \
	    src/modmenu/zombies_modmenu.def \
	    -static -ld3d9 -ldxgi -ldwmapi -lxinput -luser32 -lgdi32 -lpsapi -lole32

$(OBJ)/modmenu/%.o: src/modmenu/%.cpp | dirs
	$(WINCXX) $(WIN_CXXFLAGS) -c $< -o $@

$(OBJ)/imgui/%.o: third_party/imgui/%.cpp | dirs
	@mkdir -p $(dir $@)
	$(WINCXX) $(IMGUI_CXXFLAGS) -c $< -o $@

-include $(MANAGER_OBJS:.o=.d) $(TEST_CORE_OBJ:.o=.d) $(INJECTOR_OBJS:.o=.d) \
         $(MODMENU_OBJS:.o=.d) $(IMGUI_OBJS:.o=.d)
