# Task runner recipes for goose-icu

set windows-shell := ["powershell.exe", "-NoLogo", "-ExecutionPolicy", "Bypass", "-Command"]

# List available recipes
default:
    @just --list

# Typecheck package and test suites
check:
    goose check icu.goose
    goose-lit check .

# Run LIT test suites
test pattern="tests":
    goose-lit "{{ pattern }}"

# Run static smell and SLOC analysis
sloc:
    goose-lit sloc . --smells --include-tests

# Run static G-CRAP complexity radar
crap target="." threshold="25.0":
    goose-lit crap "{{ target }}" --threshold {{ threshold }}

# Format all Goose source files
fmt:
    goose format .

# Verify Goose formatting without modifying files
fmt-check:
    goose format --check .
    goose format --check examples/ecma402_demo.goose

# Verify Apache-2.0 SPDX license headers
license-check:
    python tools/licensing.py --check

# Regenerate docs/internals.md from tagged source comments and ASCII diagrams
logbook:
    python tools/logbook.py

# Verify docs/internals.md matches source comments and diagrams
logbook-check:
    python tools/logbook.py --check

# Build and run the standalone ECMA-402 example
[unix]
example:
    mkdir -p bin
    goose build --cc gcc -O2 -o bin/ecma402_demo examples/ecma402_demo.goose
    ./bin/ecma402_demo

[windows]
example:
    New-Item -ItemType Directory -Force bin | Out-Null
    goose build --cc gcc -O2 -o bin/ecma402_demo.exe examples/ecma402_demo.goose
    .\bin\ecma402_demo.exe

# Compile all C11 bridge shims with strict warning flags
[unix]
shims:
    tmp_dir="$(mktemp -d "${TMPDIR:-/tmp}/goose_icu_shim.XXXXXX")" && \
    trap 'rm -rf "$tmp_dir"' EXIT && \
    for f in shim/icu_bridge.c shim/icu_format.c; do \
        gcc -std=c11 -O2 -Wall -Wextra -Werror -c "$f" -o "$tmp_dir/shim.o"; \
    done

[windows]
shims:
    $tmpObj = Join-Path $env:TEMP ("goose_icu_shim_" + [guid]::NewGuid().ToString("N") + ".o"); try { foreach ($f in @('shim/icu_bridge.c','shim/icu_format.c')) { gcc -std=c11 -O2 -Wall -Wextra -Werror -c $f -o $tmpObj; if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE } } } finally { Remove-Item -Force -ErrorAction SilentlyContinue $tmpObj }
