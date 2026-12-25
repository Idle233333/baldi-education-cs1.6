// 只给单机测试用。沿用 baldi_status 的输出，客户端和命令都不用改。
#include <amxmodx>

new const listFile[] = "addons/amxmodx/configs/maps/plugins-baldi_original.ini";

public plugin_init()
{
    register_plugin("Offline status timer", "1.0", "School Map");
    new mapName[32];
    get_mapname(mapName, charsmax(mapName));
    if (is_dedicated_server() || !equal(mapName, "baldi_original")) return;
    set_task(1.0, "SampleStatus", 0, "", 0, "b");
}

public SampleStatus()
{
    // 只跟本地开图的 1 号玩家，机器人和 HLTV 都跳过。
    if (!is_user_alive(1) || is_user_bot(1) || is_user_hltv(1) || !get_cvar_num("sv_lan")) return;
    if (!file_exists(listFile)) return;

    // 地图每隔约 750 毫秒更新一次列表时间。超过两秒没动静就别再刷日志了。
    new lastUpdate = GetFileTime(listFile, FileTime_LastChange);
    new ageSeconds = get_systime() - lastUpdate;
    if (lastUpdate <= 0 || ageSeconds < -1 || ageSeconds > 2) return;
    server_cmd("baldi_status");
}
