# Disco Boy - Leaf music player.
#
# Leaf stages this app with `make package-platform PLATFORM=<platform>`, which
# builds the aarch64 binary in the matching toolchain container and assembles
# the staged pak under build/<platform>/package/DiscoBoy.pak.

MLP1_PACKAGE := build/mlp1/package/DiscoBoy.pak
MLP1_ARCHIVE := build/mlp1/DiscoBoy.pak.zip
MLP1_BIN     := ports/mlp1/pak/bin/discoboy
MLP1_FFMPEG  := build/mlp1/ffmpeg
XYLEM_FFMPEG := build/xylem/ffmpeg
PAK_VERSION  := $(shell python3 -c 'import json; print(json.load(open("pak/pak.json"))["pak_version"])')

XYLEM_IMAGE ?= ghcr.io/utility-muffin-research-kitchen/xylem-toolchain@sha256:060271ce8aa5d90043ed1b753da5c76e459d2fbd28628a4bfa96e0ae7eff40e7
XYLEM_CATASTROPHE_REF := ecc90d27c0e1552dbb08b477fbbb658441b4e21f
XYLEM_CAT_FETCHED := $(CURDIR)/build/deps/Catastrophe
XYLEM_CATASTROPHE_DIR ?= $(XYLEM_CAT_FETCHED)
XYLEM_CATASTROPHE_DIR := $(abspath $(XYLEM_CATASTROPHE_DIR))
ifeq ($(XYLEM_CATASTROPHE_DIR),$(XYLEM_CAT_FETCHED))
XYLEM_CAT_READY := $(XYLEM_CAT_FETCHED)/.leaf-ref-$(XYLEM_CATASTROPHE_REF)
else
XYLEM_CAT_READY := $(XYLEM_CATASTROPHE_DIR)/include/catastrophe.h
endif

.PHONY: package-platform package-mlp1 package-mlp1-xylem package-rgdsplus-xylem package-xylem \
        package-archive package-archive-xylem dist-pakrat package-smoke package-smoke-xylem \
        package-smoke-all mlp1 test test-sources test-inhibit pakrat-metadata-check clean

test: test-sources test-inhibit pakrat-metadata-check

test-sources:
	$(CC) -std=c11 -D_DEFAULT_SOURCE -Wall -Wextra -Werror \
		-Icmd/discoboy cmd/discoboy/disco_sources.c cmd/discoboy/disco_sources_test.c \
		-o /tmp/discoboy-sources-test
	/tmp/discoboy-sources-test
	rm -f /tmp/discoboy-sources-test

# cJSON comes with the pinned Catastrophe, as in the Xylem build
test-inhibit: $(XYLEM_CAT_READY)
	@mkdir -p build/test
	$(CC) -std=c11 -w -c "$(XYLEM_CATASTROPHE_DIR)/include/cjson/cJSON.c" -o build/test/cJSON.o
	$(CC) -std=c11 -D_DEFAULT_SOURCE -D_DARWIN_C_SOURCE -Wall -Wextra -Werror -pthread \
		-Icmd/discoboy -I"$(XYLEM_CATASTROPHE_DIR)/include/cjson" \
		cmd/discoboy/disco_inhibit.c cmd/discoboy/disco_inhibit_test.c build/test/cJSON.o \
		-lm -o build/test/disco-inhibit-test
	build/test/disco-inhibit-test

pakrat-metadata-check:
	@python3 scripts/pakrat-metadata-check.py

ifeq ($(XYLEM_CATASTROPHE_DIR),$(XYLEM_CAT_FETCHED))
$(XYLEM_CAT_READY):
	rm -rf "$(XYLEM_CAT_FETCHED)"
	@mkdir -p "$(XYLEM_CAT_FETCHED)"
	git -C "$(XYLEM_CAT_FETCHED)" init --quiet
	git -C "$(XYLEM_CAT_FETCHED)" fetch --quiet --depth=1 https://github.com/Utility-Muffin-Research-Kitchen/Catastrophe.git $(XYLEM_CATASTROPHE_REF)
	git -C "$(XYLEM_CAT_FETCHED)" checkout --quiet --detach FETCH_HEAD
	@touch "$@"
else
$(XYLEM_CAT_READY):
	@echo "Catastrophe was not found at $(XYLEM_CATASTROPHE_DIR)" >&2; exit 1
endif

package-platform:
	@test -n "$(PLATFORM)" || { echo "usage: make package-platform PLATFORM=<platform>" >&2; exit 1; }
	@case "$(PLATFORM)" in \
		mlp1) $(MAKE) package-mlp1 ;; \
		mlp1-xylem) $(MAKE) package-mlp1-xylem ;; \
		rgdsplus-xylem) $(MAKE) package-rgdsplus-xylem ;; \
		*) echo "unsupported Disco Boy package platform: $(PLATFORM)" >&2; exit 1 ;; \
	esac

# Cross-compile the aarch64 binary (Docker mlp1-toolchain).
mlp1:
	@./scripts/build-mlp1.sh

