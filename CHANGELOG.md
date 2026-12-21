# Changelog

## [0.3.0](https://github.com/Lemon4ksan/goose-icu/compare/v0.2.0...v0.3.0) (2026-12-21)


### Features

* add kernel/ vertical slice, logbook docs, AGENTS.md, and harness fixes ([#3](https://github.com/Lemon4ksan/goose-icu/issues/3)) ([f81936e](https://github.com/Lemon4ksan/goose-icu/commit/f81936ed63b562636eb0b9fe40fcffb145ff325c))


### Bug Fixes

* **shim:** guard handle pool and script cache with mutexes and remove UTF-8 recursion ([#4](https://github.com/Lemon4ksan/goose-icu/issues/4)) ([d1ebedf](https://github.com/Lemon4ksan/goose-icu/commit/d1ebedf99d72e5bc24503dcde295817e8a8d4af4))

## [0.2.0](https://github.com/Lemon4ksan/goose-icu/compare/v0.1.0...v0.2.0) (2026-12-04)


### Features

* **unicode:** add System ICU Unicode property escapes, /v properties of strings, case folding, and ID_Start/ID_Continue ([efbbb2a](https://github.com/Lemon4ksan/goose-icu/commit/efbbb2abb3c2ff73b398e745dfe4e02fcb358740))

## 0.1.0 (2026-12-02)


### Features

* add ECMA-402 keywords, supportedValuesOf, formatToParts, range, unit, and BigInt APIs ([6a1d52f](https://github.com/Lemon4ksan/goose-icu/commit/6a1d52f57c096967aecb28b78e61a2c382673231))
* initial goose-icu bindings for system ICU and ECMA-402 ([9426823](https://github.com/Lemon4ksan/goose-icu/commit/9426823b915b995df9271a103b93dbf689febd23))


### Bug Fixes

* **build:** drop -Werror and linker flags from icu.build for Clang ([3c396f2](https://github.com/Lemon4ksan/goose-icu/commit/3c396f2636842f5f00d9cd4a6b1afcc729769ccc))
* enable Collator normalization, explicit halfExpand, SignDisplay.Negative, yearName, and ECMA-402 supportedValuesOf filters ([957baea](https://github.com/Lemon4ksan/goose-icu/commit/957baea9cef33da3db701672762d976c02102cc8))


### Miscellaneous Chores

* fix macOS DisplayNames test, add pre-commit/PR gate, and prepare v0.1.0 ([f3a8764](https://github.com/Lemon4ksan/goose-icu/commit/f3a87646db1a0ef332394c20b41c78f1ad9fd6fd))

## Changelog

All notable changes to `goose-icu` are documented in this file.
Releases are managed automatically by `release-please`.
