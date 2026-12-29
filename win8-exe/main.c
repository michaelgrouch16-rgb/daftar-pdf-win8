#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <wchar.h>
#include "resource.h"

/* Bulletproof wide-string helpers — completely avoids MinGW swprintf %s vs %ls bug! */
static size_t WStrLen(const wchar_t *s) {
    size_t n = 0;
    if (!s) return 0;
    while (s[n] != L'\0') n++;
    return n;
}

static BOOL WCopy(wchar_t *dst, size_t dstChars, const wchar_t *src) {
    size_t i = 0;
    if (!dst || dstChars == 0) return FALSE;
    if (!src) { dst[0] = L'\0'; return TRUE; }
    while (src[i] != L'\0') {
        if (i + 1 >= dstChars) {
            dst[i] = L'\0';
            return FALSE;
        }
        dst[i] = src[i];
        i++;
    }
    dst[i] = L'\0';
    return TRUE;
}

static BOOL WAppend(wchar_t *dst, size_t dstChars, const wchar_t *src) {
    size_t cur = WStrLen(dst);
    if (cur >= dstChars) return FALSE;
    return WCopy(dst + cur, dstChars - cur, src);
}

static BOOL WBuildPath2(wchar_t *out, size_t outChars, const wchar_t *a, const wchar_t *b) {
    size_t len;
    if (!WCopy(out, outChars, a)) return FALSE;
    len = WStrLen(out);
    if (len > 0 && out[len - 1] != L'\\' && out[len - 1] != L'/') {
        if (!WAppend(out, outChars, L"\\")) return FALSE;
    }
    return WAppend(out, outChars, b);
}

static void TrimQuotesAndSpaces(wchar_t *s) {
    size_t len = WStrLen(s);
    size_t start = 0;
    size_t i;
    while (start < len && (s[start] == L' ' || s[start] == L'\t' || s[start] == L'"')) {
        start++;
    }
    while (len > start && (s[len - 1] == L' ' || s[len - 1] == L'\t' || s[len - 1] == L'"' || s[len - 1] == L'\r' || s[len - 1] == L'\n')) {
        len--;
    }
    if (start > 0) {
        for (i = start; i < len; i++) {
            s[i - start] = s[i];
        }
    }
    s[len - start] = L'\0';
}

static BOOL FileExistsW(const wchar_t *path) {
    DWORD attr;
    if (!path || path[0] == L'\0') return FALSE;
    attr = GetFileAttributesW(path);
    return (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY));
}

