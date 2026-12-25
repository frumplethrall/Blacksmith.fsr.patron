# Standalone Blacksmith Patron: fsr.patron
# Builds strictly against an installed Blacksmith SDK (zero Blacksmith repo access).

BLACKSMITH_SDK      ?= $(HOME)/Library/Application Support/Blacksmith/SDK
PATRONS_INSTALL_DIR ?= $(HOME)/Library/Application Support/Blacksmith/Patrons
DESTDIR             ?=
RELEASE_DIR         ?= $(abspath $(CURDIR)/../..)/Release Build

_BS_SP              := $(subst ,, )
include $(subst $(_BS_SP),\$(_BS_SP),$(BLACKSMITH_SDK))/share/blacksmith-sdk.mk

PATRON_NAME     := fsr
PATRON_TITLE    := AMD FSR Upscaler Patron
PATRON_VERSION  := 0.2.1.0
PATRON_PROVIDES := polish.fsr, guest.rpc.fsr
PATRON_REQUIRES := 

BUILD      := build
OBJ        := $(BUILD)/obj
WINE_DIR   := $(BUILD)/wine
WINE_EC    := $(WINE_DIR)/arm64ec
WINE_X64   := $(WINE_DIR)/x64
BUNDLE     := $(BUILD)/$(PATRON_NAME).patron
BUNDLE_BIN := $(BUNDLE)/Contents/MacOS/$(PATRON_NAME)

C_SRCS     := src/p_fsr_core.c src/p_fsr_selftest.c
OBJS       := $(patsubst src/%.c,$(OBJ)/%.o,$(C_SRCS))
ENTRY_OBJ  := $(OBJ)/p_entry_$(PATRON_NAME).o
LOCAL_INC  := -Iinclude -Isrc -Iwine

BS_PE_EC_NM   := $(shell printf '%s' "$(BS_PE_EC_CC)" | sed 's/-gcc$$/-nm/')
WINE_EC_OBJS  := $(OBJ)/ec_bs_wine_patron_bridge.o $(OBJ)/ec_p_fsr_pe.o
WINE_EC_DLLS  := $(WINE_EC)/amd_fidelityfx_vk.dll
WINE_X64_OBJS := $(if $(BS_PE_X64_CC),$(OBJ)/x64_bs_wine_patron_bridge.o $(OBJ)/x64_p_fsr_pe.o,)
WINE_X64_DLLS := $(if $(BS_PE_X64_CC),$(WINE_X64)/amd_fidelityfx_vk.dll,)
WINE_ALL_DLLS := $(WINE_EC_DLLS) $(WINE_X64_DLLS)

.PHONY: all audit test install release clean

all: $(BUNDLE_BIN)

$(OBJ) $(BUILD) $(WINE_EC) $(WINE_X64):
	@mkdir -p $@

$(OBJ)/%.o: src/%.c | $(OBJ)
	$(BS_CC) $(BS_PATRON_CFLAGS) $(LOCAL_INC) -MMD -MP -c $< -o $@

$(ENTRY_OBJ): $(BS_SDK_ENTRY_C_MK) | $(OBJ)
	$(BS_CC) $(BS_PATRON_CFLAGS) -DBS_PATRON_ENTRY_FN=p_$(PATRON_NAME)_get_contract_v1 \
		-DBS_PATRON_META_STEM='"$(PATRON_NAME)"' -DBS_PATRON_META_TITLE='"$(PATRON_TITLE)"' \
		-c "$<" -o $@

$(OBJ)/ec_bs_wine_patron_bridge.o: $(BS_SDK_WINE_BRIDGE_C_MK) | $(OBJ)
	@test -n "$(BS_PE_EC_CC)" || { echo "[FAIL] arm64ec-w64-mingw32-gcc not found (set BS_PE_EC_CC or LLVM_MINGW_BIN)"; exit 1; }
	"$(BS_PE_EC_CC)" $(BS_PE_CFLAGS) -c "$<" -o $@

$(OBJ)/ec_p_fsr_pe.o: wine/p_fsr_pe.c wine/p_fsr_rpc.h | $(OBJ)
	"$(BS_PE_EC_CC)" $(BS_PE_CFLAGS) -Iwine -c "$<" -o $@

$(WINE_EC)/amd_fidelityfx_vk.dll: $(OBJ)/ec_bs_wine_patron_bridge.o $(OBJ)/ec_p_fsr_pe.o wine/amd_fidelityfx_vk.def | $(WINE_EC)
	"$(BS_PE_EC_CC)" $(BS_PE_CFLAGS) $(BS_PE_EC_LDFLAGS) $^ -o $@

