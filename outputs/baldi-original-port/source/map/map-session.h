// AMXX 进学校时才读这份临时插件列表。常规启动配置不用改。
// 碰到已有的同名文件要逐字节核对。别往玩家的列表里塞东西，也别覆盖其他插件。

#include "build/school-timer.h"
static const char sessionList[] = "; SchoolMap local timer v1\r\nschool_session_timer.amxx\r\n";
static const DWORD shareRead = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;

struct MapSession {
    wchar_t plugin[MAX_PATH] = {}, list[MAX_PATH] = {}, folder[MAX_PATH] = {};
    bool active = false, madeFolder = false;
    ULONGLONG lastWrite = 0;

    static bool matches(HANDLE h, const void *bytes, DWORD expectedSize) {
        BY_HANDLE_FILE_INFORMATION info;
        if (!GetFileInformationByHandle(h, &info) || info.nNumberOfLinks != 1 ||
            (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) ||
            info.nFileSizeHigh || info.nFileSizeLow != expectedSize)
            return false;
        unsigned char buf[sizeof(timerBytes) + sizeof(sessionList)];
        DWORD bytesRead = 0;
        return expectedSize <= sizeof(buf) && ReadFile(h, buf, expectedSize, &bytesRead, NULL) &&
               bytesRead == expectedSize && !memcmp(buf, bytes, expectedSize);
    }

    static bool create(const wchar_t *name, const void *data, DWORD size) {
        HANDLE h =
            CreateFileW(name, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h == INVALID_HANDLE_VALUE) {
            if (GetLastError() != ERROR_FILE_EXISTS) return false;
            h = CreateFileW(name, GENERIC_READ, shareRead, NULL, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT,
                            NULL);
            if (h == INVALID_HANDLE_VALUE) return false;
            bool same = matches(h, data, size);
            CloseHandle(h);
            return same;
        }
        DWORD bytesWritten = 0;
        bool ok = WriteFile(h, data, size, &bytesWritten, NULL) && bytesWritten == size;
        CloseHandle(h);
        if (!ok) DeleteFileW(name);
        return ok;
    }

    // 退出前再对一次内容，打开地图之后被人改过的文件就留在原地。
    static void clean(const wchar_t *name, const void *data, DWORD size) {
        HANDLE h = CreateFileW(name, GENERIC_READ | DELETE, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                               FILE_FLAG_OPEN_REPARSE_POINT, NULL);
        if (h == INVALID_HANDLE_VALUE) return;
        if (matches(h, data, size)) {
            BOOL erase = TRUE;
            SetFileInformationByHandle(h, FileDispositionInfo, &erase, sizeof erase);
        }
        CloseHandle(h);
    }

    static bool plain(const wchar_t *path, bool directory = false) {
        DWORD attributes = GetFileAttributesW(path);
        return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
               !!(attributes & FILE_ATTRIBUTE_DIRECTORY) == directory;
    }

    bool start(const wchar_t *log) {
        wchar_t root[MAX_PATH] = {}, path[MAX_PATH] = {};
        wcscpy(root, log);
        wchar_t *slash = wcsrchr(root, L'\\');
        if (!slash) return false;
        *slash = 0;
        if (wcslen(root) > MAX_PATH - 88) return false;
        for (const wchar_t *suffix : {L"\\xash3d.exe", L"\\cstrike\\maps\\baldi_original.bnav",
                                      L"\\cstrike\\addons\\amxmodx\\plugins\\baldi_original.amxx"}) {
            wcscpy(path, root);
            wcscat(path, suffix);
            if (!plain(path)) return false;
        }
        for (const wchar_t *suffix : {L"\\cstrike", L"\\addons", L"\\amxmodx"}) {
            wcscat(root, suffix);
            if (!plain(root, true)) return false;
        }
        wcscpy(plugin, root);
        wcscat(plugin, L"\\plugins");
        if (!plain(plugin, true)) return false;
        wcscat(plugin, L"\\school_session_timer.amxx");
        wcscpy(folder, root);
        wcscat(folder, L"\\configs");
        if (!plain(folder, true)) return false;
        wcscat(folder, L"\\maps");
        madeFolder = CreateDirectoryW(folder, NULL) != 0;
        if (!plain(folder, true)) return false;
        wcscpy(list, folder);
        wcscat(list, L"\\plugins-baldi_original.ini");
        if (!create(plugin, timerBytes, sizeof timerBytes)) {
            if (madeFolder) RemoveDirectoryW(folder);
            return false;
        }
        if (!create(list, sessionList, sizeof(sessionList) - 1)) {
            clean(plugin, timerBytes, sizeof timerBytes);
            if (madeFolder) RemoveDirectoryW(folder);
            return false;
        }
        active = true;
        beat();
        return active;
    }

    // school-timer.sma 靠这份列表的修改时间判断地图还开着没。文件内容不用反复写。
    void beat() {
        if (!active) return;
        ULONGLONG now = GetTickCount64();
        if (lastWrite && now - lastWrite < 750) return;
        HANDLE h = CreateFileW(list, GENERIC_READ | FILE_WRITE_ATTRIBUTES, shareRead, NULL, OPEN_EXISTING,
                               FILE_FLAG_OPEN_REPARSE_POINT, NULL);
        if (h == INVALID_HANDLE_VALUE) return;
        bool own = matches(h, sessionList, sizeof(sessionList) - 1);
        FILETIME stamp;
        GetSystemTimeAsFileTime(&stamp);
        if (own && SetFileTime(h, NULL, NULL, &stamp)) lastWrite = now;
        CloseHandle(h);
        if (!own) stop();
    }

    void stop() {
        if (!active) return;
        active = false;
        clean(list, sessionList, sizeof(sessionList) - 1);
        clean(plugin, timerBytes, sizeof timerBytes);
        if (madeFolder) RemoveDirectoryW(folder);
    }
};

static MapSession session;
