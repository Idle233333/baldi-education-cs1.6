// 冒充本地 client_cs16.dll，记录原客户端收到了哪些调用。测试不需要启动游戏。
#include <windows.h>

__declspec(dllexport) int __cdecl Initialize(void *engine, int version) {
    (void)engine;
    (void)version;
    return 1;
}

__declspec(dllexport) void __cdecl HUD_Init(void) {
}

__declspec(dllexport) int __cdecl HUD_VidInit(void) {
    return 1;
}

// 73 是这里约定的返回值。读到它就知道 CS 的重绘回调确实跑过。
__declspec(dllexport) int __cdecl HUD_Redraw(float time, int intermission) {
    (void)time;
    (void)intermission;
    return 73;
}

static int key_count, key_last, key_last_edge;

__declspec(dllexport) int __cdecl HUD_Key_Event(int down, int key, const char *binding) {
    (void)binding;
    key_count++;
    key_last = key;
    key_last_edge = down;
    return 1;
}

// 0 看累计次数，1 看最后一个键，2 看最后一次是按下还是松开。
__declspec(dllexport) int __cdecl MockKeyState(int mode) {
    return mode == 1 ? key_last : mode == 2 ? key_last_edge : key_count;
}

__declspec(dllexport) void __cdecl HUD_Reset(void) {
}

__declspec(dllexport) void __cdecl HUD_Shutdown(void) {
}

__declspec(dllexport) void __cdecl IN_MouseEvent(int state) {
    (void)state;
}

static float look_yaw, look_pitch;

__declspec(dllexport) void __cdecl IN_ClientLookEvent(float yaw, float pitch) {
    look_yaw = yaw;
    look_pitch = pitch;
}

// 给前进和横移各留一个固定值，方便 classic_checks.inc 查翻转后的正负号。
__declspec(dllexport) void __cdecl CL_CreateMove(float dt, void *movement, int active) {
    float *cmd = (float *)movement;
    (void)dt;
    (void)active;
    cmd[1] = look_pitch;
    cmd[2] = look_yaw;
    cmd[4] = 210;
    cmd[5] = 85;
}

__declspec(dllexport) void __cdecl V_CalcRefdef(float *view) {
    view[5] = 2;
    view[6] = 1;
    view[10] = -1;
    view[14] = 1;
}

__declspec(dllexport) void __cdecl CAM_Think(void) {
}

__declspec(dllexport) void __cdecl F(void *api) {
    void **slot = (void **)api;
    slot[14] = (void *)CL_CreateMove;
    slot[19] = (void *)V_CalcRefdef;
    slot[0] = (void *)Initialize;
    slot[1] = (void *)HUD_Init;
    slot[2] = (void *)HUD_VidInit;
    slot[3] = (void *)HUD_Redraw;
    slot[5] = (void *)HUD_Reset;
    slot[11] = (void *)IN_MouseEvent;
    slot[26] = (void *)HUD_Shutdown;
    slot[34] = (void *)HUD_Key_Event;
}
