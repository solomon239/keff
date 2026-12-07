# Contributing to KEFF

Contributions in the form of defect reports, documentation, tests, validation cases and source code are welcome.

## Reporting defects

Open an issue using the defect template. A report that includes a project file (`.kfs`) and the run log can be reproduced and corrected most quickly. For results that appear physically incorrect, a comparison with another code or an analytic value is of great assistance.

## Proposing changes

1. Open an issue that describes the proposed change, unless it is a correction of an evident error.
2. Fork the repository and create a branch from `main`.
3. Build the project and run the test suite as described in [docs/testing.md](docs/testing.md).
4. Submit a pull request that follows the template.

## Requirements for a change

- **Tests.** Changed behaviour is covered by a test in `tests/`. New programs are registered in `cmake/tests.cmake`.
- **Physics.** A change to transport physics states the method and its reference, and is accompanied by a comparison with an analytic result, a benchmark or a reference code. The comparison is recorded in [docs/validation.md](docs/validation.md), including any discrepancy that remains unexplained.
- **Compatibility.** Project (`.kfs`), archive and results (`.kfr`) files written by earlier releases continue to open. A change to a file format is documented in `docs/user-guide.md` and in `CHANGELOG.md`.
- **Style.** The code is C++20, formatted consistently with the surrounding files (four-space indentation, braces on the same line). User-facing text is written in formal technical language.
- **Version.** The version number is defined in `CMakeLists.txt`, `src/main.cpp` and `installer/keff.iss` and is changed only in a release commit.
- **Changelog.** Each pull request adds an entry to the *Unreleased* section of `CHANGELOG.md`.

## Licence of contributions

Contributions are licensed under the MIT Licence of the project (see [LICENSE](LICENSE)). Material derived from other software is accepted only if its licence permits redistribution under MIT terms, and it is listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Conduct

Participation is governed by the [Code of Conduct](CODE_OF_CONDUCT.md).
