// 定时调用 baldi_status 也只读普通日志。只有 SNAPSHOT 对得上玩家的实际坐标。
enum Kind { START, SNAPSHOT, FOYER, MANUAL };

struct Fix {
    Marker pos = spawnPoint;
    Kind kind = START;
    wchar_t time[22] = {};
    int door = -1;
};

static bool floorAt(double x, double y) {
    for (const Tile& t : tiles)
        if (x >= t.x && x <= t.x + 128 && y >= t.y && y <= t.y + 128) return true;
    return false;
}

static Fix current;
static bool marked = false;
static Marker mark;
static bool school = false, waitingOrigin = false;
static unsigned sealed = 0;
static ULONGLONG lastSample = 0, firstSeen = 0;
static unsigned samples = 0;

// 读到旧日志的最后几行还不能算在跟踪。至少等两次独立采样，断了 2.6 秒就挂起。
static bool following(ULONGLONG now) {
    return school && current.kind == SNAPSHOT && samples >= 2 && now - lastSample <= 2600;
}

static void resetRun() {
    current = Fix{};
    school = waitingOrigin = marked = false;
    sealed = 0;
    firstSeen = lastSample = 0;
    samples = 0;
}

static void recordFix(const char *line, int x, int y, Kind kind, int door = -1) {
    current = Fix{};
    current.pos = {x, y, 0};
    current.kind = kind;
    current.door = door;
    if (kind == SNAPSHOT) {
        ULONGLONG now = GetTickCount64();
        if (!samples || now - lastSample > 2600) {
            samples = 1;
            lastSample = now;
        } else if (now - lastSample > 350) {
            samples++;
            lastSample = now;
        }
    }
    int year, month, day, hour, minute, second;
    if (sscanf(line, "[%4d:%2d:%2d|%2d:%2d:%2d]", &year, &month, &day, &hour, &minute, &second) == 6) {
        SYSTEMTIME now;
        GetLocalTime(&now);
        if (year == now.wYear && month == now.wMonth && day == now.wDay)
            wsprintfW(current.time, L"%02d:%02d:%02d", hour, minute, second);
        else
            wsprintfW(current.time, L"%02d/%02d  %02d:%02d:%02d", month, day, hour, minute, second);
    }
}

static void parseLine(const char *line) {
    const char *data = strstr(line, "[baldi_original.amxx] ");
    if (!data) {
        if (strstr(line, "Host_EndGame:") || strstr(line, "Game started at ") ||
            strstr(line, "Stopped with reason") || strstr(line, "Setting up renderer..."))
            resetRun();
        return;
    }
    data += strlen("[baldi_original.amxx] ");
    if (!strncmp(data, "BALDI_CAPTURE ", 14) || strstr(data, "BALDI_ESCAPE finish=") ||
        strstr(data, "BALDI_BONUS transfer=") || strstr(data, "BALDI_BONUS scene=")) {
        resetRun();
        return;
    }
    // 状态和坐标分两行写。确认人还在学校，再读下一条 player_origin。
    if (strstr(data, "BALDI_STATUS map=") == data) {
        if (strstr(data, "BALDI_STATUS map=baldi_original state=1 alive=1 ") != data) {
            resetRun();
            return;
        }
        if (!school) firstSeen = GetTickCount64();
        school = waitingOrigin = true;
        return;
    }
    if (!school) return;
    if (waitingOrigin && strstr(data, "BALDI_STATUS player_origin=") == data) {
        waitingOrigin = false;
        double x, y, z;
        char end;
        if (sscanf(data, "BALDI_STATUS player_origin=(%lf %lf %lf%c", &x, &y, &z, &end) == 4 && end == ')' &&
            z > 0 && z < 256 && floorAt(x, y)) {
            if (strstr(data, " exits=0")) sealed = 0;
            recordFix(line, (int)round(x), (int)round(y), SNAPSHOT);
        }
        return;
    }
    // 门开了还是封了，只能推断人到过哪个门厅。别把它当精确定位。
    char side[8] = {};
    bool closed = sscanf(data, "BALDI_ESCAPE sealed=%7s", side) == 1;
    if (!closed && sscanf(data, "BALDI_ESCAPE open=%7s", side) != 1) return;
    const char *names[] = {"South", "West", "North", "East"};
    for (int i = 0; i < 4; ++i)
        if (!strcmp(side, names[i])) {
            if (closed) sealed |= 1u << i;
            const Line& door = exits[i].line;
            // NearExit 的中心在门内 102.4 个单位。开门日志写了实际深度就优先用它。
            const int dx[] = {0, 1, 0, -1}, dy[] = {1, 0, -1, 0};
            double depth = 102.4, loggedDepth;
            if (!closed && sscanf(data, "BALDI_ESCAPE open=%7s depth=%lf", side, &loggedDepth) == 2 &&
                loggedDepth >= -32 && loggedDepth <= 110)
                depth = loggedDepth;
            recordFix(line, (door.x0 + door.x1) / 2 + dx[i] * (int)round(depth),
                      (door.y0 + door.y1) / 2 + dy[i] * (int)round(depth), FOYER, i);
            return;
        }
}

