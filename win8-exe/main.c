#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <wchar.h>
#include <stdio.h>
#include "resource.h"

static BOOL FileExistsW(const wchar_t *path) {
    DWORD attr = GetFileAttributesW(path);
    return (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY));
}

static BOOL QueryAppPath(const wchar_t *exeName, wchar_t *outPath, DWORD outChars) {
    HKEY roots[2] = { HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER };
    wchar_t subKey[256];
    int i;

    swprintf(subKey, 256,
             L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\%s", exeName);

    for (i = 0; i < 2; i++) {
        HKEY hKey = NULL;
        if (RegOpenKeyExW(roots[i], subKey, 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
            DWORD type = 0;
            DWORD bytes = outChars * sizeof(wchar_t);
            LONG res = RegQueryValueExW(hKey, NULL, NULL, &type, (LPBYTE)outPath, &bytes);
            RegCloseKey(hKey);
            if (res == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ)) {
                outPath[outChars - 1] = L'\0';
                if (FileExistsW(outPath)) {
                    return TRUE;
                }
            }
        }
    }
    return FALSE;
}

static BOOL FindFromEnvSubpath(const wchar_t *envVar, const wchar_t *relPath,
                               wchar_t *outPath, DWORD outChars) {
    wchar_t base[MAX_PATH];
    DWORD len = GetEnvironmentVariableW(envVar, base, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return FALSE;
    }
    swprintf(outPath, outChars, L"%s\\%s", base, relPath);
    return FileExistsW(outPath);
}

static BOOL FindChromiumBrowser(wchar_t *outPath, DWORD outChars) {
    /* 1. Google Chrome */
    if (QueryAppPath(L"chrome.exe", outPath, outChars)) return TRUE;
    if (FindFromEnvSubpath(L"ProgramFiles", L"Google\\Chrome\\Application\\chrome.exe", outPath, outChars)) return TRUE;
    if (FindFromEnvSubpath(L"ProgramFiles(x86)", L"Google\\Chrome\\Application\\chrome.exe", outPath, outChars)) return TRUE;
    if (FindFromEnvSubpath(L"ProgramW6432", L"Google\\Chrome\\Application\\chrome.exe", outPath, outChars)) return TRUE;
    if (FindFromEnvSubpath(L"LOCALAPPDATA", L"Google\\Chrome\\Application\\chrome.exe", outPath, outChars)) return TRUE;

    /* 2. Microsoft Edge (Chromium) */
    if (QueryAppPath(L"msedge.exe", outPath, outChars)) return TRUE;
    if (FindFromEnvSubpath(L"ProgramFiles(x86)", L"Microsoft\\Edge\\Application\\msedge.exe", outPath, outChars)) return TRUE;
    if (FindFromEnvSubpath(L"ProgramFiles", L"Microsoft\\Edge\\Application\\msedge.exe", outPath, outChars)) return TRUE;
    if (FindFromEnvSubpath(L"ProgramW6432", L"Microsoft\\Edge\\Application\\msedge.exe", outPath, outChars)) return TRUE;

    /* 3. Brave */
    if (QueryAppPath(L"brave.exe", outPath, outChars)) return TRUE;
    if (FindFromEnvSubpath(L"ProgramFiles", L"BraveSoftware\\Brave-Browser\\Application\\brave.exe", outPath, outChars)) return TRUE;
    if (FindFromEnvSubpath(L"ProgramFiles(x86)", L"BraveSoftware\\Brave-Browser\\Application\\brave.exe", outPath, outChars)) return TRUE;
    if (FindFromEnvSubpath(L"LOCALAPPDATA", L"BraveSoftware\\Brave-Browser\\Application\\brave.exe", outPath, outChars)) return TRUE;

    return FALSE;
}

static BOOL FindFirefox(wchar_t *outPath, DWORD outChars) {
    if (QueryAppPath(L"firefox.exe", outPath, outChars)) return TRUE;
    if (FindFromEnvSubpath(L"ProgramFiles", L"Mozilla Firefox\\firefox.exe", outPath, outChars)) return TRUE;
    if (FindFromEnvSubpath(L"ProgramFiles(x86)", L"Mozilla Firefox\\firefox.exe", outPath, outChars)) return TRUE;
    if (FindFromEnvSubpath(L"ProgramW6432", L"Mozilla Firefox\\firefox.exe", outPath, outChars)) return TRUE;
    return FALSE;
}

/* Converts a Windows file path (possibly containing Arabic characters or spaces)
   into a properly percent-encoded UTF-8 file:/// URI. */
static BOOL PathToFileUriW(const wchar_t *winPath, wchar_t *uriOut, size_t uriChars) {
    char utf8[MAX_PATH * 4];
    int utf8Len = WideCharToMultiByte(CP_UTF8, 0, winPath, -1, utf8, (int)sizeof(utf8), NULL, NULL);
    const char *prefix = "file:///";
    static const char hex[] = "0123456789ABCDEF";
    size_t pos = 0;
    int i;

    if (utf8Len <= 0) return FALSE;

    for (i = 0; prefix[i] != '\0' && pos + 1 < uriChars; i++) {
        uriOut[pos++] = (wchar_t)prefix[i];
    }

    for (i = 0; utf8[i] != '\0' && pos + 4 < uriChars; i++) {
        unsigned char c = (unsigned char)utf8[i];
        if (c == '\\') {
            uriOut[pos++] = L'/';
        } else if ((c >= 'A' && c <= 'Z') ||
                   (c >= 'a' && c <= 'z') ||
                   (c >= '0' && c <= '9') ||
                   c == '-' || c == '_' || c == '.' || c == '~' ||
                   c == ':' || c == '/') {
            uriOut[pos++] = (wchar_t)c;
        } else {
            uriOut[pos++] = L'%';
            uriOut[pos++] = (wchar_t)hex[(c >> 4) & 0x0F];
            uriOut[pos++] = (wchar_t)hex[c & 0x0F];
        }
    }

    uriOut[pos] = L'\0';
    return TRUE;
}

static BOOL ExtractEmbeddedHtml(wchar_t *outHtmlPath, DWORD outChars) {
    HRSRC hRes = FindResourceW(NULL, MAKEINTRESOURCEW(IDR_APP_HTML), RT_RCDATA);
    HGLOBAL hData;
    const void *pBytes;
    DWORD dataSize;
    wchar_t appData[MAX_PATH];
    wchar_t dirPath[MAX_PATH];
    HANDLE hFile;
    DWORD written = 0;
    BOOL ok = FALSE;

    if (!hRes) return FALSE;
    hData = LoadResource(NULL, hRes);
    if (!hData) return FALSE;
    pBytes = LockResource(hData);
    dataSize = SizeofResource(NULL, hRes);
    if (!pBytes || dataSize == 0) return FALSE;

    if (FAILED(SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, appData))) {
        if (GetTempPathW(MAX_PATH, appData) == 0) {
            return FALSE;
        }
    }

    swprintf(dirPath, MAX_PATH, L"%s\\DaftarPDF", appData);
    CreateDirectoryW(dirPath, NULL);

    swprintf(outHtmlPath, outChars, L"%s\\DaftarPDF\\app.html", appData);

    hFile = CreateFileW(outHtmlPath, GENERIC_WRITE, FILE_SHARE_READ, NULL,
                        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        return FALSE;
    }

    ok = WriteFile(hFile, pBytes, dataSize, &written, NULL) && (written == dataSize);
    CloseHandle(hFile);
    return ok;
}