$(OBJ)/x64_bs_wine_patron_bridge.o: $(BS_SDK_WINE_BRIDGE_C_MK) | $(OBJ)
	"$(BS_PE_X64_CC)" $(BS_PE_CFLAGS) -c "$<" -o $@

$(OBJ)/x64_p_fsr_pe.o: wine/p_fsr_pe.c wine/p_fsr_rpc.h | $(OBJ)
	"$(BS_PE_X64_CC)" $(BS_PE_CFLAGS) -Iwine -c "$<" -o $@

$(WINE_X64)/amd_fidelityfx_vk.dll: $(OBJ)/x64_bs_wine_patron_bridge.o $(OBJ)/x64_p_fsr_pe.o wine/amd_fidelityfx_vk.def | $(WINE_X64)
	"$(BS_PE_X64_CC)" $(BS_PE_CFLAGS) $(BS_PE_X64_LDFLAGS) $^ -o $@

$(BUNDLE_BIN): $(OBJS) $(ENTRY_OBJ) $(BS_SDK_HOST_LIB_MK) $(WINE_ALL_DLLS) wine/fsr_wine.conf fsr.test | $(BUILD)
	$(BS_CC) $(BS_PATRON_LDFLAGS) -o $(OBJ)/$(PATRON_NAME).bin $(OBJS) $(ENTRY_OBJ) "$(BS_SDK_HOST_LIB)"
	"$(BS_SDK_PACK)" --name "$(PATRON_NAME)" --bin "$(OBJ)/$(PATRON_NAME).bin" --out "$(BUNDLE)" \
		--title "$(PATRON_TITLE)" --version "$(PATRON_VERSION)" \
		--min-sdk "$(BS_PATRON_MIN_SDK)" \
		--provides "$(PATRON_PROVIDES)" --requires "$(PATRON_REQUIRES)" \
		--wine-dir "$(WINE_DIR)" --wine-conf "wine/fsr_wine.conf" --test "fsr.test"
	@rm -f "$(OBJ)/$(PATRON_NAME).bin"

audit: all
	@test -f $(BUNDLE_BIN) || { echo "[FAIL] missing $(BUNDLE_BIN)"; exit 1; }
	@test -f $(BUNDLE)/Contents/Info.plist || { echo "[FAIL] missing Info.plist"; exit 1; }
	@test -f $(BUNDLE)/Contents/Resources/manifest.conf || { echo "[FAIL] missing manifest.conf"; exit 1; }
	@test -f $(BUNDLE)/Contents/Resources/fsr.test || { echo "[FAIL] missing fsr.test"; exit 1; }
	@grep -qx 'version = $(PATRON_VERSION)' $(BUNDLE)/Contents/Resources/manifest.conf || { echo "[FAIL] manifest version != $(PATRON_VERSION)"; exit 1; }
	@grep -qx 'min_sdk_version = $(BS_PATRON_MIN_SDK)' $(BUNDLE)/Contents/Resources/manifest.conf || { echo "[FAIL] manifest min_sdk_version != $(BS_PATRON_MIN_SDK)"; exit 1; }
	@[ "$$(plutil -extract BSFullVersion raw $(BUNDLE)/Contents/Info.plist 2>/dev/null)" = "$(PATRON_VERSION)" ] || { echo "[FAIL] Info.plist BSFullVersion != $(PATRON_VERSION)"; exit 1; }
	@otool -hv $(BUNDLE_BIN) | grep -q 'BUNDLE' || { echo "[FAIL] $(BUNDLE_BIN) is not MH_BUNDLE"; exit 1; }
	@exp=$$(nm -gU $(BUNDLE_BIN) | awk '{print $$3}' | sort); \
	  [ "$$exp" = "_bs_forge_plugin_get_abi_v1" ] || { echo "[FAIL] bad exports: $$exp"; exit 1; }
	@bad_fw=$$(otool -L $(BUNDLE_BIN) | tail -n +2 | grep -E '/System/Library/Frameworks/' || true); \
	  [ -z "$$bad_fw" ] || { echo "[FAIL] forbidden Apple framework: $$bad_fw"; exit 1; }
	@bad_dep=$$(otool -L $(BUNDLE_BIN) | tail -n +2 | grep -vE '^[[:space:]]*(/usr/lib/|@rpath/|@loader_path/)' || true); \
	  [ -z "$$bad_dep" ] || { echo "[FAIL] unexpected dylib dep: $$bad_dep"; exit 1; }
	@otool -L $(BUNDLE_BIN) | tail -n +2 | awk '{print $$1}' | grep -qx '@rpath/blacksmith.bsmith' || { echo "[FAIL] missing @rpath/blacksmith.bsmith dep"; exit 1; }
	@bad_dylib=$$(otool -L $(BUNDLE_BIN) | tail -n +2 | awk '{print $$1}' | grep '\.dylib$$' | grep -vE '^(/System/|/usr/lib/)' || true); \
	  [ -z "$$bad_dylib" ] || { echo "[FAIL] legacy non-system .dylib dep (must use .bsmith): $$bad_dylib"; exit 1; }
	@if nm -u $(BUNDLE_BIN) | grep -E '_bs_(core|host|ingress|window|surface_window|anvil|tongs|cast|smelter)_|_core_(sync|resource|shader|cmd|polish|display)_'; then \
	  echo "[FAIL] forbidden direct Blacksmith internal symbol import!"; exit 1; \
	fi
	@if nm -m $(OBJS) $(ENTRY_OBJ) | grep -E '__DATA,__(data|bss|common)' | grep -v '__DATA,__const' | grep -v 'non-external ltmp'; then \
	  echo "[FAIL] Rule-6 mutable global detected!"; exit 1; \
	fi
	@test -f $(BUNDLE)/Contents/Resources/wine/arm64ec/amd_fidelityfx_vk.dll || { echo "[FAIL] missing bundled arm64ec/amd_fidelityfx_vk.dll"; exit 1; }
	@grep -q '^wine_dlls =' $(BUNDLE)/Contents/Resources/manifest.conf || { echo "[FAIL] missing wine_dlls in manifest.conf"; exit 1; }
	@if "$(BS_PE_EC_NM)" -u $(WINE_EC_OBJS) | grep -E '(^|[[:space:]])_?(memcpy|memmove|memset|malloc|calloc|realloc|free)$$'; then \
	  echo "[FAIL] forbidden CRT mem/heap reloc in ARM64EC PE object!"; exit 1; \
	fi
	@codesign --verify --deep --strict $(BUNDLE) || { echo "[FAIL] codesign verify failed"; exit 1; }
	@python3 "$(BS_SDK_SOURCE_AUDIT)" --check-source blacksmith-source.json --patron-manifest "$(BUNDLE)/Contents/Resources/manifest.conf" --version-header "$(BS_SDK_INCDIR)/bs_abi_version.h"
	@echo "[PASS] $(PATRON_NAME).patron standalone SDK audit clean (MH_BUNDLE, 1 export, 0 frameworks, 0 globals, Wine PE bundled, source manifest & codesign OK)"

