<p align="center">
  <img src="docs/header.png" alt="CC Thumbnails — creative file thumbnails, right in File Explorer" width="100%">
</p>

# CC Thumbnails

<p align="center">
  <a href="https://github.com/erselkisbet/cc-thumbnails/releases/download/v0.1.0/CCThumbnails-0.1.0-x64-Setup.exe"><b>⬇ Download installer</b></a>
  &nbsp;·&nbsp;
  <a href="https://github.com/erselkisbet/cc-thumbnails/releases/download/v0.1.0/CCThumbnails-0.1.0-x64-Portable.zip"><b>⬇ Download portable (zip)</b></a>
  &nbsp;·&nbsp;
  <a href="https://github.com/erselkisbet/cc-thumbnails/releases">All releases</a>
  <br>
  <sub>Version 0.1.0 · Windows 11 x64 · SHA-256 checksums are published next to each download</sub>
</p>

A small, open-source Windows Explorer thumbnail provider for Photoshop **PSD/PSB**, Illustrator **AI**, InDesign **INDD/INDT**, and adjacent preview images for Premiere **PRPROJ** and After Effects **AEP/AEPX/AET** projects, with a WinUI 3 settings window.

> **Status:** 0.1.0 is an initial Windows 11 x64 preview. Photoshop and Illustrator support is the most tested. InDesign, Premiere and After Effects support is experimental and starts disabled; turn it on in the settings window. Installer and executables are not code-signed yet, so Windows SmartScreen may warn on first run.

<p align="center">
  <img src="docs/screenshot.png" alt="CC Thumbnails settings window with switches for Photoshop, Illustrator, InDesign, Premiere and After Effects" width="560">
</p>

## What it does

- One per-user installation; no administrator privileges required.
- Independent switches per application group.
- Extracts JPEG thumbnail resources 1036/1033 from PSD and PSB without decoding layers.
- Extracts standard `xmpGImg:image` / `xapGImg:image` previews from the first/last 4 MiB of AI files. Falls back to Windows' built-in PDF renderer for the first page of PDF-compatible AI files.
- Uses Windows thumbnail caching and native `TypeOverlay` badges. For supported associations, uses the installed application's icon when its App Paths registration is available, or an original letter badge (Ps, Ai, Id, Pr, Ae) otherwise. Other associations retain their associated application's icon to avoid affecting unrelated file types.
- No service, startup task, directory watcher, telemetry, or network requests at runtime. The settings window can stay closed.
- Includes a **Check a file** diagnostic that does not change the file or its associations.

## Install and use

