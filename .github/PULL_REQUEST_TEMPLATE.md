## Description

Provide a concise summary of the change and its rationale. Link any related
issues or ECMA-402 / Unicode specification sections below.

Fixes # (issue)

## Type of change

- [ ] Bug fix (non-breaking change which fixes an issue)
- [ ] New feature (non-breaking change which adds functionality)
- [ ] Breaking change (fix or feature that breaks backwards compatibility)
- [ ] Performance improvement
- [ ] Refactoring (no functional changes)
- [ ] Documentation update

## Checklist

- [ ] Typecheck passes (`just check` and `goose check examples/ecma402_demo.goose`)
- [ ] C11 bridge shims compile cleanly under `-std=c11 -O2 -Wall -Wextra -Werror` (`just shims`)
- [ ] Native LIT suites pass (`just test`)
- [ ] Static quality gates pass (`goose-lit sloc . --smells --include-tests` reports 0 smells and `goose-lit crap . --threshold 25.0` reports 0 violations)
- [ ] Modified `.goose` files are formatted (`goose format --check .` and `goose format --check examples/ecma402_demo.goose`)
- [ ] Commits follow Conventional Commits (`feat:`, `fix:`, `refactor:`, `perf:`, `chore:`) with a linear Git history
- [ ] SPDX Apache-2.0 and Copyright headers are present in all source files (`python tools/licensing.py --check`)

## How has this been tested?

```bash
just check
just shims
just test
python tools/licensing.py --check
```
