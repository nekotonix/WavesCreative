// config.h
#ifndef CONFIG_H
#define CONFIG_H

#include <string>
#include <array>
#include <fstream>
#include "../../include/json.hpp"
#include "base64.h"

#include <filesystem>
namespace fs = std::filesystem;

using json = nlohmann::json;

struct Config {
    std::string hostAddress;

    //std::string cinematicPath;
    //std::string movementPath;
    //std::string carCameraPath;
    bool luaModEnable;
    std::string workPath;
    //std::string luaModPath;
    //std::string envPresetsPath;
    //std::string envAvailablePath;
    //std::string decalsPath;
    //std::string decalsCachePath;

    bool ignoreUpdate;
    bool useWebSigns;
    bool disableModsPull;
    std::array<char, 64> publicRakKey;
    std::array<char, 32> privateRakKey;
    std::array<char, 32> protoKey;
};

class ConfigManager {
public:
    static std::string GetDllDirectoryZ() {
        static std::string dllDir;
        if (dllDir.empty()) {
            HMODULE hModule = NULL;
            
            // Получаем хэндл текущего модуля (DLL)
            if (GetModuleHandleEx(
                GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | 
                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                (LPCTSTR)GetDllDirectoryZ, // Любая функция из DLL
                &hModule)) {
                
                char path[MAX_PATH];
                GetModuleFileNameA(hModule, path, MAX_PATH);
                fs::path fsPath(path);
                dllDir = fsPath.parent_path().string();
            }
        }
        return dllDir;
    }


    static Config loadOrCreate(const std::string& filename = "cfg.json") {
        fs::path configPath = fs::path(GetDllDirectoryZ()) / filename;
        std::ifstream file(configPath.string());
        if (!file.good()) {
            return createDefaultConfig(filename);
        }

        try {
            json j;
            file >> j;

            Config cfg = getDefaultConfig();
            if (j.contains("hostAddress") && j["hostAddress"].is_string()) {
                cfg.hostAddress = j["hostAddress"];
            }
            if (j.contains("luaModEnable") && j["luaModEnable"].is_boolean()) {
                cfg.luaModEnable = j["luaModEnable"];
            }
            if (j.contains("workPath") && j["workPath"].is_string()) {
                cfg.workPath = j["workPath"];
            }

            //b64
            if (j.contains("publicRakKey") && j["publicRakKey"].is_string()) {
                auto rakStr = base64::from_base64(j["publicRakKey"].get<std::string>());
                if (rakStr.size() == cfg.publicRakKey.size()) {
                    std::copy(rakStr.begin(), rakStr.end(), cfg.publicRakKey.begin());
                }
            }
            if (j.contains("privateRakKey") && j["privateRakKey"].is_string()) {
                auto rakStr = base64::from_base64(j["privateRakKey"].get<std::string>());
                if (rakStr.size() == cfg.privateRakKey.size()) {
                    std::copy(rakStr.begin(), rakStr.end(), cfg.privateRakKey.begin());
                }
            }

            //b64
            if (j.contains("protoKey") && j["protoKey"].is_string()) {
                auto protoStr = base64::from_base64(j["protoKey"].get<std::string>());
                if (protoStr.size() == cfg.protoKey.size()) {
                    std::copy(protoStr.begin(), protoStr.end(), cfg.protoKey.begin());
                }
            }

            //скрытое
            if (j.contains("ignoreUpdate") && j["ignoreUpdate"].is_boolean()) {
                cfg.ignoreUpdate = j["ignoreUpdate"];
            }
            if (j.contains("useWebSigns") && j["useWebSigns"].is_boolean()) {
                cfg.useWebSigns = j["useWebSigns"];
            }
            if (j.contains("disableModsPull") && j["disableModsPull"].is_boolean()) { // <-- Добавлено сюда
                cfg.disableModsPull = j["disableModsPull"];
            }
            //always must end with /
            if (!cfg.workPath.ends_with("/")) {
                cfg.workPath.append("/");
            }
            return cfg;
        }
        catch (const std::exception& e) {
            return createDefaultConfig(filename);
        }
    }

    static void saveConfig(const Config& cfg, const std::string& filename = "cfg.json") {
        fs::path configPath = fs::path(GetDllDirectoryZ()) / filename;
        json j;
        j["hostAddress"] = cfg.hostAddress;
        j["publicRakKey"] = base64::to_base64(std::string_view(cfg.publicRakKey.data(), cfg.publicRakKey.size()));
        j["privateRakKey"] = base64::to_base64(std::string_view(cfg.privateRakKey.data(), cfg.privateRakKey.size()));
        j["protoKey"] = base64::to_base64(std::string_view(cfg.protoKey.data(), cfg.protoKey.size()));
        j["luaModEnable"] = cfg.luaModEnable;
        j["workPath"] = cfg.workPath;
        j["disableModsPull"] = cfg.disableModsPull;

        //скрытое
        if (cfg.ignoreUpdate != false) {
            j["ignoreUpdate"] = cfg.ignoreUpdate;
        }
        if (cfg.useWebSigns != true) {
            j["useWebSigns"] = cfg.useWebSigns;
        }

        std::ofstream file(configPath.string());
        file << j.dump(4);
    }

private:
    static Config getDefaultConfig() {
        Config cfg;
        cfg.hostAddress = "cc.nekotonix.cc";
        cfg.workPath = "C:/mods/";
        //cfg.cinematicPath = "C:/mods/cinematics/";
        //cfg.movementPath = "C:/mods/movrec/";
        //cfg.carCameraPath = "C:/mods/camera-animations.xml";
        //cfg.envPresetsPath = "C:/mods/envpresets.mxml";
        //cfg.envAvailablePath = "C:/mods/envsettings.mxml";
        //cfg.decalsPath = "C:/mods/decals/";
        //cfg.decalsCachePath = "C:/mods/cache/";

        std::string defaultPublicKey = "xN8RhJ26juk/00slJ78X+xdjOTL7glO9GVgFBCJvHPV2CjbZVO0AXXORMhS4MNENkobL+MRlHJe55EQEbujB1Q==";
        std::string defaultPrivateKey = "TqkzF/bdLOA8u9h4gqbNtWN0xeLti+1ESzjDRcQNlT8=";

        auto decodedPublic = base64::from_base64(defaultPublicKey);
        auto decodedPrivate = base64::from_base64(defaultPrivateKey);

        if (decodedPublic.size() == cfg.publicRakKey.size()) {
            std::copy(decodedPublic.begin(), decodedPublic.end(), cfg.publicRakKey.begin());
        }

        if (decodedPrivate.size() == cfg.privateRakKey.size()) {
            std::copy(decodedPrivate.begin(), decodedPrivate.end(), cfg.privateRakKey.begin());
        }

        cfg.protoKey.fill(0);
        cfg.ignoreUpdate = false;
        cfg.useWebSigns = true;
        cfg.luaModEnable = true;
        cfg.disableModsPull = false;
        cfg.workPath = "C:/mods/";
        return cfg;
    }

    static Config createDefaultConfig(const std::string& fullPath) {
        Config cfg = getDefaultConfig();
        saveConfig(cfg, fullPath);
        return cfg;
    }
};

#endif // CONFIG_H