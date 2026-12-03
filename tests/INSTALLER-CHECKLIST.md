# Installer release checks

Run on a disposable Windows 11 x64 VM with thumbnails enabled in Explorer.

1. Record the PSD, PSB and AI thumbnail/overlay registrations and installed-app list. Include a pre-existing provider in one test run.
2. Install the unsigned preview through its normal setup flow. Both program groups should be enabled without a separate runtime installer or elevation.
3. Browse fixtures plus real Adobe-generated files. Check content, aspect ratio, first AI page, small/large icon views, badge placement, and 100%/150%/200% DPI. Include missing preview data, malformed files, inaccessible files, and non-PDF-compatible AI.
4. Test **Check a file** from the WinUI interface and verify its temporary folder is removed afterward. Confirm source files remain byte-for-byte unchanged.
5. Disable Photoshop. Reopen a folder containing uncached files; Illustrator remains active. Existing cache entries and a restored previous provider may still produce thumbnails.
6. Reinstall/upgrade. The disabled Photoshop choice should survive.
7. Change an association to a different provider after installation. Uninstall must preserve that later change rather than restore stale data.
8. Uninstall with and without Explorer holding the DLL. Confirm application files, shortcuts, COM registration, owned overlay/handler values and `%LOCALAPPDATA%\CC Thumbnails` journal are removed. If a restart is required for locked files, verify cleanup after restarting.
9. Run setup again with the same version (expect a repair prompt) and with an older installed version (expect an update prompt). Settings must survive both.
10. Portable: extract the zip, run `CC Thumbnails.exe`, enable groups, confirm thumbnails. Move the folder and choose **Apply changes** again. Then run setup: it must name the portable folder, and afterwards every badge and the provider must point to the installed copy. Finally test **Remove from Windows** on a portable-only machine.
11. Confirm former registrations and default Open With applications are restored. Do not require Windows' thumbnail caches, logs or installation history to be empty.

Automated tests cover the parsers, COM lifetime, actual Windows thumbnail-cache invocation, independent toggles, upgrade preferences and conditional restoration. The full installer lifecycle and broad real-world format/DPI matrix remain manual release gates.