Two downloads are offered on [Releases](https://github.com/erselkisbet/cc-thumbnails/releases) (or build them yourself, see below):

- **Installer** — [`CCThumbnails-0.1.0-x64-Setup.exe`](https://github.com/erselkisbet/cc-thumbnails/releases/download/v0.1.0/CCThumbnails-0.1.0-x64-Setup.exe). Run it, then choose applications in **CC Thumbnails**. If CC Thumbnails is already installed, setup says so and offers to update or repair it, keeping your settings. If a portable copy is registered, setup takes over its registrations.
- **Portable** — [`CCThumbnails-0.1.0-x64-Portable.zip`](https://github.com/erselkisbet/cc-thumbnails/releases/download/v0.1.0/CCThumbnails-0.1.0-x64-Portable.zip). Extract it to a permanent folder, run `CC Thumbnails.exe` (the program files, including Windows App SDK language folders, live in its `app` subfolder), turn on the applications you want and choose **Apply changes**. Nothing is installed, but Windows still needs per-user (HKCU) registrations that point to the provider DLL in that folder. If you move the folder, choose **Apply changes** again from the new location. Before deleting it, use **Remove from Windows → Remove registrations**, then close Explorer windows (or sign out) so Windows releases the DLL.

Then open a folder in File Explorer using medium, large, or extra-large icons. Explorer must have **Always show icons, never thumbnails** turned off. Its **Display file icon on thumbnails** option controls badges.

Disabling a group stops this provider from generating future thumbnails for those extensions; existing Windows cache entries can remain. A previous provider, if restored, may continue generating thumbnails. The tool does not change which application opens your files.

To remove it, use **Windows Settings → Apps → Installed apps → CC Thumbnails → Uninstall**. The uninstaller restores prior values only when they still match this tool's values, preserving later changes by other software. It removes its registration journal, application files, and shortcuts. Windows-owned caches, installer history, and operating system logs are not erased. A loaded DLL can require Explorer to close or a restart before Windows can remove it.

## Supported files and limits

| Type | Source of the thumbnail | Limitations |
| --- | --- | --- |
| PSD / PSB | Saved JPEG thumbnail resource | No full composite/layer rendering. Missing or raw RGB thumbnails keep the normal icon. |
| AI | Standard XMP preview or PDF-compatible first page | Legacy PostScript AI without usable XMP is unsupported. Compressed/unusually prefixed XMP may use PDF fallback. |
| INDD / INDT *(experimental)* | Standard XMP thumbnail from validated contiguous document objects | No page rendering. Files whose previews use another structure keep their normal icon. Validated only with synthetic fixtures so far. |
| PRPROJ, AEP / AEPX / AET *(experimental)* | A PNG or JPEG you export next to the project, named after the complete project filename: `Example.prproj.png`, `Example.aep.jpg`, `Example.aepx.jpeg` | Checks PNG, JPG, then JPEG. Does not launch Adobe applications or render timelines. Re-export the image after editing; changing only the image may require clearing the thumbnail cache. |

Embedded preview payloads and adjacent images are limited to 4 MiB; decoded images to 8192 per side and 32 million pixels. PDF fallback accepts files up to 256 MiB and uses a three-second wait per async load/render operation, with cancellation on timeout. Output is capped at 1024 pixels. These are conservative initial limits, not a hard bound on allocations inside the Windows PDF engine. Small embedded previews cannot provide high-resolution detail.

Only local, available file contents are supported; this app does not fetch cloud documents or missing linked assets. Preview-pane support is outside this release. Real-world files across application versions need continued compatibility testing.

## Build

Requirements:

- Windows 11 x64.
- Visual Studio 2022 C++ Build Tools, MSVC x64 compiler, Windows SDK with C++/WinRT headers (tested with 10.0.22621.0).
- .NET 8 SDK.
- Inno Setup compiler (7.1.1 used for the initial build).

```powershell
.\scripts\build.ps1
# Native provider and its tests only:
.\scripts\build.ps1 -NativeOnly
# Application and portable zip, without installer:
.\scripts\build.ps1 -SkipInstaller
# Skip the portable zip:
.\scripts\build.ps1 -SkipPortable
# Optional real Shell integration using a temporary, private test extension:
.\scripts\build.ps1 -NativeOnly -ShellSmokeTest
```

The script accepts `.tools/dotnet/dotnet.exe` and `.tools/inno/ISCC.exe` when present, otherwise uses installed tools. NuGet packages and CLI state stay in `.tools`. The WinUI component package is pinned in the settings project. Builds produce `.artifacts/app` and, in `dist`, the installer and portable zip with SHA-256 files. The app icon master is `img/icon.svg` / `img/icon.png`; the build generates `.artifacts/assets/app.ico` from the PNG, so run `build.ps1` (or `scripts/make-app-icon.ps1`) once before building the .NET projects on their own. Installer output is unsigned; public distribution should add code signing. Close the settings app before rebuilding its output folder.

To open the file diagnostic directly: `CCThumbnails.Settings.exe --check "C:\Artwork\example.ai"`.

## Architecture

`src/Native` implements a native COM DLL with two classes:

- The stream handler (`IThumbnailProvider` + `IInitializeWithStream`) serves PSD/PSB, AI and InDesign. It is registered as free-threaded and keeps Windows' default process isolation, so it runs in a thumbnail surrogate process rather than in Explorer.
- The adjacent-image handler (`IInitializeWithItem`) serves Premiere and After Effects. Because it needs file-system paths, Windows requires process isolation to be disabled for it (`DisableProcessIsolation`), so it can run inside the requesting process (usually Explorer). It only reads the size-limited PNG/JPEG next to the project.

WIC decodes the extracted images; Windows.Data.Pdf handles PDF fallback. The native checker uses the same pipeline.

`src/Settings` is a self-contained C# WinUI 3 app. `src/Core` owns per-user registration with a write-ahead JSON journal and conditional restoration. `src/RegistrationCli` lets the installer call the same code. Runtime files are installed beside the app, with no single-file extraction cache or separate shared-runtime installation.

`tests/NativeTests.cpp` generates original format fixtures and checks extraction, corruption handling, PDF rendering, sizing and COM lifetime. `tests/RegistrationTests` exercises an isolated registry subtree, never real file associations. The opt-in `ShellSmokeTest` temporarily registers a private test extension and the provider CLSID, exercises Windows' actual thumbnail cache, and removes its registrations; it refuses to overwrite an existing provider CLSID. Windows may retain cached test thumbnails. The ordinary build does not activate the provider. Full installer lifecycle checks should run in a disposable Windows VM (see `tests/INSTALLER-CHECKLIST.md`).

## License and trademarks

MIT — see [LICENSE](LICENSE). Dependencies and references are listed in [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).

This is an independent project and is not affiliated with, endorsed by, or sponsored by Adobe. Adobe, Photoshop, Illustrator, InDesign, Premiere, After Effects and Creative Cloud are trademarks or registered trademarks of Adobe in the United States and/or other countries. Product names are used only to identify compatible file formats. No Adobe icons, artwork or source code are included.
