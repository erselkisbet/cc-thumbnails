// Portable launcher: starts app\CCThumbnails.Settings.exe next to this file and
// forwards its arguments. Keeps the portable folder's top level uncluttered, because
// WinUI's language folders must stay beside the runtime DLLs in app\.
#include <windows.h>
#include <shlwapi.h>
#include <string>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    std::wstring self(MAX_PATH, L'\0');
    for (;;) {
        DWORD length = GetModuleFileNameW(nullptr, self.data(), static_cast<DWORD>(self.size()));
        if (length == 0) return 1;
        if (length < self.size()) { self.resize(length); break; }
        self.resize(self.size() * 2);
    }
    const auto folder = self.substr(0, self.find_last_of(L'\\'));
    const auto appFolder = folder + L"\\app";
    const auto target = appFolder + L"\\CCThumbnails.Settings.exe";
    if (GetFileAttributesW(target.c_str()) == INVALID_FILE_ATTRIBUTES) {
        MessageBoxW(nullptr, L"The app folder is missing. Extract the complete portable zip and try again.", L"CC Thumbnails", MB_ICONERROR | MB_OK);
        return 2;
    }
    std::wstring command = L"\"" + target + L"\"";
    if (const auto* args = PathGetArgsW(GetCommandLineW()); args && *args) { command += L" "; command += args; }
    STARTUPINFOW startup{}; startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(target.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, appFolder.c_str(), &startup, &process)) {
        MessageBoxW(nullptr, L"CC Thumbnails could not be started.", L"CC Thumbnails", MB_ICONERROR | MB_OK);
        return 3;
    }
    CloseHandle(process.hThread); CloseHandle(process.hProcess);
    return 0;
}
