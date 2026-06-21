#include <Debug.h>
#include <core/Functions.h>

#include <kenshi/Globals.h>
#include <kenshi/GameWorld.h>
#include <kenshi/ZoneManager.h>
#include <kenshi/gui/ForgottenGUI.h>
#include <kenshi/gui/MainBarGUI.h>
#include <kenshi/gui/LoadingWindow.h>

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

#include <cctype>
#include <fstream>
#include <sstream>
#include <string>

namespace
{
    static const char* LOG = "TravellingLoadPause";

    struct Config
    {
        bool enabled;
        bool pauseOnTravellingLoad;
        bool restorePreviousSpeed;
        bool showNotifications;
        bool debugLog;

        Config()
            : enabled(true)
            , pauseOnTravellingLoad(true)
            , restorePreviousSpeed(true)
            , showNotifications(false)
            , debugLog(false)
        {
        }
    };

    struct PauseState
    {
        bool active;
        bool wasPausedBefore;
        float frameSpeedMult;
        int debugLogCooldown;

        PauseState()
            : active(false)
            , wasPausedBefore(false)
            , frameSpeedMult(1.0f)
            , debugLogCooldown(0)
        {
        }
    };

    Config g_config;
    PauseState g_pause;
    std::string g_pluginDir;
    bool g_deferredHooksInstalled = false;
    int g_framesSinceSessionReady = 0;
    int g_framesSinceLoadingMessageShown = 99999;

    std::string Trim(const std::string& value)
    {
        size_t start = 0;
        while (start < value.size() && std::isspace(static_cast<unsigned char>(value[start])))
            ++start;
        size_t end = value.size();
        while (end > start && std::isspace(static_cast<unsigned char>(value[end - 1])))
            --end;
        return value.substr(start, end - start);
    }