test: all
	$(BS_CC) $(BS_HOST_CFLAGS) -Iinclude -Iwine tests/test_p_fsr_gpu.c $(OBJS) $(BS_HOST_LDFLAGS) -o $(BUILD)/test_p_fsr_gpu
	MTL_DEBUG_LAYER=1 $(BUILD)/test_p_fsr_gpu

install: all
	@mkdir -p "$(DESTDIR)$(PATRONS_INSTALL_DIR)"
	@rm -rf "$(DESTDIR)$(PATRONS_INSTALL_DIR)/$(PATRON_NAME).patron"
	@cp -R "$(BUNDLE)" "$(DESTDIR)$(PATRONS_INSTALL_DIR)/"
	@echo "[OK] Installed $(PATRON_NAME).patron -> $(DESTDIR)$(PATRONS_INSTALL_DIR)/"

release: audit
	@mkdir -p "$(RELEASE_DIR)/Patrons" "$(BUILD)/release"
	@rm -rf "$(RELEASE_DIR)/Patrons/$(PATRON_NAME).patron" "$(BUILD)/release/$(PATRON_NAME).patron.zip" "$(BUILD)/release/blacksmith-source.json"
	@cp -R "$(BUNDLE)" "$(RELEASE_DIR)/Patrons/"
	@codesign --verify --deep --strict "$(RELEASE_DIR)/Patrons/$(PATRON_NAME).patron" || { echo "[FAIL] codesign verify failed on released $(PATRON_NAME).patron"; exit 1; }
	@/usr/bin/ditto -c -k --keepParent "$(BUNDLE)" "$(BUILD)/release/$(PATRON_NAME).patron.zip"
	@python3 "$(BS_SDK_SOURCE_AUDIT)" --stamp-release \
		--source blacksmith-source.json \
		--out "$(BUILD)/release/blacksmith-source.json" \
		--tag "v$(PATRON_VERSION)" \
		--version "$(PATRON_VERSION)" \
		--asset "patron=$(BUILD)/release/$(PATRON_NAME).patron.zip"
	@echo "[OK] Staged $(PATRON_NAME).patron release -> $(RELEASE_DIR)/Patrons/$(PATRON_NAME).patron & $(BUILD)/release/$(PATRON_NAME).patron.zip"

clean:
	rm -rf $(BUILD)

-include $(OBJS:.o=.d)