static BOOL LaunchExeWithArgs(const wchar_t *exePath, const wchar_t *args) {
    wchar_t cmdLine[2048];
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    BOOL created;

    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));

    swprintf(cmdLine, 2048, L"\"%s\" %s", exePath, args);

    created = CreateProcessW(exePath, cmdLine, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi);
    if (created) {
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        return TRUE;
    }
    return FALSE;
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    wchar_t htmlPath[MAX_PATH];
    wchar_t fileUri[MAX_PATH * 4];
    wchar_t browserPath[MAX_PATH];
    wchar_t args[2048];
    (void)hInstance;
    (void)hPrevInstance;
    (void)lpCmdLine;
    (void)nCmdShow;

    if (!ExtractEmbeddedHtml(htmlPath, MAX_PATH)) {
        MessageBoxW(NULL,
                    L"\u062A\u0639\u0630\u0631 \u062A\u0634\u063A\u064A\u0644 \u0627\u0644\u062A\u0637\u0628\u064A\u0642. \u062A\u0623\u0643\u062F \u0645\u0646 \u0648\u062C\u0648\u062F \u0645\u0633\u0627\u062D\u0629 \u0639\u0644\u0649 \u0627\u0644\u062C\u0647\u0627\u0632.",
                    L"Daftar PDF", MB_OK | MB_ICONERROR | MB_RTLREADING | MB_RIGHT);
        return 1;
    }

    if (!PathToFileUriW(htmlPath, fileUri, MAX_PATH * 4)) {
        ShellExecuteW(NULL, L"open", htmlPath, NULL, NULL, SW_SHOWNORMAL);
        return 0;
    }

    /* Best experience on Windows 8: standalone frameless window via Chrome / Edge / Brave */
    if (FindChromiumBrowser(browserPath, MAX_PATH)) {
        swprintf(args, 2048, L"--app=\"%s\" --window-size=1140,760", fileUri);
        if (LaunchExeWithArgs(browserPath, args)) {
            return 0;
        }
    }

    /* Second choice: Firefox */
    if (FindFirefox(browserPath, MAX_PATH)) {
        swprintf(args, 2048, L"\"%s\"", fileUri);
        if (LaunchExeWithArgs(browserPath, args)) {
            return 0;
        }
    }

    /* Fallback: default Windows browser (e.g., IE10/11 built into Windows 8) */
    ShellExecuteW(NULL, L"open", htmlPath, NULL, NULL, SW_SHOWNORMAL);
    return 0;
}