    std::string ToLower(std::string value)
    {
        for (size_t i = 0; i < value.size(); ++i)
            value[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(value[i])));
        return value;
    }

    bool ParseBool(const std::string& raw, bool fallback)
    {
        std::string value = ToLower(Trim(raw));
        if (value == "true" || value == "1")
            return true;
        if (value == "false" || value == "0")
            return false;
        return fallback;
    }

    bool ParseJsonBool(const std::string& json, const std::string& key, bool fallback)
    {
        const std::string needle = "\"" + key + "\"";
        size_t keyPos = json.find(needle);
        if (keyPos == std::string::npos)
            return fallback;

        size_t colon = json.find(':', keyPos + needle.size());
        if (colon == std::string::npos)
            return fallback;

        size_t valueStart = colon + 1;
        while (valueStart < json.size() && std::isspace(static_cast<unsigned char>(json[valueStart])))
            ++valueStart;

        size_t valueEnd = valueStart;
        while (valueEnd < json.size() && json[valueEnd] != ',' && json[valueEnd] != '}' && json[valueEnd] != '\n' && json[valueEnd] != '\r')
            ++valueEnd;

        return ParseBool(json.substr(valueStart, valueEnd - valueStart), fallback);
    }

    std::string GetPluginDirectory()
    {
        char path[MAX_PATH] = {};
        HMODULE module = NULL;
        if (!GetModuleHandleExA(
                GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCSTR>(&GetPluginDirectory),
                &module))
        {
            return ".";
        }

        GetModuleFileNameA(module, path, MAX_PATH);
        std::string full(path);
        const size_t slash = full.find_last_of("\\/");
        if (slash == std::string::npos)
            return full;
        return full.substr(0, slash);
    }

    std::string GetKenshiRootDirectory()
    {
        char path[MAX_PATH] = {};
        GetModuleFileNameA(NULL, path, MAX_PATH);
        std::string full(path);
        const size_t slash = full.find_last_of("\\/");
        if (slash == std::string::npos)
            return full;
        return full.substr(0, slash);
    }

    void LoadConfigFromPath(const std::string& configPath)
    {
        std::ifstream file(configPath.c_str());
        if (!file.is_open())
            return;

        std::ostringstream buffer;
        buffer << file.rdbuf();
        const std::string json = buffer.str();

        g_config.enabled = ParseJsonBool(json, "enabled", g_config.enabled);
        g_config.pauseOnTravellingLoad = ParseJsonBool(json, "pause_on_travelling_load", g_config.pauseOnTravellingLoad);
        g_config.restorePreviousSpeed = ParseJsonBool(json, "restore_previous_speed", g_config.restorePreviousSpeed);
        g_config.showNotifications = ParseJsonBool(json, "show_notifications", g_config.showNotifications);
        g_config.debugLog = ParseJsonBool(json, "debug_log", g_config.debugLog);

        DebugLog(std::string(LOG) + ": config loaded from " + configPath);
    }

    void LoadConfig()
    {
        g_pluginDir = GetPluginDirectory();
        const std::string kenshiRoot = GetKenshiRootDirectory();
        const std::string configPaths[] = {
            g_pluginDir + "\\mod-config.json",
            kenshiRoot + "\\mods\\TravellingLoadPause\\mod-config.json",
        };

        for (size_t i = 0; i < sizeof(configPaths) / sizeof(configPaths[0]); ++i)
        {
            std::ifstream probe(configPaths[i].c_str());
            if (probe.is_open())
            {
                LoadConfigFromPath(configPaths[i]);
                return;
            }
        }

        DebugLog(std::string(LOG) + ": mod-config.json not found, using defaults");
    }

    void DebugPause(const std::string& message)
    {
        if (g_config.debugLog)
            DebugLog(message);
    }

    bool IsPostSaveLoadGracePeriod()
    {
        return g_framesSinceSessionReady < 480;
    }

    bool IsInPlayableSession()
    {
        if (!ou || !ou->zoneMgr)
            return false;
        if (ou->isLoadingFromASaveGame())
            return false;
        return true;
    }

    bool IsMainBarLoadingPanelVisible()
    {
        if (!gui || !gui->mainbar || !gui->mainbar->loadingPanel)
            return false;
        return gui->mainbar->loadingPanel->getVisible();
    }

    bool IsWildernessLoadingUiVisible()
    {
        if (gui && gui->isLoadingMessageVisible())
            return true;
        if (IsMainBarLoadingPanelVisible())
            return true;
        return false;
    }

    bool IsTravellingLoadActive()
    {
        if (!IsInPlayableSession())
            return false;
        if (IsPostSaveLoadGracePeriod())
            return false;

        if (IsWildernessLoadingUiVisible())
            return true;

        if (g_pause.active && g_framesSinceLoadingMessageShown < 180)
            return true;

        return false;
    }

    void ApplyGameSpeedPause();
    void RestoreGameSpeed();
    void BeginTravellingLoadPause();
    void TryEndTravellingLoad();
    void EndTravellingLoadPause();

    void ApplyGameSpeedPause()
    {
        if (!ou)
            return;

        ou->setGameSpeed(0.0f, true);
        ou->setFrameSpeedMultiplier(0.0f);

        if (!ou->isPaused())
        {
            ou->userPause(true);
            ou->togglePause(true);
        }

        if (gui)
            gui->showPauseMessage(true);
    }

    void RestoreGameSpeed()
    {
        if (!ou)
            return;

        if (gui)
            gui->showPauseMessage(false);

        if (!g_pause.wasPausedBefore)
        {
            ou->togglePause(false);
            ou->userPause(false);
        }

        if (g_config.restorePreviousSpeed)
        {
            ou->setFrameSpeedMultiplier(g_pause.frameSpeedMult);
            ou->setGameSpeed(g_pause.frameSpeedMult, true);
        }
    }

    void BeginTravellingLoadPause()
    {
        if (!g_config.enabled || !g_config.pauseOnTravellingLoad)
            return;
        if (!ou || !ou->zoneMgr)
            return;
        if (ou->isLoadingFromASaveGame())
            return;
        if (IsPostSaveLoadGracePeriod())
            return;

        g_framesSinceLoadingMessageShown = 0;

        if (!g_pause.active)
        {
            g_pause.wasPausedBefore = ou->isPaused();
            g_pause.frameSpeedMult = ou->getFrameSpeedMultiplier();
            if (g_pause.frameSpeedMult <= 0.0f)
                g_pause.frameSpeedMult = 1.0f;
            g_pause.active = true;

            if (g_config.showNotifications && ou)
                ou->showPlayerAMessage("Travelling Load Pause: map loading", false);

            DebugLog(std::string(LOG) + ": pause begin");
        }

        ApplyGameSpeedPause();
    }

    void EndTravellingLoadPause()
    {
        if (!ou || !g_pause.active)
            return;

        RestoreGameSpeed();
        g_pause.active = false;
        std::ostringstream log;
        log << LOG << ": pause released (restored speed=" << g_pause.frameSpeedMult << ")";
        DebugPause(log.str());
    }

    void TryEndTravellingLoad()
    {
        if (!g_pause.active)
            return;
        if (IsTravellingLoadActive())
            return;

        EndTravellingLoadPause();

        if (g_config.showNotifications && ou)
            ou->showPlayerAMessage("Travelling Load Pause: resumed", false);
    }

    void PollTravellingLoad()
    {
        if (!g_config.enabled || !g_config.pauseOnTravellingLoad || !IsInPlayableSession())
            return;

        static bool wasActive = false;
        const bool active = IsTravellingLoadActive();

        if (g_pause.active && !active)
            TryEndTravellingLoad();
        else if (g_pause.active && active)
            ApplyGameSpeedPause();

        wasActive = active;
    }

    void UpdateTravellingLoadPause()
    {
        if (!g_config.enabled || !g_config.pauseOnTravellingLoad || !IsInPlayableSession())
            return;

        if (g_config.debugLog && (IsTravellingLoadActive() || g_pause.active))
        {
            if (--g_pause.debugLogCooldown <= 0)
            {
                g_pause.debugLogCooldown = 120;
                std::ostringstream log;
                log << LOG << ": active=" << (IsTravellingLoadActive() ? 1 : 0)
                    << " paused=" << (g_pause.active ? 1 : 0)
                    << " loadingMsg=" << (gui && gui->isLoadingMessageVisible() ? 1 : 0)
                    << " sinceMsg=" << g_framesSinceLoadingMessageShown
                    << " grace=" << (IsPostSaveLoadGracePeriod() ? 1 : 0);
                DebugLog(log.str());
            }
        }

        PollTravellingLoad();
    }

    void (*ForgottenGUI__showLoadingMessage_orig)(ForgottenGUI*, bool) = NULL;
    void ForgottenGUI__showLoadingMessage_hook(ForgottenGUI*, bool);

    void (*GameWorld__charsUpdate_orig)(GameWorld*) = NULL;
    void (*GameWorld__charsUpdatePaused_orig)(GameWorld*) = NULL;
    void GameWorld__charsUpdate_hook(GameWorld*);

    void ForgottenGUI__showLoadingMessage_hook(ForgottenGUI* self, bool on)
    {
        if (on)
            BeginTravellingLoadPause();

        ForgottenGUI__showLoadingMessage_orig(self, on);

        if (on)
            ApplyGameSpeedPause();
        else
            TryEndTravellingLoad();
    }

    void GameWorld__charsUpdate_hook(GameWorld* self)
    {
        if (g_pause.active && GameWorld__charsUpdatePaused_orig)
            GameWorld__charsUpdatePaused_orig(self);
        else
            GameWorld__charsUpdate_orig(self);
    }

    void InstallHooks()
    {
        if (!g_config.pauseOnTravellingLoad)
            return;

        if (KenshiLib::SUCCESS != KenshiLib::AddHook(
                KenshiLib::GetRealAddress(&ForgottenGUI::showLoadingMessage),
                &ForgottenGUI__showLoadingMessage_hook,
                &ForgottenGUI__showLoadingMessage_orig))
        {
            ErrorLog(std::string(LOG) + ": failed to hook ForgottenGUI::showLoadingMessage");
        }
        else
        {
            DebugLog(std::string(LOG) + ": showLoadingMessage hook OK");
        }

        if (KenshiLib::SUCCESS != KenshiLib::AddHook(
                KenshiLib::GetRealAddress(&GameWorld::charsUpdate),
                &GameWorld__charsUpdate_hook,
                &GameWorld__charsUpdate_orig))
        {
            ErrorLog(std::string(LOG) + ": failed to hook GameWorld::charsUpdate");
        }
        else
        {
            DebugLog(std::string(LOG) + ": charsUpdate hook OK");
        }

        GameWorld__charsUpdatePaused_orig = reinterpret_cast<void(*)(GameWorld*)>(
            KenshiLib::GetRealAddress(&GameWorld::charsUpdatePaused));
        if (!GameWorld__charsUpdatePaused_orig)
            ErrorLog(std::string(LOG) + ": failed to resolve GameWorld::charsUpdatePaused");
    }

    void InstallDeferredHooks()
    {
        if (g_deferredHooksInstalled || !IsInPlayableSession())
            return;

        InstallHooks();
        g_deferredHooksInstalled = true;
        g_framesSinceSessionReady = 0;
        DebugLog(std::string(LOG) + ": hooks installed (grace period started)");
    }

    void (*GameWorld__mainLoop_GPUSensitiveStuff_orig)(GameWorld*, float) = NULL;
    void GameWorld__mainLoop_GPUSensitiveStuff_hook(GameWorld* thisptr, float time)
    {
        (void)time;

        if (IsInPlayableSession())
            InstallDeferredHooks();

        if (g_deferredHooksInstalled && IsInPlayableSession())
            ++g_framesSinceSessionReady;

        if (g_framesSinceLoadingMessageShown < 99999)
            ++g_framesSinceLoadingMessageShown;

        if (IsInPlayableSession())
        {
            if (g_pause.active)
                ApplyGameSpeedPause();

            UpdateTravellingLoadPause();
        }

        GameWorld__mainLoop_GPUSensitiveStuff_orig(thisptr, time);
    }
}

__declspec(dllexport) void startPlugin()
{
    LoadConfig();

    DebugLog(std::string(LOG) + ": starting plugin");

    if (KenshiLib::SUCCESS != KenshiLib::AddHook(
            KenshiLib::GetRealAddress(&GameWorld::_NV_mainLoop_GPUSensitiveStuff),
            &GameWorld__mainLoop_GPUSensitiveStuff_hook,
            &GameWorld__mainLoop_GPUSensitiveStuff_orig))
    {
        ErrorLog(std::string(LOG) + ": failed to hook GameWorld main loop");
    }
    else
    {
        DebugLog(std::string(LOG) + ": core hook OK");
    }
}
