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
    for f in shim/icu_bridge.c shim/icu_format.c; do \
        gcc -std=c11 -O2 -Wall -Wextra -Werror -c "$f" -o /tmp/goose_icu_shim.o; \
    done
    rm -f /tmp/goose_icu_shim.o

[windows]
shims:
    foreach ($f in @('shim/icu_bridge.c','shim/icu_format.c')) { gcc -std=c11 -O2 -Wall -Wextra -Werror -c $f -o "$env:TEMP\goose_icu_shim.o"; if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE } }
    Remove-Item -Force -ErrorAction SilentlyContinue "$env:TEMP\goose_icu_shim.o"