struct GameLog {
    wchar_t path[MAX_PATH] = {};
    LONGLONG offset = 0, size = -1;
    BY_HANDLE_FILE_INFORMATION previous = {};
    char first[160] = {};
    DWORD headerSize = 0;

    // 从地图工具所在目录找日志，兼顾放在工作区、模组目录和运行目录的情况。
    void locate() {
        wchar_t base[MAX_PATH] = {};
        if (GetModuleFileNameW(NULL, base, MAX_PATH) >= MAX_PATH) return;
        wchar_t *end = wcsrchr(base, L'\\');
        if (!end) return;
        end[1] = 0;
        const wchar_t *paths[] = {L"outputs\\baldi-original-port\\runtime\\baldi-original.log",
                                  L"runtime\\baldi-original.log", L"baldi-original.log"};
        for (const wchar_t *suffix : paths) {
            if (wcslen(base) + wcslen(suffix) >= MAX_PATH) continue;
            wchar_t candidate[MAX_PATH];
            wcscpy(candidate, base);
            wcscat(candidate, suffix);
            if (!path[0]) wcscpy(path, candidate);
            if (GetFileAttributesW(candidate) != INVALID_FILE_ATTRIBUTES) {
                wcscpy(path, candidate);
                return;
            }
        }
    }

    // 每次读完都关文件，游戏随时能换日志，咱别占着不放。
    bool poll() {
        HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (f == INVALID_HANDLE_VALUE) {
            if (size != -1 &&
                (GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND)) {
                size = -1;
                offset = headerSize = 0;
                resetRun();
                return true;
            }
            return false;
        }
        bool updated = consume(f);
        CloseHandle(f);
        return updated;
    }

    bool consume(HANDLE f, LONGLONG prefix = -1) {
        BY_HANDLE_FILE_INFORMATION info;
        if (!GetFileInformationByHandle(f, &info)) return false;
        LONGLONG length = (LONGLONG(info.nFileSizeHigh) << 32) + info.nFileSizeLow;
        // 回放时逐次放宽可读长度，拿一份真日志模拟游戏还在往后写。
        if (prefix >= 0 && prefix < length) length = prefix;
        bool sameFile = previous.nFileIndexHigh == info.nFileIndexHigh &&
                        previous.nFileIndexLow == info.nFileIndexLow &&
                        !CompareFileTime(&previous.ftCreationTime, &info.ftCreationTime);
        if (sameFile && length == size && !CompareFileTime(&previous.ftLastWriteTime, &info.ftLastWriteTime))
            return false;
        char head[sizeof first];
        DWORD headerRead;
        if (!ReadFile(f, head, length < LONGLONG(sizeof head) ? DWORD(length) : sizeof head, &headerRead,
                      NULL))
            return false;
        // 可能还是同一个文件名，内容却已经是下一局。除了看长度，还得比对开头。
        bool restart =
            !sameFile || length <= size || headerRead < headerSize || memcmp(head, first, headerSize);
        static char tail[512 * 1024 + 1];
        LARGE_INTEGER start;
        start.QuadPart = restart ? 0 : offset;
        // 日志太长只看末尾 512 KiB，第一行可能从半截开始，下面会跳过它。
        bool tailOnly = length - start.QuadPart > LONGLONG(sizeof(tail) - 1);
        if (tailOnly) start.QuadPart = length - (sizeof(tail) - 1);
        DWORD bytesRead = 0, bytesWanted = DWORD(length - start.QuadPart);
        if (!SetFilePointerEx(f, start, NULL, FILE_BEGIN) ||
            !ReadFile(f, tail, bytesWanted, &bytesRead, NULL) || bytesRead != bytesWanted)
            return false;
        if (restart || tailOnly) resetRun();
        previous = info;
        size = length;
        headerSize = headerRead;
        memcpy(first, head, headerRead);
        tail[bytesRead] = 0;
        char *begin = tail;
        char *end;
        while ((end = strchr(begin, '\n')) != NULL) {
            *end = 0;
            if (!tailOnly || begin != tail) parseLine(begin);
            begin = end + 1;
        }
        // 最后一行没写完，把读头留在行首。下次补齐了一起读。
        offset = start.QuadPart + (begin - tail);
        return true;
    }
};

static GameLog gameLog;
