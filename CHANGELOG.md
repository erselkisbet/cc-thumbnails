# Changelog

## 0.1.0 — initial preview

First public preview for Windows 11 x64.

- Explorer thumbnails for Photoshop PSD/PSB (embedded JPEG thumbnail) and Illustrator AI (XMP preview, or the first page of PDF-compatible files).
- Experimental, off by default: InDesign INDD/INDT (embedded XMP thumbnail), and Premiere PRPROJ / After Effects AEP, AEPX, AET via an adjacent `Project.ext.png` / `.jpg` / `.jpeg` image.
- WinUI 3 settings window with per-application switches, a **Check a file** diagnostic, Explorer thumbnail cache clearing and **Remove from Windows**.
- Per-user installer (no administrator rights) that detects an existing installation or registered portable copy and keeps your settings.
- Portable zip: run `CC Thumbnails.exe`; program files live in the `app` subfolder.
- Uninstall restores earlier registrations only when they have not been changed by other software since.

Downloads are unsigned. Verify them with the `.sha256` files published next to each asset.
