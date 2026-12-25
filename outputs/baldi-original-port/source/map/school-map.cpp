// 独立的 Win32 学校地图。墙、门和笔记本的位置在编译时就打进了 EXE。
#define UNICODE
#define _UNICODE
#define NOMINMAX
#define _WIN32_WINNT 0x0601
#define WINVER 0x0601
#include <windows.h>
#include <ole2.h>
#include <gdiplus.h>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cwchar>
#include <initializer_list>
// 老版 32 位 MinGW 的头文件漏了这两个 Win7 声明。
extern "C" __declspec(dllimport) ULONGLONG WINAPI GetTickCount64(void);
extern "C" __declspec(dllimport) BOOL WINAPI SetFileInformationByHandle(HANDLE, FILE_INFO_BY_HANDLE_CLASS,
                                                                        LPVOID, DWORD);
#define SCHOOL_MAP_WINDOW L"BaldiClassic.LocalSchoolMap.2"
using namespace Gdiplus;

struct Line {
    int x0, x1, y0, y1;
};

struct Tile {
    int x, y, carpet;
};

struct Marker {
    int x, y, yaw;
};

struct Book {
    double x, y;
    const wchar_t *name;
    ARGB color;
    bool left;
};

struct Exit {
    Line line;
    const wchar_t *name;
};

#include "school-data.h"
#include "map-log.h"
#include "map-session.h"

static const float W = 460, H = 636;
static const ARGB navy = 0xff101d30, ink = 0xff17283d, white = 0xfff6f9ff, muted = 0xffa8bed3;
static const ARGB mint = 0xff57e7bc, orange = 0xffff8228, blue = 0xff126bff;
static const float unit = 0.104f;

static float px(double x) {
    return 26 + float(x + 2112) * unit;
}

static float py(double y) {
    return 52 + float(2496 - y) * unit;
}

static bool pinned = true, hotkey = false;

static void placeMarker(float x, float y, int w, int h) {
    float scale = fmin(w / W, h / H);
    if (scale <= 0) return;
    // 先扣掉窗口留白，再换回学校坐标。屏幕往下是正，游戏里往北才是正。
    double worldX = ((x - (w - W * scale) / 2) / scale - px(0)) / unit;
    double worldY = (py(0) - (y - (h - H * scale) / 2) / scale) / unit;
    if (!floorAt(worldX, worldY) || (marked && hypot(worldX - mark.x, worldY - mark.y) * unit < 10)) {
        marked = false;
        return;
    }
    mark = {(int)round(worldX), (int)round(worldY), 0};
    marked = true;
}

static void stroke(Graphics& g, ARGB c, float w, float x, float y, float endX, float endY) {
    Pen p(Color(c), w);
    p.SetStartCap(LineCapRound);
    p.SetEndCap(LineCapRound);
    g.DrawLine(&p, x, y, endX, endY);
}

static void box(Graphics& g, ARGB c, float x, float y, float w, float h) {
    SolidBrush br{Color(c)};
    g.FillRectangle(&br, x, y, w, h);
}

static void dot(Graphics& g, ARGB c, float x, float y, float r) {
    SolidBrush br{Color(c)};
    g.FillEllipse(&br, x - r, y - r, r * 2, r * 2);
}