static BOOL QueryAppPath(const wchar_t *exeName, wchar_t *outPath, DWORD outChars) {
    HKEY roots[2] = { HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER };
    wchar_t subKey[256];
    wchar_t rawVal[MAX_PATH * 2];
    int i;

    if (!WCopy(subKey, 256, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\")) return FALSE;
    if (!WAppend(subKey, 256, exeName)) return FALSE;

    for (i = 0; i < 2; i++) {
        HKEY hKey = NULL;
        if (RegOpenKeyExW(roots[i], subKey, 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
            DWORD type = 0;
            DWORD bytes = (DWORD)sizeof(rawVal) - sizeof(wchar_t);
            LONG res = RegQueryValueExW(hKey, NULL, NULL, &type, (LPBYTE)rawVal, &bytes);
            RegCloseKey(hKey);
            if (res == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ)) {
                rawVal[bytes / sizeof(wchar_t)] = L'\0';
                TrimQuotesAndSpaces(rawVal);
                if (type == REG_EXPAND_SZ) {
                    if (ExpandEnvironmentStringsW(rawVal, outPath, outChars) == 0) {
                        continue;
                    }
                } else {
                    if (!WCopy(outPath, outChars, rawVal)) continue;
                }
                TrimQuotesAndSpaces(outPath);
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
    if (!WBuildPath2(outPath, outChars, base, relPath)) {
        return FALSE;
    }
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

/* Converts a Windows file path (including Arabic characters or spaces)
   into a properly percent-encoded UTF-8 file:/// URI. */
static BOOL PathToFileUriW(const wchar_t *winPath, wchar_t *uriOut, size_t uriChars) {
    char utf8[MAX_PATH * 4];
    int utf8Len = WideCharToMultiByte(CP_UTF8, 0, winPath, -1, utf8, (int)sizeof(utf8), NULL, NULL);
    static const char prefix[] = "file:///";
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

static BOOL WriteHtmlToBaseDir(const wchar_t *baseDir, const void *pBytes, DWORD dataSize,
                               wchar_t *outHtmlPath, DWORD outChars) {
    wchar_t dirPath[MAX_PATH];
    HANDLE hFile;
    DWORD written = 0;
    BOOL ok = FALSE;

    if (!baseDir || baseDir[0] == L'\0') return FALSE;
    if (!WBuildPath2(dirPath, MAX_PATH, baseDir, L"DaftarPDF")) return FALSE;
    CreateDirectoryW(dirPath, NULL);

    if (!WBuildPath2(outHtmlPath, outChars, dirPath, L"app.html")) return FALSE;

    hFile = CreateFileW(outHtmlPath, GENERIC_WRITE, FILE_SHARE_READ, NULL,
                        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        return FALSE;
    }

    ok = WriteFile(hFile, pBytes, dataSize, &written, NULL) && (written == dataSize);
    CloseHandle(hFile);
    return ok;
}

static BOOL ExtractEmbeddedHtml(wchar_t *outHtmlPath, DWORD outChars) {
    HRSRC hRes = FindResourceW(NULL, MAKEINTRESOURCEW(IDR_APP_HTML), RT_RCDATA);
    HGLOBAL hData;
    const void *pBytes;
    DWORD dataSize;
    wchar_t baseDir[MAX_PATH];

    if (!hRes) return FALSE;
    hData = LoadResource(NULL, hRes);
    if (!hData) return FALSE;
    pBytes = LockResource(hData);
    dataSize = SizeofResource(NULL, hRes);
    if (!pBytes || dataSize == 0) return FALSE;

    /* Primary: %APPDATA%\DaftarPDF\app.html (keeps localStorage consistent) */
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, baseDir))) {
        if (WriteHtmlToBaseDir(baseDir, pBytes, dataSize, outHtmlPath, outChars)) {
            return TRUE;
        }
    }

    /* Fallback 1: %LOCALAPPDATA%\DaftarPDF\app.html */
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, baseDir))) {
        if (WriteHtmlToBaseDir(baseDir, pBytes, dataSize, outHtmlPath, outChars)) {
            return TRUE;
        }
    }

    /* Fallback 2: %TEMP%\DaftarPDF\app.html */
    if (GetTempPathW(MAX_PATH, baseDir) > 0) {
        if (WriteHtmlToBaseDir(baseDir, pBytes, dataSize, outHtmlPath, outChars)) {
            return TRUE;
        }
    }

    return FALSE;
}

static BOOL LaunchExeWithArgs(const wchar_t *exePath, const wchar_t *args) {
    wchar_t cmdLine[2048];
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    BOOL created;

    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));

    if (!WCopy(cmdLine, 2048, L"\"")) return FALSE;
    if (!WAppend(cmdLine, 2048, exePath)) return FALSE;
    if (!WAppend(cmdLine, 2048, L"\" ")) return FALSE;
    if (!WAppend(cmdLine, 2048, args)) return FALSE;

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
    HINSTANCE shRes;
    (void)hInstance;
    (void)hPrevInstance;
    (void)lpCmdLine;
    (void)nCmdShow;

    if (!ExtractEmbeddedHtml(htmlPath, MAX_PATH)) {
        MessageBoxW(NULL,
                    L"\u062A\u0639\u0630\u0631 \u0627\u0633\u062A\u062E\u0631\u0627\u062C \u0645\u0644\u0641\u0627\u062A \u0627\u0644\u062A\u0637\u0628\u064A\u0642. \u062A\u0623\u0643\u062F \u0645\u0646 \u0648\u062C\u0648\u062F \u0645\u0633\u0627\u062D\u0629 \u0643\u0627\u0641\u064A\u0629.",
                    L"Daftar PDF", MB_OK | MB_ICONERROR | MB_RTLREADING | MB_RIGHT);
        return 1;
    }

    if (PathToFileUriW(htmlPath, fileUri, MAX_PATH * 4)) {
        /* 1. Best: Standalone frameless window via Chrome / Edge / Brave */
        if (FindChromiumBrowser(browserPath, MAX_PATH)) {
            if (WCopy(args, 2048, L"--app=\"") &&
                WAppend(args, 2048, fileUri) &&
                WAppend(args, 2048, L"\" --window-size=1140,760")) {
                if (LaunchExeWithArgs(browserPath, args)) {
                    return 0;
                }
            }
        }

        /* 2. Second choice: Firefox */
        if (FindFirefox(browserPath, MAX_PATH)) {
            if (WCopy(args, 2048, L"\"") &&
                WAppend(args, 2048, fileUri) &&
                WAppend(args, 2048, L"\"")) {
                if (LaunchExeWithArgs(browserPath, args)) {
                    return 0;
                }
            }
        }
    }

    /* 3. Fallback: Default Windows browser (IE10/11 built into Windows 8) */
    shRes = ShellExecuteW(NULL, L"open", htmlPath, NULL, NULL, SW_SHOWNORMAL);
    if ((INT_PTR)shRes <= 32) {
        MessageBoxW(NULL,
                    L"\u0644\u0645 \u064A\u062A\u0645 \u0627\u0644\u0639\u062B\u0648\u0631 \u0639\u0644\u0649 \u0645\u062A\u0635\u0641\u062D \u0644\u0641\u062A\u062D \u0627\u0644\u062A\u0637\u0628\u064A\u0642. \u064A\u0631\u062C\u0649 \u062A\u062B\u0628\u064A\u062A Google Chrome \u0623\u0648 Firefox.",
                    L"Daftar PDF", MB_OK | MB_ICONWARNING | MB_RTLREADING | MB_RIGHT);
        return 2;
    }
    return 0;
}
