# Tests

You can enable tests with CMake using:

`$ cmake -DBUILD_TESTING=On ..`

The target `tests` will attempt to build all the tests then run ctest. If using the Makefile CMake backend, you would run this:

`$ make tests`

With Ninja, `ninja tests` does the same; or build everything and run `ctest --output-on-failure`
from the build directory. `tools/local-build.sh test-build` does all of this in `build.test/`
(see [docs/building-locally.md](../docs/building-locally.md)). New `tests/unit/**/*_test.cpp`
files are picked up on the next CMake configure.

## Hierarchy

- **[`data/`](data/)**: Fixture files used by the tests.
- **[`unit/`](unit/)**: Unit test files designed to fully test a single specific file in the [src](../src/) folder at the root of the repository. The folder structure and file naming should be identical in both folders.