static void label(Graphics& g, const wchar_t *text, float x, float y, float size, ARGB c, bool bold = true) {
    Font f(L"Microsoft YaHei UI", size, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
    SolidBrush br{Color(c)};
    StringFormat fmt;
    fmt.SetAlignment(StringAlignmentCenter);
    fmt.SetLineAlignment(StringAlignmentCenter);
    fmt.SetFormatFlags(StringFormatFlagsNoWrap);
    g.DrawString(text, -1, &f, PointF(x, y), &fmt, &br);
}

static void segment(Graphics& g, const Line& line, ARGB c, float width) {
    stroke(g, c, width, px(line.x0), py(line.y0), px(line.x1), py(line.y1));
}

static void threshold(Graphics& g, float x, float y, float dx, float dy, ARGB c) {
    // 跟着实际门板中心画。半格门要是硬往网格上吸，地图就能带你一头撞墙。
    stroke(g, ink, 6.6f, x - dx, y - dy, x + dx, y + dy);
    stroke(g, c, 4.0f, x - dx, y - dy, x + dx, y + dy);
}

static void drawBook(Graphics& g, float x, float y, ARGB c) {
    box(g, ink, x - 6.8f, y - 8, 13.6f, 16);
    box(g, white, x - 5.5f, y - 6.7f, 11, 13.4f);
    box(g, c, x - 5.2f, y - 6.4f, 10.4f, 11.4f);
    box(g, 0x66ffffff, x - 4.0f, y - 6.4f, 1.1f, 11.4f);
    box(g, white, x - 1.6f, y - 3.8f, 5.1f, 2.4f);
}

static void arrow(Graphics& g, float x, float y, int yaw, float radius) {
    GraphicsState saved = g.Save();
    g.TranslateTransform(x, y);
    g.RotateTransform(float(90 - yaw));
    PointF triangle[] = {
        {0, -radius}, {radius * .72f, radius * .76f}, {0, radius * .42f}, {-radius * .72f, radius * .76f}};
    Pen rim(Color(ink), 4.0f);
    rim.SetLineJoin(LineJoinRound);
    Pen border(Color(white), 2.0f);
    border.SetLineJoin(LineJoinRound);
    SolidBrush color{Color(blue)};
    g.DrawPolygon(&rim, triangle, 4);
    g.DrawPolygon(&border, triangle, 4);
    g.FillPolygon(&color, triangle, 4);
    g.Restore(saved);
}

static void ring(Graphics& g, float x, float y, ARGB color) {
    Pen border(Color(ink), 5.0f), rim(Color(white), 3.9f), center(Color(color), 2.6f);
    for (Pen *p : {&border, &rim, &center})
        g.DrawEllipse(p, x - 7.6f, y - 7.6f, 15.2f, 15.2f);
}

static void render(Graphics& g, int w, int h, bool printable = false) {
    g.Clear(Color(navy));
    float scale = w / W < h / H ? w / W : h / H;
    if (scale <= 0) return;
    g.SetPageUnit(UnitPixel);
    g.TranslateTransform((w - W * scale) / 2, (h - H * scale) / 2);
    g.ScaleTransform(scale, scale);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    Kind kind = current.kind;
    ULONGLONG now = GetTickCount64();
    bool live = following(now);
    dot(g, live ? mint : 0xff82b7ff, 21, 24, 4.2f);
    label(g,
          live               ? L"我的位置"
          : kind == FOYER    ? L"途经门厅"
          : kind == SNAPSHOT ? L"上次定位"
                             : L"开局位置",
          64, 23, 14, white);
    if (live) label(g, L"每秒更新", 149, 23, 13, mint, false);
    if (live)
        label(g, current.time, 246, 23, 12, muted, false);
    else if (school && kind == SNAPSHOT && session.active && now - firstSeen > 4200)
        label(g, L"定位已停，回主菜单重新进图", 212, 23, 13, 0xffffc486, false);
    else if (kind == SNAPSHOT || kind == FOYER)
        label(g, current.time, 164, 23, 13, muted, false);
    if (kind == FOYER) label(g, exits[current.door].name, 254, 23, 13, mint);
    if (!printable && kind == START)
        label(g, session.active ? L"等待进入学校" : L"静态地图 · 未启用定位", 192, 23, 12, muted, false);
    label(g, printable ? L"学校地图" : (pinned ? L"已置顶" : L"未置顶"), 355, 23, 13, muted, false);
    label(g, L"北", 410, 23, 14, white);
    stroke(g, white, 1.8f, 430, 16, 430, 31);
    stroke(g, white, 1.8f, 425, 21, 430, 16);
    stroke(g, white, 1.8f, 435, 21, 430, 16);
    g.SetSmoothingMode(SmoothingModeNone);
    for (const Tile& tile : tiles) {
        box(g, tile.carpet ? 0xfffff5df : 0xffcfe4ec, px(tile.x), py(tile.y + 128), 128 * unit + .12f,
            128 * unit + .12f);
    }
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    for (const Line& wall : walls)
        segment(g, wall, ink, 2.25f);
    for (const Line& window : panes)
        segment(g, window, 0xff57758a, 2.0f);
    for (const Line& door : doors) {
        float x = (px(door.x0) + px(door.x1)) * .5f, y = (py(door.y0) + py(door.y1)) * .5f;
        threshold(g, x, y, (door.x1 - door.x0) * unit * .45f, (door.y1 - door.y0) * unit * .45f, orange);
    }
    for (const Exit& exit : exits) {
        const Line& edge = exit.line;
        float x = (px(edge.x0) + px(edge.x1)) * .5f, y = (py(edge.y0) + py(edge.y1)) * .5f;
        bool closed = sealed & (1u << (&exit - exits));
        threshold(g, x, y, (edge.x1 - edge.x0) * unit * .5f, (edge.y1 - edge.y0) * unit * .5f,
                  closed ? 0xff8393a7 : mint);
        if (edge.x0 == edge.x1)
            x += edge.x0 > 0 ? 24 : -24;
        else
            y += edge.y0 > 0 ? -18 : 16;
        label(g, exit.name, x, y, 13, closed ? muted : mint);
        if (closed) stroke(g, muted, 1.4f, x - 14, y, x + 14, y);
    }
    for (const Book& book : books) {
        float x = px(book.x), y = py(book.y);
        drawBook(g, x, y, book.color);
        label(g, book.name, x + (book.left ? -23.5f : 23.5f), y - .5f, 13, ink);
    }
    // 只有出生点知道朝向。后面改用空心圈，踩在笔记本上也看得见图标。
    if (marked) ring(g, px(mark.x), py(mark.y), 0xffad42ef);
    Marker player = current.pos;
    if (kind == START)
        arrow(g, px(player.x), py(player.y) - 2.7f, player.yaw, 6.8f);
    else {
        ring(g, px(player.x), py(player.y), blue);
        if (live) {
            dot(g, white, px(player.x), py(player.y), 3.8f);
            dot(g, blue, px(player.x), py(player.y), 2.7f);
        }
    }
    box(g, 0xff2b4058, 16, 580, 428, 1);
    if (kind == START)
        arrow(g, 28, 600, 58, 7);
    else
        ring(g, 28, 600, blue);
    label(g,
          live               ? L"我在这里"
          : kind == FOYER    ? L"门厅附近"
          : kind == SNAPSHOT ? L"记录位置"
                             : L"出生点",
          70, 600, 13, white);
    drawBook(g, 142, 600, 0xffef737b);
    label(g, L"笔记本", 179, 600, 13, white);
    threshold(g, 251, 600, 6, 0, orange);
    label(g, L"内门", 282, 600, 13, white);
    threshold(g, 358, 600, 6, 0, mint);
    label(g, L"出口", 391, 600, 13, white);
    if (printable)
        label(g, L"23 处内门     /     4 个出口     /     7 本笔记本", 230, 622, 12, muted, false);
    else
        label(g,
              hotkey ? L"F9  显示或隐藏    ·    右键标点    ·    双击切换置顶"
                     : L"右键标点    ·    双击切换置顶    ·    点击任务栏恢复",
              230, 622, 12, muted, false);
}

static void refresh(HWND wnd) {
    InvalidateRect(wnd, NULL, FALSE);
}

static void showMap(HWND wnd) {
    // F9 叫出地图也别抢焦点。人在跑路，W 松不得。
    ShowWindow(wnd, SW_SHOWNOACTIVATE);
    SetWindowPos(wnd, pinned ? HWND_TOPMOST : HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    refresh(wnd);
}

static LRESULT CALLBACK windowProc(HWND wnd, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
        case WM_CREATE:
            hotkey = RegisterHotKey(wnd, 1, 0x4000, VK_F9) != 0;
            gameLog.locate();
            session.start(gameLog.path);
            gameLog.poll();
            SetTimer(wnd, 1, 200, NULL);
            return 0;
        case WM_TIMER: {
            session.beat();
            static DWORD lastPaint = 0;
            if (gameLog.poll() || GetTickCount() - lastPaint >= 1000) {
                lastPaint = GetTickCount();
                if (!IsIconic(wnd)) refresh(wnd);
            }
            return 0;
        }
        case WM_RBUTTONDOWN: {
            RECT rc;
            GetClientRect(wnd, &rc);
            placeMarker((short)LOWORD(l), (short)HIWORD(l), rc.right, rc.bottom);
            refresh(wnd);
            return 0;
        }
        case WM_HOTKEY:
            if (IsIconic(wnd) || !IsWindowVisible(wnd))
                showMap(wnd);
            else
                ShowWindow(wnd, SW_SHOWMINNOACTIVE);
            return 0;
        case WM_LBUTTONDBLCLK:
            pinned = !pinned;
            SetWindowPos(wnd, pinned ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            refresh(wnd);
            return 0;
        case WM_GETMINMAXINFO: {
            MINMAXINFO *info = (MINMAXINFO *)l;
            info->ptMinTrackSize.x = 314;
            info->ptMinTrackSize.y = 443;
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(wnd, &ps);
            RECT rc;
            GetClientRect(wnd, &rc);
            // 先把整张地图画到内存，再一次贴到窗口，拖着改大小时不闪。
            if (rc.right > 0 && rc.bottom > 0) {
                Bitmap bitmap(rc.right, rc.bottom, PixelFormat32bppPARGB);
                {
                    Graphics image(&bitmap);
                    render(image, rc.right, rc.bottom);
                }
                Graphics surface(dc);
                surface.DrawImage(&bitmap, 0, 0, (INT)rc.right, (INT)rc.bottom);
            }
            EndPaint(wnd, &ps);
            return 0;
        }
        case WM_DESTROY:
            session.stop();
            if (hotkey) UnregisterHotKey(wnd, 1);
            KillTimer(wnd, 1);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(wnd, msg, w, l);
}

static int check() {
    const char *header =
        "[baldi_original.amxx] BALDI_STATUS map=baldi_original state=1 alive=1 nav_nodes=746";
    const char *sample =
        "[2026:12:14|21:23:21] L 12/14/2026 - 21:23:21: [baldi_original.amxx] BALDI_STATUS player_origin=(537.47 -1733.10 36.03) view_ofs=(0 0 27.00) books=2 exits=0";
    if (px(-10) >= px(0) || py(10) >= py(0)) return 1;
    parseLine(sample);
    if (current.kind != START) return 2;
    parseLine(header);
    parseLine(sample);
    if (current.kind != SNAPSHOT || current.pos.x != 537 || current.pos.y != -1733 ||
        !wcsstr(current.time, L"21:23:21"))
        return 3;
    parseLine(header);
    parseLine("[baldi_original.amxx] BALDI_STATUS player_origin=(4200 1200 36)");
    if (current.pos.x != 537) return 4;
    placeMarker(40 + px(-2048), py(1408), 540, 636);
    if (!marked || mark.x != -2048 || mark.y != 1408) return 5;
    placeMarker(40 + px(-2048), py(1408), 540, 636);
    if (marked) return 6;
    parseLine("[baldi_original.amxx] BALDI_ESCAPE sealed=West count=1 last=-1");
    if (current.kind != FOYER || sealed != 2 || current.pos.x != -1498 || current.pos.y != 384) return 7;
    parseLine("[baldi_original.amxx] BALDI_ESCAPE open=East depth=78.36");
    if (current.pos.x != 1522 || current.pos.y != 256 || sealed != 2) return 8;
    parseLine("[baldi_original.amxx] BALDI_CAPTURE face time=492.45");
    if (current.kind != START || school || sealed) return 9;
    parseLine(header);
    parseLine(sample);
    parseLine("Host_EndGame: disconnected from server");
    if (current.kind != START || school) return 10;
    parseLine("[baldi_original.amxx] BALDI_STATUS map=baldi_secret state=1 alive=1 nav_nodes=746");
    parseLine(sample);
    if (current.kind != START) return 11;
    parseLine(header);
    parseLine(sample);
    parseLine("Stopped with reason");
    if (school) return 12;
    return 0;
}

// 用 build-map.cjs 准备的日志片段回放一次，只在测试时调用。
static int replay() {
    // 先换文件，第一次轮询要读出新内容，紧接着再读不能重复报更新。
    for (int i = 0; i < 7; i++) {
        wsprintfW(gameLog.path, L"build\\replay-%d.txt", i);
        if (!gameLog.poll() || gameLog.poll()) return 20 + i;
        if (i == 0 && (current.kind != SNAPSHOT || current.pos.x != 0 || current.pos.y != -2176)) return 30;
        if (i == 1 && (current.kind != SNAPSHOT || current.pos.x != 537 || current.pos.y != -1733)) return 31;
        if (i >= 2 && i <= 4 &&
            (current.kind != FOYER || current.door != i - 2 || sealed != ((1u << (i - 1)) - 1)))
            return 30 + i;
        if (i == 5 && (current.kind != START || school || sealed)) return 35;
        if (i == 6 && (current.kind != SNAPSHOT || current.pos.y != -2176)) return 36;
    }
    // 再盯住同一份文件，依次模拟追加、半行、补齐、结束游戏和截断。
    HANDLE f = CreateFileW(L"build\\replay-5.txt", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 37;
    LARGE_INTEGER zero = {};
    LONGLONG lengths[6];
    for (int i = 0; i < 6; ++i) {
        wchar_t path[64];
        wsprintfW(path, L"build\\replay-%d.txt", i);
        WIN32_FILE_ATTRIBUTE_DATA attr;
        if (!GetFileAttributesExW(path, GetFileExInfoStandard, &attr)) return 38;
        lengths[i] = attr.nFileSizeLow;
    }
    auto readTo = [&](LONGLONG n) {
        return SetFilePointerEx(f, zero, NULL, FILE_BEGIN) && gameLog.consume(f, n);
    };
    if (!readTo(lengths[0]) || current.kind != SNAPSHOT || current.pos.y != -2176) return 39;
    if (!readTo(lengths[1] - 1) || current.pos.y != -2176) return 40;
    if (!readTo(lengths[1]) || current.pos.x != 537 || current.pos.y != -1733) return 41;
    if (!readTo(lengths[4]) || sealed != 7 || current.door != 2) return 42;
    if (!readTo(lengths[5]) || school || sealed || current.kind != START) return 43;
    if (!readTo(lengths[0]) || current.kind != SNAPSHOT || current.pos.y != -2176) return 44;
    CloseHandle(f);
    return 0;
}

static int preview() {
    CLSID png;
    if (FAILED(CLSIDFromString((LPOLESTR)L"{557CF406-1A04-11D3-9A73-0000F81EF32E}", &png))) return 8;
    Bitmap large(920, 1272, PixelFormat32bppARGB);
    {
        Graphics g(&large);
        render(g, 920, 1272, true);
    }
    if (large.Save(L"school-map.png", &png, NULL) != Ok) return 9;
    Bitmap example(414, 572, PixelFormat32bppARGB);
    recordFix("[2026:12:14|21:23:21]", 537, -1733, SNAPSHOT);
    hotkey = true;
    school = true;
    samples = 2;
    {
        Graphics g(&example);
        render(g, 414, 572);
    }
    if (example.Save(L"build\\map-live-example.png", &png, NULL) != Ok) return 10;
    school = true;
    parseLine("[2026:12:14|21:35:10] [baldi_original.amxx] BALDI_ESCAPE sealed=North count=3 last=3");
    sealed = 7;
    {
        Graphics g(&example);
        render(g, 414, 572);
    }
    return example.Save(L"build\\map-door-example.png", &png, NULL) == Ok ? 0 : 14;
}

static int run(HINSTANCE instance) {
    HWND old = FindWindowW(SCHOOL_MAP_WINDOW, NULL);
    if (old) {
        ShowWindow(old, SW_SHOWNOACTIVATE);
        return 0;
    }
    WNDCLASSW cls = {};
    cls.lpfnWndProc = windowProc;
    cls.hInstance = instance;
    cls.lpszClassName = SCHOOL_MAP_WINDOW;
    cls.style = CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW;
    cls.hCursor = LoadCursor(NULL, IDC_ARROW);
    cls.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    if (!RegisterClassW(&cls)) return 11;
    RECT area;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    int height = (int)fmin(590.0, area.bottom - area.top - 82.0);
    RECT size = {0, 0, (LONG)(height * W / H), height};
    AdjustWindowRectEx(&size, WS_OVERLAPPEDWINDOW, FALSE, WS_EX_TOPMOST);
    int width = size.right - size.left;
    height = size.bottom - size.top;
    HWND wnd =
        CreateWindowExW(WS_EX_TOPMOST, SCHOOL_MAP_WINDOW, L"学校地图", WS_OVERLAPPEDWINDOW,
                        area.right - width - 12, area.top + 12, width, height, NULL, NULL, instance, NULL);
    if (!wnd) return 12;
    ShowWindow(wnd, SW_SHOWNOACTIVATE);
    UpdateWindow(wnd);
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}

// 只在隔离的游戏副本中跑。沿用窗口里的计时和读日志逻辑，全程不发键鼠输入。

static int testSession() {
    if (GetFileAttributesW(L".map-session-lab") == INVALID_FILE_ATTRIBUTES) return 50;
    gameLog.locate();
    if (!session.start(gameLog.path)) return 51;
    gameLog.poll();
    ULONGLONG start = GetTickCount64();
    bool east = false, west = false, initial = false;
    int code = 52;
    while (GetTickCount64() - start < 50000) {
        Sleep(200);
        session.beat();
        gameLog.poll();
        if (!following(GetTickCount64())) continue;
        if (current.pos.x == 0 && current.pos.y == -2176) initial = true;
        if (current.pos.x == 537 && current.pos.y == -1733) east = true;
        if (current.pos.x == -538 && current.pos.y == -1728) west = true;
        if (initial && east && west && samples >= 9) {
            code = 0;
            break;
        }
    }
    session.stop();
    return code;
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR args, int) {
    if (!strcmp(args, "--test-session")) return testSession();
    if (!strcmp(args, "--check")) return check();
    if (!strcmp(args, "--replay")) return replay();
    if (!strcmp(args, "--check-log")) {
        gameLog.locate();
        return gameLog.poll() ? 0 : 45;
    }
    typedef BOOL(WINAPI * DpiFn)();
    DpiFn dpi = (DpiFn)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDPIAware");
    if (dpi) dpi();
    GdiplusStartupInput init;
    ULONG_PTR token;
    if (GdiplusStartup(&token, &init, NULL) != Ok) return 13;
    int code = !strcmp(args, "--preview") ? preview() : run(instance);
    session.stop();
    GdiplusShutdown(token);
    return code;
}
