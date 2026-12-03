.DEFAULT_GOAL := help
ifeq ($(OS),Windows_NT)
PYTHON ?= python
else
PYTHON ?= python3
endif
SM ?= sm1.12
JOBS ?= 4
PLATFORMS := linux windows
ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
.PHONY: help test test-ci test-http-linux test-websocket-linux sonar sonar-coverage sonar-cppcheck $(foreach p,$(PLATFORMS),deps-exts-$(p) build-exts-$(p) package-exts-$(p) validate-artifact-$(p) release-$(p))

help:
	@echo "Choose SM=sm1.12 or sm1.13. Both architectures are built."
	@echo "deps-exts-{linux,windows} / build-exts-{linux,windows} / package-exts-{linux,windows}"
	@echo "validate-artifact-{linux,windows} / release-{linux,windows} / test / test-http-linux / test-websocket-linux / build-test-smx / sonar-cppcheck / sonar-coverage / sonar"

deps-exts-linux deps-exts-windows:
	$(PYTHON) "$(ROOT)/scripts/deps/fetch.py" "$(SM)"

build-exts-linux build-exts-windows:
	$(PYTHON) "$(ROOT)/scripts/build/native.py" "$(patsubst build-exts-%,%,$@)" "$(SM)" --jobs "$(JOBS)"

package-exts-linux package-exts-windows:
	$(PYTHON) "$(ROOT)/scripts/package/artifact_contract.py" stage "$(patsubst package-exts-%,%,$@)" "$(SM)"

validate-artifact-linux validate-artifact-windows:
	$(PYTHON) "$(ROOT)/scripts/package/artifact_contract.py" verify "$(patsubst validate-artifact-%,%,$@)" "$(SM)"

release-linux release-windows:
	$(PYTHON) "$(ROOT)/scripts/package/artifact_contract.py" release "$(patsubst release-%,%,$@)" "$(SM)"

test test-ci:
	cmake -S "$(ROOT)/tests/native" -B "$(ROOT)/.build/tests/native"
	cmake --build "$(ROOT)/.build/tests/native" --config Debug
	ctest --test-dir "$(ROOT)/.build/tests/native" -C Debug --output-on-failure
	$(PYTHON) -m unittest discover -s "$(ROOT)/tests/python" -v

test-http-linux test-websocket-linux:
	cmake -S "$(ROOT)/tests/native" -B "$(ROOT)/.build/tests/$(patsubst test-%-linux,%,$@)/$(SM)" -DTRANSPORT_TEST_SDK=$(SM)
	cmake --build "$(ROOT)/.build/tests/$(patsubst test-%-linux,%,$@)/$(SM)" --parallel $(JOBS) --target $(if $(filter test-http-linux,$@),http_client_test,websocket_keyvalues_test)
	ctest --test-dir "$(ROOT)/.build/tests/$(patsubst test-%-linux,%,$@)/$(SM)" -R $(if $(filter test-http-linux,$@),http_loopback,websocket_keyvalues) --output-on-failure

sonar-coverage:
	$(PYTHON) "$(ROOT)/scripts/tools/make_sonar.py" coverage --sdk "$(SM)" --compile-commands "$(ROOT)/.build/linux/$(SM)/compile_commands.json"

sonar sonar-cppcheck:
	$(PYTHON) "$(ROOT)/scripts/tools/make_sonar.py" $(if $(filter sonar,$@),analyze,cppcheck) --sdk "$(SM)" --compile-commands "$(ROOT)/.build/linux/$(SM)/compile_commands.json"

.PHONY: build-test-smx
build-test-smx:
	$(PYTHON) "$(ROOT)/scripts/build/examples.py" --compiler "$(SPCOMP)" --json-include "$(JSON_INCLUDE)"
