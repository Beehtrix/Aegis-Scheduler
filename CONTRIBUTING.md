# Contributing to Aegis Scheduler

Thank you for your interest in contributing to **Aegis Scheduler**.

---

## 1. Local Build & Test

### Prerequisites
* CMake >= 3.20
* C++20 compiler (`g++` or `clang++`)
* `pkg-config`
* `hwloc` (`libhwloc-dev` on Ubuntu/Debian)
* `ncursesw` (`libncurses-dev` on Ubuntu/Debian)
* Optional: **HPX 2.0.0** (required only for the `Aegis_Scheduler` runtime binary; `aegis_core` and all 9 CTest suites build and run without HPX)

### Build & Run Tests

```bash
cmake -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
```

### Build with Sanitizers (Recommended Before Submitting PRs)

```bash
cmake -B build-asan -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
cmake --build build-asan -j
ctest --test-dir build-asan --output-on-failure
```

---

## 2. Coding Style & Line/File Limits

* **Standard**: C++20 (`CMAKE_CXX_STANDARD 20`), RAII resource management, `enum class` over unscoped enums, and explicit error/invariant checks.
* **Documentation**: Use Doxygen-style doc comments (`/** ... */`) on public classes, structs, and methods. Keep documentation free of emojis.
* **Automated Limits (`scripts/check_limits.py`)**:
  CI enforces two structural limits across all files in `src/`, `tests/`, and `main.cpp`:
  * **NOC (Number of Characters per line)**: `<= 120` characters
  * **LOC (Lines of Code per file)**: `<= 500` lines

Run the check locally before committing:

```bash
python3 scripts/check_limits.py --max-chars 120 --max-lines 500
```

If a source file approaches 500 lines, decompose it into smaller single-purpose modules.

---

## 3. Developer Certificate of Origin (DCO) & PR Expectations

All pull requests must comply with the [Developer Certificate of Origin (DCO)](https://developercertificate.org/).
Every commit must include a `Signed-off-by` trailer certifying you have the right to submit the contribution under the project's license:

```bash
git commit -s -m "feat(scheduler): describe your change"
```

If you forgot to sign off existing commits on your branch, run:

```bash
git rebase --signoff main
```

1. Fork the repository and create a topic branch from `main`.
2. Add or update unit/integration tests in `tests/` using `AEGIS_CHECK(...)` from `tests/test_common.h` (never `cassert`, which compiles out under `-DNDEBUG` Release builds).
3. Ensure `ctest --test-dir build --output-on-failure` passes 100%.
4. Ensure `python3 scripts/check_limits.py --max-chars 120 --max-lines 500` passes.
5. Update relevant documentation in `docs/` or `README.md` if behavior or architecture changes.
6. Complete the checklist in `.github/PULL_REQUEST_TEMPLATE.md`.