# Build, then assemble the staged pak: pak/ template + the built binary + the
# bundled FFmpeg (lib/) and its license and source notice (licenses/FFmpeg/).
package-mlp1: mlp1
	@rm -rf "$(MLP1_PACKAGE)"
	@mkdir -p "$(MLP1_PACKAGE)/bin" "$(MLP1_PACKAGE)/lib" "$(MLP1_PACKAGE)/licenses/FFmpeg"
	@cp -R pak/launch.sh pak/pak.json pak/res "$(MLP1_PACKAGE)/"
	@cp "$(MLP1_BIN)" "$(MLP1_PACKAGE)/bin/discoboy"
	@cp $(MLP1_FFMPEG)/lib/*.so.* "$(MLP1_PACKAGE)/lib/"
	@cp $(MLP1_FFMPEG)/licenses/* "$(MLP1_PACKAGE)/licenses/FFmpeg/"
	@cp LICENSE "$(MLP1_PACKAGE)/licenses/DiscoBoy-MIT.txt"
	@cp third_party/licenses/*.txt "$(MLP1_PACKAGE)/licenses/"
	@echo "=== Packaged: $(MLP1_PACKAGE) ==="

package-mlp1-xylem:
	@$(MAKE) package-xylem XYLEM_PLATFORM=mlp1-xylem XYLEM_BOARD=mlp1

package-rgdsplus-xylem:
	@$(MAKE) package-xylem XYLEM_PLATFORM=rgdsplus-xylem XYLEM_BOARD=rgdsplus

package-xylem: $(XYLEM_CAT_READY)
	@test -n "$(XYLEM_PLATFORM)" && test -n "$(XYLEM_BOARD)" || { echo "XYLEM_PLATFORM and XYLEM_BOARD are required" >&2; exit 1; }
	@XYLEM_IMAGE="$(XYLEM_IMAGE)" XYLEM_CATASTROPHE_DIR="$(XYLEM_CATASTROPHE_DIR)" \
		bash ./scripts/build-xylem.sh "$(XYLEM_PLATFORM)"
	@pkg="build/$(XYLEM_PLATFORM)/package/DiscoBoy.pak"; \
	rm -rf "$$pkg"; \
	mkdir -p "$$pkg/bin" "$$pkg/lib" "$$pkg/licenses/FFmpeg"; \
	cp -R pak/res "$$pkg/"; \
	sed "s/@BOARD@/$(XYLEM_BOARD)/g" pak/launch-xylem.sh > "$$pkg/launch.sh"; \
	chmod 755 "$$pkg/launch.sh"; \
	python3 -c 'import json, pathlib, sys; d = json.loads(pathlib.Path("pak/pak.json").read_text(encoding="utf-8")); d["platform"] = sys.argv[1]; pathlib.Path(sys.argv[2]).write_text(json.dumps(d, indent=2) + "\n", encoding="utf-8")' \
		"$(XYLEM_PLATFORM)" "$$pkg/pak.json"; \
	cp "build/$(XYLEM_PLATFORM)/bin/discoboy" "$$pkg/bin/discoboy"; \
	chmod 755 "$$pkg/bin/discoboy"; \
	cp $(XYLEM_FFMPEG)/lib/*.so.* "$$pkg/lib/"; \
	cp $(XYLEM_FFMPEG)/licenses/* "$$pkg/licenses/FFmpeg/"; \
	cp LICENSE "$$pkg/licenses/DiscoBoy-MIT.txt"; \
	cp third_party/licenses/*.txt "$$pkg/licenses/"; \
	echo "=== Packaged: $$pkg ==="

package-archive: package-mlp1
	@python3 scripts/package-mlp1.py \
		--package "$(MLP1_PACKAGE)" \
		--archive "$(MLP1_ARCHIVE)"

package-archive-xylem: package-mlp1-xylem package-rgdsplus-xylem
	@python3 scripts/package-mlp1.py \
		--package "build/mlp1-xylem/package/DiscoBoy.pak" \
		--archive "dist/DiscoBoy.mlp1-xylem.pak.zip"
	@python3 scripts/package-mlp1.py \
		--package "build/rgdsplus-xylem/package/DiscoBoy.pak" \
		--archive "dist/DiscoBoy.rgdsplus-xylem.pak.zip"

dist-pakrat: package-archive package-archive-xylem
	@mkdir -p dist
	@cp "$(MLP1_ARCHIVE)" "dist/DiscoBoy.pak.zip"
	@(cd dist && if command -v sha256sum >/dev/null 2>&1; then \
		sha256sum DiscoBoy.pak.zip DiscoBoy.mlp1-xylem.pak.zip DiscoBoy.rgdsplus-xylem.pak.zip; \
	else \
		shasum -a 256 DiscoBoy.pak.zip DiscoBoy.mlp1-xylem.pak.zip DiscoBoy.rgdsplus-xylem.pak.zip; \
	fi) | tee dist/SHA256SUMS

package-smoke: package-archive
	@python3 scripts/package-smoke.py \
		--package "$(MLP1_PACKAGE)" \
		--archive "$(MLP1_ARCHIVE)" \
		--version "$(PAK_VERSION)"

package-smoke-xylem: package-archive-xylem
	@python3 scripts/package-smoke.py \
		--package "build/mlp1-xylem/package/DiscoBoy.pak" \
		--archive "dist/DiscoBoy.mlp1-xylem.pak.zip" \
		--version "$(PAK_VERSION)" \
		--platform "mlp1-xylem"
	@python3 scripts/package-smoke.py \
		--package "build/rgdsplus-xylem/package/DiscoBoy.pak" \
		--archive "dist/DiscoBoy.rgdsplus-xylem.pak.zip" \
		--version "$(PAK_VERSION)" \
		--platform "rgdsplus-xylem"

package-smoke-all: package-smoke package-smoke-xylem

clean:
	rm -rf build dist ports/*/pak/bin
