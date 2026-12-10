# Installation

## Editions

| Edition | Contents | Intended use |
|---|---|---|
| KEFF Alpha | Program and a complete nuclear data library | Students, instructors, engineers |
| KEFF Gamma | Program only; the user selects a data library | Researchers who maintain their own libraries |

Both editions run on Windows 10 and Windows 11 (64-bit). Installers are published on the [KEFF website](https://keff-official.web.app). Administrator rights and a network connection are not required to install or run the program.

## Procedure

1. Download the installer of the chosen edition.
2. Run the installer. Setup installs KEFF for the current user account, creates a desktop shortcut and a Start menu entry, and registers the file types `.kfs`, `.kfp`, `.kfa` and `.kfr` (see [user-guide.md](user-guide.md)).
3. Start KEFF. KEFF Alpha locates its data library automatically. With KEFF Gamma, select a library once under **Tools > Settings** (see [nuclear-data.md](nuclear-data.md)).

## Verification of the download

A SHA-256 checksum is published with each release. It is compared with the downloaded file in PowerShell:

```powershell
Get-FileHash .\KEFF-Alpha-Setup-0.5.1.exe -Algorithm SHA256
```

## Other platforms

No installer is provided for Linux or macOS. KEFF is built from source on Linux as described in [building.md](building.md). The Qt toolkit supports macOS, but that platform has not been tested.

## Uninstallation

KEFF is removed through **Settings > Apps** in Windows. The uninstaller offers to delete user settings, run logs and crash reports stored in the application data folder of the user account.
