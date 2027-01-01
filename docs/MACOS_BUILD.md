# Building the macOS installers (Apple Silicon and Intel)

KEFF is distributed for macOS as two disk images, one per processor type, in two editions:

| File | Mac | Content |
|---|---|---|
| `KEFF-0.6.0-Gamma-macOS-arm64.dmg` | Apple Silicon (M1 and later) | application only |
| `KEFF-0.6.0-Gamma-macOS-x86_64.dmg` | Intel | application only |
| `KEFF-0.6.0-Alpha-macOS-arm64.dmg` | Apple Silicon | application and the ENDF/B-VIII.0 HDF5 library |
| `KEFF-0.6.0-Alpha-macOS-x86_64.dmg` | Intel | application and the ENDF/B-VIII.0 HDF5 library |

The application requires macOS 12 (Monterey) or later. The Alpha edition stores the library in `KEFF.app/Contents/Resources/data`; the program finds it at the first start. In the Gamma edition the library folder is selected once under Tools, Settings.

## Why GitHub Actions

A `.dmg` can only be produced on macOS (Apple's compiler, SDK, `hdiutil` and `codesign` do not exist for Windows). A Windows PC therefore cannot build it directly. The workflow `.github/workflows/macos.yml` runs the same script (`build_macos.sh`) on GitHub-hosted Mac runners, one Apple Silicon runner (`macos-15`) and one Intel runner (`macos-15-intel`), and returns the `.dmg` files for download. Nothing needs to be installed on the Windows PC except Git (or the browser upload) and, for the Alpha edition, the GitHub CLI.

macOS runner minutes are billed at ten times the Linux rate on private repositories (see GitHub's billing page, VERIFY the current free allowance); public repositories are free. The first Gamma build requires an estimated 1 to 1.5 hours per architecture because OpenCASCADE is compiled from source and much less once the HDF5 and OpenMP builds are cached.

## 1. One-time setup

1. Use the GitHub repository that holds KEFF (this package is the repository content plus the macOS files, so `.github/` and `build_macos.sh` are at the top level). To keep the Alpha build and the nuclear data private, use a private copy of the repository instead of the public one. With Git: `git add .`, `git commit -m "Add macOS build"`, `git push`.
2. In the repository, open Settings, Actions, General and confirm that Actions are enabled.

## 2. Gamma edition (without nuclear data)

Actions, "macOS installers", Run workflow: edition `gamma`, architecture `both`. When the run is green, download the artifacts `KEFF-macOS-arm64` and `KEFF-macOS-x86_64` from the summary page. Each is a zip that contains the `.dmg`.

## 3. Alpha edition (with endfb-viii.0-hdf5)

The library is several gigabytes and cannot be committed to the repository. Upload it once as release files:

1. Install the GitHub CLI from https://cli.github.com and run `gh auth login`.
2. In PowerShell from the repository folder:

   ```
   .\tools\macos\upload_nuclear_data.ps1 -DataDir D:\data\endfb-viii.0-hdf5 -Repo yourname/keff -Tag nuclear-data-endfb8
   ```

   The folder must contain `cross_sections.xml` and real data files (the script rejects Git LFS placeholders). The script packs the folder and uploads it in parts of 1900 MiB, because a release file is limited to 2 GiB.
3. Run the workflow with edition `alpha` (or `both` for Gamma and Alpha in one run) and `data_release_tag` = `nuclear-data-endfb8`. Instead of a release, `data_url` accepts a direct download link to a `.tar`, `.tar.gz`, `.tar.xz` or `.zip` of the library.

Check the licence of the library before redistributing it (see `THIRD_PARTY_NOTICES.md`).

### Size limits of the finished Alpha installer

* An Alpha `.dmg` is as large as the library (several gigabytes). GitHub stores workflow artifacts against the storage quota of the account (500 MB on the free plan, VERIFY), so the artifact upload of an Alpha installer can fail on a private repository of a free account. In that case give `publish_release_tag` (for example `macos-0.6.0`): the workflow then attaches the installers to a draft release and cuts every file above 1.9 GiB into parts `*.dmg.part-aa`, `*.dmg.part-ab`, and so on. Download the parts and join them on Windows with `tools\macos\join_parts.ps1 -First <file>.part-aa` (or `copy /b a+b+c out.dmg` in `cmd`), then compare the printed SHA-256 with a second download if in doubt.
* The standard Mac runners have 14 GB of disk (VERIFY). The workflow removes unused software before an Alpha build and moves the data instead of copying it. If the run still ends with "No space left on device", use a larger runner or a Mac.
* Apple's notarization service accepts uploads of up to 4 GB (VERIFY). A larger Alpha `.dmg` can be signed but not notarized.

## 4. Signing and notarization (recommended for distribution)

Without an Apple Developer ID the images are ad-hoc signed. They run, but Gatekeeper warns on a downloaded copy: open KEFF once with Control-click, Open, or in System Settings, Privacy and Security, Open Anyway, or remove the quarantine flag with `xattr -dr com.apple.quarantine /Applications/KEFF.app`. To remove the warning, join the Apple Developer Program, create a "Developer ID Application" certificate, export it as `.p12`, and add these repository secrets (Settings, Secrets and variables, Actions):

| Secret | Value |
|---|---|
| `MACOS_CERT_P12_BASE64` | the `.p12` file encoded in base64 (PowerShell: `[Convert]::ToBase64String([IO.File]::ReadAllBytes("cert.p12"))`) |
| `MACOS_CERT_PASSWORD` | the password of the `.p12` file |
| `MACOS_SIGN_IDENTITY` | for example `Developer ID Application: Solomon Lim (ABCDE12345)` |
| `APPLE_ID`, `APPLE_TEAM_ID`, `APPLE_APP_PASSWORD` | Apple ID, team ID and an app-specific password; these enable notarization and stapling |

The workflow then signs with the hardened runtime, notarizes and staples each image automatically.

## 5. Licence

KEFF is released under the MIT Licence (`LICENSE`), as in the repository, and the images carry the same terms as the Windows installer: `KEFF.app/Contents/Resources/LICENSE.txt` is `installer/license.txt` (the MIT Licence with the informational notes on intended use), and `THIRD_PARTY_NOTICES.md` is placed next to it and in the root of the disk image. The notices cover the components that the macOS packages add (statically linked HDF5, the Qt frameworks and the LLVM OpenMP runtime).

The repository does not contain cross-section data, and the nuclear data library keeps its own licence. The Alpha images include it unmodified, with its README and release notes. If the library is uploaded as a release for the workflow (section 3), do that in a private copy of the repository so that the data are not republished from the public repository; check the terms of the library before distributing the Alpha images (`THIRD_PARTY_NOTICES.md`).

## 6. Building on a Mac instead

On a Mac with Xcode command line tools, CMake (`brew install cmake ninja`) and Qt 6.7 (for example from https://www.qt.io or `aqt`; the folder that contains `bin/macdeployqt` is the Qt prefix):

```
./build_macos.sh --arch arm64  --qt ~/Qt/6.7.3/macos --edition gamma
./build_macos.sh --arch x86_64 --qt ~/Qt/6.7.3/macos --edition both --data ~/data/endfb-viii.0-hdf5
```

The images are written to `macos-dist`. An Apple Silicon Mac can build the x86_64 image as well (the tests then run under Rosetta if it is installed). `./build_macos.sh --help` lists all options.

## What the build does

1. Builds HDF5 1.14.5 as a static library, OpenCASCADE 8.0.1 as shared libraries (used for STEP, IGES and BREP import and copied into the application bundle) and libomp 20.1.8 (the OpenMP runtime that Apple's compiler lacks) from source for the target architecture and the minimum macOS version 12.0, so that the application does not depend on Homebrew or on the macOS version of the build machine. The results are cached.
2. Builds `KEFF.app` with CMake and runs `geometry_test`, `model_test` and `reactor_test`.
3. Runs `macdeployqt` to copy the Qt frameworks and plug-ins into the bundle, removes the other processor architecture from every file (the Qt packages are universal), and checks that no library outside the bundle and the system is referenced.
4. For each edition, copies the bundle (the Alpha edition adds the nuclear data to `Contents/Resources/data`), signs it, and creates the compressed `.dmg` with the application and an Applications shortcut.

## Changes to the source for macOS

* `CMakeLists.txt`: builds a `KEFF.app` bundle on Apple platforms (`packaging/macos/Info.plist.in`, `packaging/macos/keff.icns`) and accepts a static HDF5 library. The Windows build is unchanged.
* `src/data/NuclearLibrary.cpp`: also looks in `Contents/Resources/data` of the bundle.
* `src/main.cpp`: opens `.kfs`, `.kfp`, `.kfa` and `.kfr` files that are double-clicked in Finder or dropped on the Dock icon (macOS delivers them as an event, not as a command-line argument). The Info.plist registers the four extensions.

## Not yet verified

The macOS build was prepared without access to a Mac. The scripts and the workflow were checked for syntax only, and the first run on GitHub may need a correction (a changed download address, a runner label, a CMake detail). Run the Gamma edition first and open the resulting `.dmg` on a Mac of each type before building the Alpha edition. Check in particular that the three-dimensional views draw (the program requests an OpenGL 3.3 core context, which macOS provides) and that a double-clicked `.kfs` file opens.
