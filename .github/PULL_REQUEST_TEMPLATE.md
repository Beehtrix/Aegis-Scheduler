## Summary

Describe the changes made in this pull request and which issue or roadmap item it addresses.

## Verification Checklist

- [ ] All commits are signed off (`git commit -s`) per the [DCO](https://developercertificate.org/)
- [ ] `cmake -B build && cmake --build build -j` succeeds without warnings
- [ ] `ctest --test-dir build --output-on-failure` passes 100%
- [ ] `python3 scripts/check_limits.py --max-chars 120 --max-lines 500` passes
- [ ] New tests use `AEGIS_CHECK(...)` from `tests/test_common.h` (Release-safe under `-DNDEBUG`)
- [ ] Documentation in `docs/` and `README.md` updated where applicable (without emojis)
