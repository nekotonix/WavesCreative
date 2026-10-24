#pragma once
#include "xocore.h"
#include <string>
#include <thread>
#include <chrono>
#include <fstream>
#include <vector>
#include <utility>
#include <TlHelp32.h>
#include "../util/memory.h"
#include "../util/wavesdiag.h"

#include "../util/console.h"
#include "../netkot/curlik.h"

struct PatternConfig {
    //Setup
    std::string fAddCommandToBuffer = "48 8B C4 48 89 58 08 48 89 68 10 48 89 70 18 57 48 81 EC 70 01";
    std::string fExecuteCommandBuffer = "48 8B C4 53 48 81 EC 40 04 00 00 8B";
    std::string fGetClientLogs = "48 8B 0D ?? ?? ?? ?? 49 8B C0 48 85";
    std::string fGetLink = "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 30 0F B6 FA";

    //InitializeVariables
    std::string vGlobalLuaStateZ = "48 8B 15 ? ? ? ? 89 42";
    std::string vTempProtoKey = "48 8D 15 ? ? ? ? 48 83 E9 ? 41 B8";
    std::string vTempRakNetKeyPublic = "48 8D 15 ? ? ? ? 66 89 44 24 ? 45 33 C9";
    std::string vTempRakNetKeyPrivate = "4C 8D 05 ? ? ? ? 0F B7 42 ? 48 8B D9";

    std::string vPatchLanLocator = "74 ? 83 F8 ? 74 ? 83 C0 ? 83 F8 ? 77 ? 44 39 BE"; //меняем поведение исходника
    //this!
    std::string vPatchLanMultiplayer = "74 ? 83 C0 ? 83 F8 ? 77 ? 4C 8D 0D";

    std::string vNetworkSystem = "48 8D 05 ? ? ? ? ? ? ? 48 8D 05 ? ? ? ? 4C 89 61";

    //std::string fServerKick = "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 30 80 3D";
    std::string fRandomBotName = "48 89 6C 24 20 56 41 56 41 57 48 83 EC 20 4C 8D 35";
    //std::string fAddPlayer;

    std::string vBotClassOffset = "48 8D 05 ? ? ? ? 33 DB BD";
    std::string fSpawnBot = "85 D2 0F 84 3F 04";

    std::string flua_pushlstring = "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 4C 8B 49 20";
    std::string fLuaLoad = "4C 8B DC 49 89 5B ? 49 89 73 ? 57 48 81 EC ? ? ? ? 48 8B D9 49 89 4B";
    std::string fLuaPcall = "48 89 5C 24 ? 48 89 74 24 ? 57 48 83 EC ? 48 8B 41 ? 48 8D 3D ? ? ? ? 48 8B D9 48 3B 41 ? 73";

    std::string vui_inspector = "80 3D ? ? ? ? ? 74 ? 45 33 C0 C6 44 24";
    std::string vcam_carDebugSettings = "0F B6 05 ? ? ? ? 48 8B F1";
    std::string vcinematic_editor = "40 38 35 ? ? ? ? 74 ? 48 39 35 ? ? ? ? 74 ? 48 8B 94 24";
    std::string vcar_physics_imgui = "80 3D ? ? ? ? ? 0F 84 ? ? ? ? 80 3D ? ? ? ? ? 48 89 9C 24 ? ? ? ? 75";

    std::string fGetFileData = "44 88 4C 24 ? 48 89 54 24 ? 55 53 56 57 48 8D AC 24 ? ? ? ? 48 81 EC ? ? ? ? 0F 28 09";
    std::string fGetFileList = "48 89 5C 24 ? 48 89 74 24 ? 48 89 7C 24 ? 44 89 44 24 ? 55 48 8D AC 24";
    
    std::string fMemoryDeallocate = "48 89 5C 24 ? 48 89 6C 24 ? 48 89 74 24 ? 57 48 83 EC ? 48 8B D9 48 85 C9";  //LARGEPENIS //P
    std::string fMemoryDeallocateFallback = "48 83 EC ? 48 85 C9 74 ? 48 83 E1";  //LARGEPENIS //P
    
    std::string fReadFile = "40 53 56 57 48 83 EC 50 83 B9 ? ? ? ? 00 48 8B DA 48 8B F1"; //LARGEPENIS //P

    std::string fReadLua = "48 89 4C 24 ? 55 53 41 54 41 55 41 57 48 8D AC 24 ? ? ? ? 48 81 EC ? ? ? ? 0F 28 0A 0F 57 C0"; //LARGEPENIS //P

    std::string fLuaAddCFunction = "48 89 5C 24 ? 48 89 74 24 ? 57 48 83 EC ? ? ? ? ? 48 8B FA 48 8B F1 75"; //LARGEPENIS //P
    std::string fluaL_checklstring = "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 49 8B F0 8B EA";

    std::string vSpeedLimit = "F3 0F 10 05 ? ? ? ? 89 85";


    //окно вставки чертежей бер т максимум 16к символов. Увеличиваем лимит до 256к.

    //replace B8 ? ? ? ? with B8 20 00 02 00
    std::string mPatchPasteDesignLength_p1 = "B8 ? ? ? ? E8 ? ? ? ? 48 2B E0 48 8B F9 33 D2 48 8D 4C 24 ? 41 B8 ? ? ? ? E8 ? ? ? ? 48 8D 0D ? ? ? ? FF 15 ? ? ? ? B9 ? ? ? ? C6 44 24 ? ? FF 15 ? ? ? ? 85 C0 0F 84 ? ? ? ? FF 15 ? ? ? ? 48 8B C8 FF 15 ? ? ? ? 85 C0 74 ? B9 ? ? ? ? 48 89 9C 24 ? ? ? ? FF 15 ? ? ? ? 48 8B D8 48 85 C0 74 ? 48 8B C8 FF 15 ? ? ? ? 48 85 C0 74 ? 4C 8B C0 48 8D 4C 24 ? BA ? ? ? ? E8 ? ? ? ? 48 8B CB FF 15 ? ? ? ? EB ? 4C 8D 0D ? ? ? ? 33 D2 41 B8 ? ? ? ? 48 8D 0D ? ? ? ? E8 ? ? ? ? FF 15 ? ? ? ? 48 8B 9C 24 ? ? ? ? 48 8D 0D ? ? ? ? FF 15 ? ? ? ? 48 8D 8F";
    //replace 41 B8 ? ? ? ? with 41 B8 FF FF 01 00
    std::string mPatchPasteDesignLength_p2 = "41 B8 ? ? ? ? E8 ? ? ? ? 48 8D 0D ? ? ? ? FF 15 ? ? ? ? B9 ? ? ? ? C6 44 24 ? ? FF 15 ? ? ? ? 85 C0 0F 84 ? ? ? ? FF 15 ? ? ? ? 48 8B C8 FF 15 ? ? ? ? 85 C0 74 ? B9 ? ? ? ? 48 89 9C 24 ? ? ? ? FF 15 ? ? ? ? 48 8B D8 48 85 C0 74 ? 48 8B C8 FF 15 ? ? ? ? 48 85 C0 74 ? 4C 8B C0 48 8D 4C 24 ? BA ? ? ? ? E8 ? ? ? ? 48 8B CB FF 15 ? ? ? ? EB ? 4C 8D 0D ? ? ? ? 33 D2 41 B8 ? ? ? ? 48 8D 0D ? ? ? ? E8 ? ? ? ? FF 15 ? ? ? ? 48 8B 9C 24 ? ? ? ? 48 8D 0D ? ? ? ? FF 15 ? ? ? ? 48 8D 8F";
    //replace BA ? ? ? ? with BA 00 00 02 00
    std::string mPatchPasteDesignLength_p3 = "BA ? ? ? ? E8 ? ? ? ? 48 8B CB FF 15 ? ? ? ? EB ? 4C 8D 0D ? ? ? ? 33 D2 41 B8 ? ? ? ? 48 8D 0D ? ? ? ? E8 ? ? ? ? FF 15 ? ? ? ? 48 8B 9C 24 ? ? ? ? 48 8D 0D ? ? ? ? FF 15 ? ? ? ? 48 8D 8F";
    //replace 48 81 C4 20 40 00 00 with 48 81 C4 20 00 02 00
    std::string mPatchPasteDesignLength_p4 = "48 81 C4 20 40 00 00";



    //std::string fExecuteLua = "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 54 41 56 41 57 48 83 EC 20 4C 8B 71";
    //std::string execLuaHelperFn = "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 54 41 56 41 57 48 83 EC 20 48 8B 3A";
    //std::string cleanLuaHelperFn = "48 83 3A 00 74 15 8B";
    //std::string fEasyLuaExecute = "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 54 41 56 41 57 48 81 EC 90 00 00 00 4C 8B 3D";
    std::string fGpuFeatureLevel = "4C 8B DC 57 48 83 EC 50"; //D3D_FEATURE_LEVEL


    //unlimit
    std::string fShowError = "48 89 4C 24 ? 55 53 41 56 48 8D AC 24 ? ? ? ? 48 81 EC ? ? ? ? 4C 8B F1"; 
    std::string fTurnBackPart = "48 89 6C 24 18 48 89 74 24 20 41 56 48 83 EC 40 48 8B 01";

    //ЕНТИТИ
    std::string vStringTableArray = "48 8B 05 ? ? ? ? 4C 8B D1 44 8B C2 8B D2 48 C1 EA 10 81 E2 FF 0F 00 00 45 0F B7 C8 48 8B 14 D0 8B 41 ? 48 8B 49";
    std::string vEntitiesTable = "4C 8B 0D ? ? ? ? 25";
    std::string vSomeEntitiesMask = "48 8B 35 ? ? ? ? 73";
    std::string fSetPos = "48 89 5C 24 ? 48 89 7C 24 ? 55 48 8D 6C 24 ? 48 81 EC ? ? ? ? 4C 8D 89";
    std::string fGetClassByName = "48 83 EC ? 48 85 C9 74 ? 48 C7 C0";
    std::string vIegCam = "48 3B 3D ? ? ? ? 0F 85";
    std::string vFovCvar = "66 44 0F 6E 15 ? ? ? ? 45 0F 5B D2 F3 44 0F 59 15";
    std::string fSpawnEntity = "40 53 56 57 48 81 EC ? ? ? ? 81 79";
    std::string fHashDefName = "48 89 6C 24 ? 48 89 74 24 ? 57 48 83 EC ? 49 8B F0 48 8B EA 48 8B F9 4D 85 C0";
    std::string fSearchDefByHash = "48 8B 05 ? ? ? ? 4C 8B D1 44 8B C2 8B D2 48 C1 EA 10 81 E2 FF 0F 00 00 45 0F B7 C8 48 8B 14 D0 8B 41 ? 48 8B 49";
    std::string vSomeQwordForSearch = "48 8B 35 ? ? ? ? 89 7D";
    // БЫЛО "48 8B 35 ? ? ? ? 73" — БАЙТ-В-БАЙТ совпадало с vQwordForTraceLine ниже,
    // поэтому PatternScan возвращал ПЕРВОЕ совпадение (глобал трейслайна) → нативный
    // спавн читал чужую структуру → "first[3] unreadable/null" и краш. Новая сигнатура —
    // уникальный геттер мирового контекста ctx (проверен в IDA: fSpawnEntity получает
    // container = *(ctx+0x28)): mov rax,[ctx]; mov rcx,[rax+10h]; inc qword[rcx+4C90h]; ret.
    // OpToAddr(...,3,7) даёт адрес глобала ctx.
    std::string vQwordForSpawn = "48 8B 05 ? ? ? ? 48 8B 48 10 48 FF 81 ? ? ? ? C3";
    // Глобал word_142BF2470 (id базового класса Entity), передаётся как a3 в
    // fSpawnEntity. Сигнатура — уникальный сайт `lea r8, word_142BF2470` внутри
    // ReadEntityFromXml: mov [rsp+40],0 ; lea r8,word_142BF2470 ; mov [rsp+38],rax.
    // OpToAddr(...,11,15) даёт адрес глобала (lea начинается на смещении 8).
    std::string vEntityBaseClassId = "C7 44 24 40 00 00 00 00 4C 8D 05 ? ? ? ? 48 89 44 24 38";
    std::string fDespawnEntity = "48 8B C4 57 48 81 EC ? ? ? ? 48 89 58 ? 44 0F B6 CA";

    std::string fTraceLine = "48 89 4C 24 ? 53 41 54 41 55 41 57 48 83 EC ? 8B 84 24";
    std::string vQwordForTraceLine = "48 8B 35 ? ? ? ? 73";


    //testing
    std::string fReadScene = "4C 89 44 24 ? 48 89 4C 24 ? 55 53 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 ? ? ? ? 48 81 EC ? ? ? ? 48 8D B9";
    std::string fGAMELOOP = "48 89 5C 24 ? 57 48 83 EC ? 0F 29 7C 24 ? 48 89 B4 24";
    std::string fReaderCtor = "4C 8B C9 48 C7 41";
    std::string fReaderDtor = "48 89 5C 24 ? 57 48 83 EC ? 48 8B D9 E8 ? ? ? ? 33 FF 89 BB";
    //replay
    std::string vPatchReplay = "0F 85 ? ? ? ? F2 0F 10 8B ? ? ? ? C7 83";
    std::string fStartReplayRecord = "48 89 5C 24 ? 48 89 74 24 ? 4C 89 74 24 ? 55 48 8D AC 24 ? ? ? ? 48 81 EC ? ? ? ? 48 8B 05 ? ? ? ? 48 8B D9";
    std::string fIsHangar = "40 53 48 83 EC ? 48 8D 99 ? ? ? ? C7 44 24";
    //std::string fLoadLevelX = "48 8B C4 48 89 50 ? 55 53 48 8D A8 ? ? ? ? 48 81 EC ? ? ? ? 83 BA";
    //std::string fGetLocalize = "40 53 48 83 EC ? 8B 1D ? ? ? ? 48 8D 05 ? ? ? ? 0F 29 74 24 ? 48 8D 54 24 ? ? ? ? 48 69 CB ? ? ? ? 66 0F 7F 74 24 ? 48 03 C8 E8 ? ? ? ? 48 85 C0 74 ? FF 40 ? 48 8B 40 ? 48 85 C0";
    std::string fGetLocalizeNames = "48 89 5C 24 ? 55 48 83 EC ? ? ? ? 48 8B E9 0F 28 C8";
    std::string vIsReplayPlaying = "48 8B 05 ? ? ? ? 80 7B";
    std::string fReadAsset = "48 89 5C 24 ? 48 89 74 24 ? 48 89 7C 24 ? 55 41 54 41 55 41 56 41 57 48 8D AC 24 ? ? ? ? 48 81 EC ? ? ? ? 45 8B E9 45 8B E0 4C 8B FA";
    std::string vMagicXmm = "4C 8B 05 ? ? ? ? 8B 8F";
    std::string vCarEditor = "48 8B 05 ? ? ? ? 80 B0";
    std::string vCarEditorMaxEntities = "00 3B 0D ? ? ? ? 73 ? 44 8B C1 8B D1 41 81 E0 FF 07 00 00 48 8B 0D"; //dword
    std::string vCarEditorEntityChunks = "4C 8B 0D ? ? ? ? 25"; //qword
    std::string fPlaceCarPart = "40 53 57 48 83 EC ? C7 44 24 ? ? ? ? ? 0F B6 DA";
    std::string fTakeCarPart = "48 89 74 24 ? 57 48 81 EC ? ? ? ? ? ? 48 8B F9 83 F8";
};
//по умолчанию
PatternConfig g_PatternConfig;

void xocore::NetScrap(std::string ApiSignUrl, std::string GameVersion) {
    // Получаем конфигурацию паттернов с сервера
    std::string postData = "gv=" + GameVersion;
    //MessageBoxA(NULL, postData.c_str(), "Waves::ERROR", MB_OK);
    std::string response = curlik::postRequest(ApiSignUrl, postData);
    //MessageBoxA(NULL, response.c_str(), "Waves::ERROR", MB_OK);
    if (!response.empty()) {
        auto json = nlohmann::json::parse(response, nullptr, false);

        if (!json.is_discarded() && json.is_object()) {
            // Загружаем паттерны для Setup
            if (json.contains("fAddCommandToBuffer") && json["fAddCommandToBuffer"].is_string()) {
                g_PatternConfig.fAddCommandToBuffer = json["fAddCommandToBuffer"];
            }

            if (json.contains("fExecuteCommandBuffer") && json["fExecuteCommandBuffer"].is_string()) {
                g_PatternConfig.fExecuteCommandBuffer = json["fExecuteCommandBuffer"];
            }

            if (json.contains("fGetClientLogs") && json["fGetClientLogs"].is_string()) {
                g_PatternConfig.fGetClientLogs = json["fGetClientLogs"];
            }

            if (json.contains("fGetLink") && json["fGetLink"].is_string()) {
                g_PatternConfig.fGetLink = json["fGetLink"];
            }

            // Загружаем паттерны для InitializeVariables
            if (json.contains("vGlobalLuaStateZ") && json["vGlobalLuaStateZ"].is_string()) {
                g_PatternConfig.vGlobalLuaStateZ = json["vGlobalLuaStateZ"];
            }

            if (json.contains("vTempProtoKey") && json["vTempProtoKey"].is_string()) {
                g_PatternConfig.vTempProtoKey = json["vTempProtoKey"];
            }

            if (json.contains("vTempRakNetKeyPublic") && json["vTempRakNetKeyPublic"].is_string()) {
                g_PatternConfig.vTempRakNetKeyPublic = json["vTempRakNetKeyPublic"];
            }

            if (json.contains("vTempRakNetKeyPrivate") && json["vTempRakNetKeyPrivate"].is_string()) {
                g_PatternConfig.vTempRakNetKeyPrivate = json["vTempRakNetKeyPrivate"];
            }

            if (json.contains("vPatchLanLocator") && json["vPatchLanLocator"].is_string()) {
                g_PatternConfig.vPatchLanLocator = json["vPatchLanLocator"];
            }

            if (json.contains("vPatchLanMultiplayer") && json["vPatchLanMultiplayer"].is_string()) {
                g_PatternConfig.vPatchLanMultiplayer = json["vPatchLanMultiplayer"];
            }


            if (json.contains("vEntitiesTable") && json["vEntitiesTable"].is_string()) {
                g_PatternConfig.vEntitiesTable = json["vEntitiesTable"];
            }
            if (json.contains("vSomeEntitiesMask") && json["vSomeEntitiesMask"].is_string()) {
                g_PatternConfig.vSomeEntitiesMask = json["vSomeEntitiesMask"];
            }
            if (json.contains("vStringTableArray") && json["vStringTableArray"].is_string()) {
                g_PatternConfig.vStringTableArray = json["vStringTableArray"];
            }
            if (json.contains("vIegCam") && json["vIegCam"].is_string()) {
                g_PatternConfig.vIegCam = json["vIegCam"];
            }
            if (json.contains("vFovCvar") && json["vFovCvar"].is_string()) {
                g_PatternConfig.vFovCvar = json["vFovCvar"];
            }
            if (json.contains("vNetworkSystem") && json["vNetworkSystem"].is_string()) {
                g_PatternConfig.vNetworkSystem = json["vNetworkSystem"];
            }

            //if (json.contains("fServerKick") && json["fServerKick"].is_string()) {
            //    g_PatternConfig.fServerKick = json["fServerKick"];
            //}

            if (json.contains("fRandomBotName") && json["fRandomBotName"].is_string()) {
                g_PatternConfig.fRandomBotName = json["fRandomBotName"];
            }

            if (json.contains("vBotClassOffset") && json["vBotClassOffset"].is_string()) {
                g_PatternConfig.vBotClassOffset = json["vBotClassOffset"];
            }

            if (json.contains("fSpawnBot") && json["fSpawnBot"].is_string()) {
                g_PatternConfig.fSpawnBot = json["fSpawnBot"];
            }

            if (json.contains("flua_pushlstring") && json["flua_pushlstring"].is_string()) {
                g_PatternConfig.flua_pushlstring = json["flua_pushlstring"];
            }

            if (json.contains("vui_inspector") && json["vui_inspector"].is_string()) {
                g_PatternConfig.vui_inspector = json["vui_inspector"];
            }

            if (json.contains("vcam_carDebugSettings") && json["vcam_carDebugSettings"].is_string()) {
                g_PatternConfig.vcam_carDebugSettings = json["vcam_carDebugSettings"];
            }

            if (json.contains("vcinematic_editor") && json["vcinematic_editor"].is_string()) {
                g_PatternConfig.vcinematic_editor = json["vcinematic_editor"];
            }

            if (json.contains("vcar_physics_imgui") && json["vcar_physics_imgui"].is_string()) {
                g_PatternConfig.vcar_physics_imgui = json["vcar_physics_imgui"];
            }

            if (json.contains("fGetFileData") && json["fGetFileData"].is_string()) {
                g_PatternConfig.fGetFileData = json["fGetFileData"];
            }

            if (json.contains("fGetFileList") && json["fGetFileList"].is_string()) {
                g_PatternConfig.fGetFileList = json["fGetFileList"];
            }

            if (json.contains("fMemoryDeallocate") && json["fMemoryDeallocate"].is_string()) {
                g_PatternConfig.fMemoryDeallocate = json["fMemoryDeallocate"];
            }

            if (json.contains("fMemoryDeallocateFallback") && json["fMemoryDeallocateFallback"].is_string()) {
                g_PatternConfig.fMemoryDeallocateFallback = json["fMemoryDeallocateFallback"];
            }

            if (json.contains("fReadFile") && json["fReadFile"].is_string()) {
                g_PatternConfig.fReadFile = json["fReadFile"];
            }

            if (json.contains("fReadLua") && json["fReadLua"].is_string()) {
                g_PatternConfig.fReadLua = json["fReadLua"];
            }

            if (json.contains("fLuaAddCFunction") && json["fLuaAddCFunction"].is_string()) {
                g_PatternConfig.fLuaAddCFunction = json["fLuaAddCFunction"];
            }
            if (json.contains("fluaL_checklstring") && json["fluaL_checklstring"].is_string()) {
                g_PatternConfig.fluaL_checklstring = json["fluaL_checklstring"];
            }
            if (json.contains("vSpeedLimit") && json["vSpeedLimit"].is_string()) {
                g_PatternConfig.vSpeedLimit = json["vSpeedLimit"];
            }

            if (json.contains("mPatchPasteDesignLength_p1") && json["mPatchPasteDesignLength_p1"].is_string()) {
                g_PatternConfig.mPatchPasteDesignLength_p1 = json["mPatchPasteDesignLength_p1"];
            }
            if (json.contains("mPatchPasteDesignLength_p2") && json["mPatchPasteDesignLength_p2"].is_string()) {
                g_PatternConfig.mPatchPasteDesignLength_p2 = json["mPatchPasteDesignLength_p2"];
            }
            if (json.contains("mPatchPasteDesignLength_p3") && json["mPatchPasteDesignLength_p3"].is_string()) {
                g_PatternConfig.mPatchPasteDesignLength_p3 = json["mPatchPasteDesignLength_p3"];
            }
            if (json.contains("mPatchPasteDesignLength_p4") && json["mPatchPasteDesignLength_p4"].is_string()) {
                g_PatternConfig.mPatchPasteDesignLength_p4 = json["mPatchPasteDesignLength_p4"];
            }
            if (json.contains("fGpuFeatureLevel") && json["fGpuFeatureLevel"].is_string()) {
                g_PatternConfig.fGpuFeatureLevel = json["fGpuFeatureLevel"];
            }

            if (json.contains("fSetPos") && json["fSetPos"].is_string()) {
                g_PatternConfig.fSetPos = json["fSetPos"];
            }
            if (json.contains("fGetClassByName") && json["fGetClassByName"].is_string()) {
                g_PatternConfig.fGetClassByName = json["fGetClassByName"];
            }
            if (json.contains("fSpawnEntity") && json["fSpawnEntity"].is_string()) {
                g_PatternConfig.fSpawnEntity = json["fSpawnEntity"];
            }
            if (json.contains("fHashDefName") && json["fHashDefName"].is_string()) {
                g_PatternConfig.fHashDefName = json["fHashDefName"];
            }
            if (json.contains("fSearchDefByHash") && json["fSearchDefByHash"].is_string()) {
                g_PatternConfig.fSearchDefByHash = json["fSearchDefByHash"];
            }
            if (json.contains("vSomeQwordForSearch") && json["vSomeQwordForSearch"].is_string()) {
                g_PatternConfig.vSomeQwordForSearch = json["vSomeQwordForSearch"];
            }
            // vQwordForSpawn НАМЕРЕННО НЕ импортируется с сервера: используем только
            // захардкоженную (исправленную) сигнатуру геттера мирового контекста.
            // Старое серверное значение совпадало с vQwordForTraceLine и ломало
            // нативный спавн — отвязались от него.
            if (json.contains("fDespawnEntity") && json["fDespawnEntity"].is_string()) {
                g_PatternConfig.fDespawnEntity = json["fDespawnEntity"];
            }
            if (json.contains("fTraceLine") && json["fTraceLine"].is_string()) {
                g_PatternConfig.fTraceLine = json["fTraceLine"];
            }
            if (json.contains("vQwordForTraceLine") && json["vQwordForTraceLine"].is_string()) {
                g_PatternConfig.vQwordForTraceLine = json["vQwordForTraceLine"];
            }
            if (json.contains("fGAMELOOP") && json["fGAMELOOP"].is_string()) {
                g_PatternConfig.fGAMELOOP = json["fGAMELOOP"];
            }
            if (json.contains("fReadScene") && json["fReadScene"].is_string()) {
                g_PatternConfig.fReadScene = json["fReadScene"];
            }
            if (json.contains("fLuaLoad") && json["fLuaLoad"].is_string()) {
                g_PatternConfig.fLuaLoad = json["fLuaLoad"];
            }
            if (json.contains("fLuaPcall") && json["fLuaPcall"].is_string()) {
                g_PatternConfig.fLuaPcall = json["fLuaPcall"];
            }
            if (json.contains("fReaderCtor") && json["fReaderCtor"].is_string()) {
                g_PatternConfig.fReaderCtor = json["fReaderCtor"];
            }
            if (json.contains("fReaderDtor") && json["fReaderDtor"].is_string()) {
                g_PatternConfig.fReaderDtor = json["fReaderDtor"];
            }
            if (json.contains("vPatchReplay") && json["vPatchReplay"].is_string()) {
                g_PatternConfig.vPatchReplay = json["vPatchReplay"];
            }
            if (json.contains("fStartReplayRecord") && json["fStartReplayRecord"].is_string()) {
                g_PatternConfig.fStartReplayRecord = json["fStartReplayRecord"];
            }
            if (json.contains("fIsHangar") && json["fIsHangar"].is_string()) {
                g_PatternConfig.fIsHangar = json["fIsHangar"];
            }
            //if (json.contains("fGetLocalize") && json["fGetLocalize"].is_string()) {
            //    g_PatternConfig.fGetLocalize = json["fGetLocalize"];
            //}
            if (json.contains("fGetLocalizeNames") && json["fGetLocalizeNames"].is_string()) {
                g_PatternConfig.fGetLocalizeNames = json["fGetLocalizeNames"];
            }
            if (json.contains("vIsReplayPlaying") && json["vIsReplayPlaying"].is_string()) {
                g_PatternConfig.vIsReplayPlaying = json["vIsReplayPlaying"];
            }
            if (json.contains("fReadAsset") && json["fReadAsset"].is_string()) {
                g_PatternConfig.fReadAsset = json["fReadAsset"];
            }
            if (json.contains("vMagicXmm") && json["vMagicXmm"].is_string()) {
                g_PatternConfig.vMagicXmm = json["vMagicXmm"];
            }
            if (json.contains("vCarEditor") && json["vCarEditor"].is_string()) {
                g_PatternConfig.vCarEditor = json["vCarEditor"];
            }
            if (json.contains("vCarEditorMaxEntities") && json["vCarEditorMaxEntities"].is_string()) {
                g_PatternConfig.vCarEditorMaxEntities = json["vCarEditorMaxEntities"];
            }
            if (json.contains("vCarEditorEntityChunks") && json["vCarEditorEntityChunks"].is_string()) {
                g_PatternConfig.vCarEditorEntityChunks = json["vCarEditorEntityChunks"];
            }
            if (json.contains("fPlaceCarPart") && json["fPlaceCarPart"].is_string()) {
                g_PatternConfig.fPlaceCarPart = json["fPlaceCarPart"];
            }
            if (json.contains("fTakeCarPart") && json["fTakeCarPart"].is_string()) {
                g_PatternConfig.fTakeCarPart = json["fTakeCarPart"];
            }
            /*if (json.contains("fLoadLevelX") && json["fLoadLevelX"].is_string()) {
                g_PatternConfig.fLoadLevelX = json["fLoadLevelX"];
            }*/

            /*if (json.contains("fExecuteLua") && json["fExecuteLua"].is_string()) {
                g_PatternConfig.fExecuteLua = json["fExecuteLua"];
            }

            if (json.contains("execLuaHelperFn") && json["execLuaHelperFn"].is_string()) {
                g_PatternConfig.execLuaHelperFn = json["execLuaHelperFn"];
            }

            if (json.contains("cleanLuaHelperFn") && json["cleanLuaHelperFn"].is_string()) {
                g_PatternConfig.cleanLuaHelperFn = json["cleanLuaHelperFn"];
            }

            if (json.contains("fEasyLuaExecute") && json["fEasyLuaExecute"].is_string()) {
                g_PatternConfig.fEasyLuaExecute = json["fEasyLuaExecute"];
            }*/

            //if (json.contains("fAddPlayer") && json["fAddPlayer"].is_string()) {
            //    g_PatternConfig.fAddPlayer = json["fAddPlayer"];
            //}
        }
    }

    // сигнатуры с сервера получены (или их нет - используем дефолтные)
    xocore::signaturesFetched.store(true);
}

// ---------------------------------------------------------------------------
//  Диагностика сигнатур (self-test)
// ---------------------------------------------------------------------------
namespace {
    // Реестр всех сигнатур: имя -> ссылка на строку паттерна в g_PatternConfig.
    // ВАЖНО: при добавлении новой сигнатуры в PatternConfig - допиши строку
    // P(имя) сюда, иначе self-test её не проверит. Сами байты паттерна тут не
    // дублируются (берём по адресу поля), так что испортить паттерн нельзя.
    std::vector<std::pair<const char*, const std::string*>> AllPatterns()
    {
#define P(field) { #field, &g_PatternConfig.field }
        return {
            P(fAddCommandToBuffer), P(fExecuteCommandBuffer), P(fGetClientLogs), P(fGetLink),
            P(vGlobalLuaStateZ), P(vTempProtoKey), P(vTempRakNetKeyPublic), P(vTempRakNetKeyPrivate),
            P(vPatchLanLocator), P(vPatchLanMultiplayer), P(vNetworkSystem),
            P(fRandomBotName), P(vBotClassOffset), P(fSpawnBot),
            P(flua_pushlstring), P(fLuaLoad), P(fLuaPcall),
            P(vui_inspector), P(vcam_carDebugSettings), P(vcinematic_editor), P(vcar_physics_imgui),
            P(fGetFileData), P(fGetFileList), P(fMemoryDeallocate), P(fMemoryDeallocateFallback),
            P(fReadFile), P(fReadLua), P(fLuaAddCFunction), P(fluaL_checklstring), P(vSpeedLimit),
            P(mPatchPasteDesignLength_p1), P(mPatchPasteDesignLength_p2),
            P(mPatchPasteDesignLength_p3), P(mPatchPasteDesignLength_p4),
            P(fGpuFeatureLevel), P(fShowError), P(fTurnBackPart),
            P(vStringTableArray), P(vEntitiesTable), P(vSomeEntitiesMask), P(fSetPos),
            P(fGetClassByName), P(vIegCam), P(vFovCvar),
            P(fSpawnEntity), P(fHashDefName), P(fSearchDefByHash),
            P(vSomeQwordForSearch), P(vQwordForSpawn), P(vEntityBaseClassId), P(fDespawnEntity),
            P(fTraceLine), P(vQwordForTraceLine), P(fReadScene), P(fGAMELOOP),
            P(fReaderCtor), P(fReaderDtor), P(vPatchReplay), P(fStartReplayRecord), P(fIsHangar),
            P(fGetLocalizeNames), P(vIsReplayPlaying), P(fReadAsset), P(vMagicXmm),
            P(vCarEditor), P(vCarEditorMaxEntities), P(vCarEditorEntityChunks),
            P(fPlaceCarPart), P(fTakeCarPart),
        };
#undef P
    }
}

void xocore::WaitForSignatures(unsigned int timeoutMs) noexcept
{
    unsigned int waited = 0;
    while (!xocore::signaturesFetched.load() && waited < timeoutMs)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        waited += 50;
    }
}

int xocore::RunSignatureDiagnostics() noexcept
{
    auto patterns = AllPatterns();

    struct Row { const char* name; const std::string* pat; std::uint8_t* addr; };
    std::vector<Row> rows;
    rows.reserve(patterns.size());

    std::uintptr_t base = reinterpret_cast<std::uintptr_t>(GetModuleHandleA(nullptr));
    int failed = 0;

    for (auto& kv : patterns)
    {
        std::uint8_t* addr = memory::PatternScanQuiet(kv.second->c_str());
        if (addr == nullptr)
            ++failed;
        rows.push_back(Row{ kv.first, kv.second, addr });
    }

    std::string path = wdiag::GetOutputDir() + "signature_report.txt";
    if (std::ofstream out{ path, std::ios::trunc })
    {
        SYSTEMTIME st; GetLocalTime(&st);
        char stamp[32];
        snprintf(stamp, sizeof(stamp), "%04d-%02d-%02d %02d:%02d:%02d",
            st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

        out << "--- WavesDiag :: signature test ---\n";
        out << "time     : " << stamp << "\n";
        out << "module   : 0x" << std::hex << base << std::dec << "\n";
        out << "total    : " << rows.size() << "\n";
        out << "FAILED   : " << failed << "\n";
        out << "----------------------------------------------------\n\n";

        if (failed > 0)
        {
            out << "### BROKEN (" << failed << ") ###\n";
            out << "Эти паттерны не нашлись - обнови их на сервере sign:\n\n";
            for (auto& r : rows)
            {
                if (r.addr != nullptr) continue;
                out << "  [FAIL] " << r.name << "\n";
                out << "         " << *r.pat << "\n\n";
            }
            out << "----------------------------------------------------\n\n";
        }

        out << "### WORKING: (" << (rows.size() - failed) << ") ###\n\n";
        for (auto& r : rows)
        {
            if (r.addr == nullptr) continue;
            std::uintptr_t a = reinterpret_cast<std::uintptr_t>(r.addr);
            out << "  [ OK ] " << r.name
                << "   @ 0x" << std::hex << a
                << "  (+0x" << (a - base) << ")" << std::dec << "\n";
        }
        out.flush();
    }

    return failed;
}

bool xocore::Setup()
{
    std::uintptr_t hBase = reinterpret_cast<std::uintptr_t>(GetModuleHandleA(nullptr));
    if (!hBase) {
        MessageBoxA(NULL, "No hBase, terminating", "Waves::ERROR", MB_OK);
        return false;
    }

    // Retrieve the path of the parent executable
    char pp[MAX_PATH] = { 0 };
    GetModuleFileNameA((HMODULE)hBase, pp, MAX_PATH);
    g_ParentProcessPath = pp;

    fAddCommandToBuffer = (tAddCommandToBuffer*)memory::PatternScan(g_PatternConfig.fAddCommandToBuffer.c_str());
    fExecuteCommandBuffer = (tExecuteCommandBuffer*)memory::PatternScan(g_PatternConfig.fExecuteCommandBuffer.c_str());

    fReadLua = (tReadLua*)memory::PatternScan(g_PatternConfig.fReadLua.c_str());
    fLuaAddCFunction = (tLuaAddCFunction*)memory::PatternScan(g_PatternConfig.fLuaAddCFunction.c_str());
    auto vGlobalLuaStateZ = reinterpret_cast<lua_State**>(memory::OpToAddr(memory::PatternScan(g_PatternConfig.vGlobalLuaStateZ.c_str()), 3, 7));
    if (vGlobalLuaStateZ != nullptr)
        vGlobalLuaState = *vGlobalLuaStateZ;
    else {
        MessageBoxA(NULL, "Failed patch lua", "Waves::Update", MB_OK);
        return false;
    }
    hooksInitialized = true;

    // Инициализируем функции с паттернами (из JSON или по умолчанию)
    fGetClientLogs = (tGetClientLogs*)memory::PatternScan(g_PatternConfig.fGetClientLogs.c_str());
    fGetLink = (tGetLink*)memory::PatternScan(g_PatternConfig.fGetLink.c_str());
    //fServerKick = (tServerKick*)memory::PatternScan(g_PatternConfig.fServerKick.c_str());
    fRandomBotName = (tRandomBotName*)memory::PatternScan(g_PatternConfig.fRandomBotName.c_str());
    fSpawnBot = (tSpawnBot*)memory::PatternScan(g_PatternConfig.fSpawnBot.c_str());
    fGetFileList = (tGetFileList*)memory::PatternScan(g_PatternConfig.fGetFileList.c_str());
    fGetFileData = (tGetFileData*)memory::PatternScan(g_PatternConfig.fGetFileData.c_str());
    fMemoryDeallocate = (tMemoryDeallocate*)memory::PatternScan(g_PatternConfig.fMemoryDeallocate.c_str());
    fMemoryDeallocateFallback = (tMemoryDeallocateFallback*)memory::PatternScan(g_PatternConfig.fMemoryDeallocateFallback.c_str());
    fReadFile = (tReadFile*)memory::PatternScan(g_PatternConfig.fReadFile.c_str());
    fluaL_checklstring = (tluaL_checklstring*)memory::PatternScan(g_PatternConfig.fluaL_checklstring.c_str());
    fGpuFeatureLevel = (tGpuFeatureLevel*)memory::PatternScan(g_PatternConfig.fGpuFeatureLevel.c_str());
    fShowError = (tShowError*)memory::PatternScan(g_PatternConfig.fShowError.c_str());
    fTurnBackPart = (tTurnBackPart*)memory::PatternScan(g_PatternConfig.fTurnBackPart.c_str());

    fGetClassByName = (tGetClassByName*)memory::PatternScan(g_PatternConfig.fGetClassByName.c_str());
    //энтити
    Entities::fSetPos = (Entities::tSetPos*)memory::PatternScan(g_PatternConfig.fSetPos.c_str());
    Entities::fSpawnEntity = (Entities::tSpawnEntity*)memory::PatternScan(g_PatternConfig.fSpawnEntity.c_str());
    Entities::fHashDefName = (Entities::tHashDefName*)memory::PatternScan(g_PatternConfig.fHashDefName.c_str());
    Entities::fSearchDefByHash = (Entities::tSearchDefByHash*)memory::PatternScan(g_PatternConfig.fSearchDefByHash.c_str());
    Entities::fDespawnEntity = (Entities::tDespawnEntity*)memory::PatternScan(g_PatternConfig.fDespawnEntity.c_str());

    fTraceLine = (tTraceLine*)memory::PatternScan(g_PatternConfig.fTraceLine.c_str());
    fGAMELOOP = (tGAMELOOP*)memory::PatternScan(g_PatternConfig.fGAMELOOP.c_str());
    fReadScene = (tReadScene*)memory::PatternScan(g_PatternConfig.fReadScene.c_str());
    fLuaLoad = (tLuaLoad*)memory::PatternScan(g_PatternConfig.fLuaLoad.c_str());
    fLuaPcall = (tLuaPcall*)memory::PatternScan(g_PatternConfig.fLuaPcall.c_str());
    fReaderCtor = (tReaderCtor*)memory::PatternScan(g_PatternConfig.fReaderCtor.c_str());
    fReaderDtor = (tReaderDtor*)memory::PatternScan(g_PatternConfig.fReaderDtor.c_str());

    fStartReplayRecord = (tStartReplayRecord*)memory::PatternScan(g_PatternConfig.fStartReplayRecord.c_str());
    fIsHangar = (tIsHangar*)memory::PatternScan(g_PatternConfig.fIsHangar.c_str());
    //fGetLocalize = (tGetLocalize*)memory::PatternScan(g_PatternConfig.fGetLocalize.c_str());
    fGetLocalizeNames = (tGetLocalizeNames*)memory::PatternScan(g_PatternConfig.fGetLocalizeNames.c_str());
    fReadAsset = (tReadAsset*)memory::PatternScan(g_PatternConfig.fReadAsset.c_str());
    fPlaceCarPart = (tPlaceCarPart*)memory::PatternScan(g_PatternConfig.fPlaceCarPart.c_str());
    fTakeCarPart = (tTakeCarPart*)memory::PatternScan(g_PatternConfig.fTakeCarPart.c_str());

    //fLoadLevelX = (tLoadLevelX*)memory::PatternScan(g_PatternConfig.fLoadLevelX.c_str());

    /*fExecuteLua = (tExecuteLua*)memory::PatternScan(g_PatternConfig.fExecuteLua.c_str());
    execLuaHelperFn = (void*)memory::PatternScan(g_PatternConfig.execLuaHelperFn.c_str());
    cleanLuaHelperFn = (void*)memory::PatternScan(g_PatternConfig.cleanLuaHelperFn.c_str());
    fEasyLuaExecute = (tEasyLuaExecute*)memory::PatternScan(g_PatternConfig.fEasyLuaExecute.c_str());*/
    //fGetUserGameFolder = (tGetUserGameFolder*)memory::PatternScan(g_PatternConfig.fGetUserGameFolder.c_str());
    //flua_pushlstring = (tlua_pushlstring*)memory::PatternScan(g_PatternConfig.flua_pushlstring.c_str());
    isSetup = true;
    return true;
}

void ModifyJumpInstruction(HANDLE hProcess, uintptr_t targetAddress) {
    // Читаем оригинальные байты
    BYTE originalBytes[2];
    SIZE_T bytesRead;

    if (ReadProcessMemory(hProcess,
        (LPCVOID)targetAddress,
        originalBytes,
        sizeof(originalBytes),
        &bytesRead)) {

        // Проверяем что это инструкция JZ (0x74)
        if (originalBytes[0] == 0x74) {
            BYTE newBytes[2] = { 0x75, originalBytes[1] }; // Меняем на JNZ (0x75)

            // Меняем защиту страницы на запись
            DWORD oldProtect;
            if (VirtualProtectEx(hProcess,
                (LPVOID)targetAddress,
                sizeof(newBytes),
                PAGE_EXECUTE_READWRITE,
                &oldProtect)) {

                // Записываем модифицированные байты
                SIZE_T bytesWritten;
                WriteProcessMemory(hProcess,
                    (LPVOID)targetAddress,
                    newBytes,
                    sizeof(newBytes),
                    &bytesWritten);

                // Восстанавливаем защиту
                VirtualProtectEx(hProcess,
                    (LPVOID)targetAddress,
                    sizeof(newBytes),
                    oldProtect,
                    &oldProtect);

                // Флашим кэш процессора
                FlushInstructionCache(hProcess,
                    (LPCVOID)targetAddress,
                    sizeof(newBytes));
            }
        }
    }
}



bool xocore::InitializeVariables() {
    if (!isSetup)
    {
        MessageBoxA(NULL, "Call xocore::setup first!", "Waves::Update", MB_OK);
        return false;
    }

    // Используем паттерны из конфигурации
    auto vTempProtoKey = (char*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vTempProtoKey.c_str()), 3, 7);
    if (vTempProtoKey != nullptr) {
        vProtoKey = vTempProtoKey;
    }
    else {
        MessageBoxA(NULL, "Failed patch proto", "Waves::Update", MB_OK);
        return false;
    }

    auto vTempRakNetKey = (char*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vTempRakNetKeyPublic.c_str()), 3, 7);
    if (vTempRakNetKey != nullptr) {
        vRakNetKeyPublic = vTempRakNetKey;
    }
    else {
        MessageBoxA(NULL, "Failed patch raknet public", "Waves::Update", MB_OK);
        return false;
    }

    vTempRakNetKey = (char*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vTempRakNetKeyPrivate.c_str()), 3, 7);
    if (vTempRakNetKey != nullptr) {
        vRakNetKeyPrivate = vTempRakNetKey;
    }
    else {
        MessageBoxA(NULL, "Failed patch raknet public", "Waves::Update", MB_OK);
        return false;
    }


    auto vTempNet = (uintptr_t*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vNetworkSystem.c_str()), 3, 7);
    if (vTempNet != nullptr)
        vNetworkFuncTable = vTempNet;
    else {
        MessageBoxA(NULL, "Failed patch ns", "Waves::Update", MB_OK);
        return false;
    }

    auto vTempEnt = (uintptr_t*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vEntitiesTable.c_str()), 3, 7);
    if (vTempEnt != nullptr)
        vEntitiesTable = vTempEnt;
    else {
        MessageBoxA(NULL, "Failed patch ent", "Waves::Update", MB_OK);
        return false;
    }
    auto vTempEntMsk = (uintptr_t*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vSomeEntitiesMask.c_str()), 3, 7);
    if (vTempEntMsk != nullptr)
        vSomeEntitiesMask = vTempEntMsk;
    else {
        MessageBoxA(NULL, "Failed patch ent msk", "Waves::Update", MB_OK);
        return false;
    }
    auto vTempStringTable = (uintptr_t*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vStringTableArray.c_str()), 3, 7);
    if (vTempStringTable != nullptr)
        vStringTableArray = vTempStringTable;
    else {
        MessageBoxA(NULL, "Failed patch str arr", "Waves::Update", MB_OK);
        return false;
    }
    auto vTempCamAddr = (uintptr_t*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vIegCam.c_str()), 3, 7);
    if (vTempCamAddr != nullptr) {
        vIegCam = vTempCamAddr;
    }
    else {
        MessageBoxA(NULL, "Failed patch cam", "Waves::Update", MB_OK);
        return false;
    }
    auto vFovTemp = (float*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vFovCvar.c_str()), 5, 9);
    if (vFovTemp != nullptr) {
        vFovCvar = vFovTemp;
    }
    else {
        MessageBoxA(NULL, "Failed patch fov", "Waves::Update", MB_OK);
        return false;
    }
    auto vTempQwordForSearch = (uintptr_t*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vSomeQwordForSearch.c_str()),3, 7);
    if (vTempQwordForSearch != nullptr) {
        Entities::vSomeQwordForSearch = vTempQwordForSearch;
    }
    else {
        MessageBoxA(NULL, "Failed patch qwr srch", "Waves::Update", MB_OK);
        return false;
    }
    auto vTempQwordForSpawn = (uintptr_t*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vQwordForSpawn.c_str()), 3,7);
    if (vTempQwordForSpawn != nullptr) {
        Entities::vQwordForSpawn = vTempQwordForSpawn;
    }
    else {
        MessageBoxA(NULL, "Failed patch qwr spwn", "Waves::Update", MB_OK);
        return false;
    }
    // a3 для fSpawnEntity: адрес id базового класса Entity. lea начинается на
    // смещении 8 в паттерне, disp32 на 11, конец инструкции на 15.
    // НЕ фатально: если сигнатура не сойдётся в новой версии — SpawnEntity сам
    // откажется спавнить (вернёт null) вместо краша, а self-test подсветит bad-sig.
    auto vTempEntBase = (unsigned __int16*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vEntityBaseClassId.c_str()), 11, 15);
    if (vTempEntBase != nullptr) {
        Entities::vEntityBaseClassId = vTempEntBase;
    }
    else {
        printf("[sig] vEntityBaseClassId NOT resolved - native spawn will be disabled\n");
    }
    auto vTempForTrace = (uintptr_t*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vQwordForTraceLine.c_str()), 3,7);
    if (vTempForTrace != nullptr) {
        vQwordForTraceLine = vTempForTrace;
    }
    else {
        MessageBoxA(NULL, "Failed patch qwr spwn", "Waves::Update", MB_OK);
        return false;
    }

    auto vTempPly = (uintptr_t*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vBotClassOffset.c_str()), 3, 7);
    if (vTempPly != nullptr)
        vBotClassOffset = vTempPly;
    else {
        MessageBoxA(NULL, "Failed patch bots", "Waves::Update", MB_OK);
        return false;
    }
    auto vTempReplayPlaying = (int*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vIsReplayPlaying.c_str()), 3, 7);
    if (vTempReplayPlaying != nullptr)
        vReplayManager = vTempReplayPlaying;
    else {
        MessageBoxA(NULL, "Failed patch isreplay", "Waves::Update", MB_OK);
        return false;
    }
    auto vTempSpeedLimit = (float*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vSpeedLimit.c_str()), 4, 8);
    if (vTempPly != nullptr)
        vSpeedLimit = vTempSpeedLimit;
    else {
        MessageBoxA(NULL, "Failed patch speed", "Waves::Update", MB_OK);
        return false;
    }

    if (xocore::xoerrors > 10)
    {
        MessageBoxA(NULL, "Something failed", "Waves::Update", MB_OK);
        abort();
    }

    auto vTempImgui = (char*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vui_inspector.c_str()), 2, 7);
    if (vTempImgui != nullptr) {
        vui_inspector = vTempImgui;
        //*vui_inspector = 1;
    }
    else {
        xoerrors++;
        return false;
    }
    vTempImgui = (char*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vcam_carDebugSettings.c_str()), 3, 7);
    if (vTempImgui != nullptr) {
        vcam_carDebugSettings = vTempImgui;
        //*vcam_carDebugSettings = 1;
    }
    else {
        MessageBoxA(NULL, "imgui fail 2", "Waves::Update", MB_OK);
        return false;
    }
    vTempImgui = (char*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vcinematic_editor.c_str()), 3, 7);
    if (vTempImgui != nullptr) {
        vcinematic_editor = vTempImgui;
    }
    else {
        MessageBoxA(NULL, "imgui fail 3", "Waves::Update", MB_OK);
        return false;
    }

    vTempImgui = (char*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vcar_physics_imgui.c_str()), 2, 7);
    if (vTempImgui != nullptr)
        vcar_physics_imgui = vTempImgui;
    else {
        MessageBoxA(NULL, "imgui fail 5", "Waves::Update", MB_OK);
        return false;
    }
    uintptr_t* vTempXmm = (uintptr_t*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vMagicXmm.c_str()), 3, 7);
    if (vTempXmm != nullptr)
        vMagicXmm = vTempXmm;
    else {
        MessageBoxA(NULL, "xmm fail", "Waves::Update", MB_OK);//
        return false;
    }
    uintptr_t* vTempCarEditor = (uintptr_t*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vCarEditor.c_str()), 3, 7);
    if (vTempXmm != nullptr)
        vCarEditor = vTempCarEditor;
    else {
        MessageBoxA(NULL, "fail careditor", "Waves::Update", MB_OK);//
        return false;
    }
    uintptr_t* vTempCarEditorEnt = (uintptr_t*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vCarEditorEntityChunks.c_str()), 3, 7);
    if (vTempCarEditorEnt != nullptr)
        vCarEditorEntityChunks = vTempCarEditorEnt;
    else {
        MessageBoxA(NULL, "fail careditor ent", "Waves::Update", MB_OK);//
        return false;
    }
    uintptr_t* vTempCarEditorMax = (uintptr_t*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vCarEditorMaxEntities.c_str()), 3, 7);
    if (vTempCarEditorMax != nullptr)
        vCarEditorMaxEntities = vTempCarEditorMax;
    else {
        MessageBoxA(NULL, "fail careditor ent", "Waves::Update", MB_OK);//
        return false;
    }
    //
    if (!sources_patched) {
        xocore::PatchSources();
    }

    return
        xocore::vGlobalLuaState &&
        xocore::vProtoKey &&
        xocore::vRakNetKeyPublic &&
        xocore::vRakNetKeyPrivate &&
        xocore::vPatchLanLocator &&
        xocore::vPatchLanMultiplayer &&
        xocore::vNetworkFuncTable &&
        xocore::vBotClassOffset;
}

void xocore::PatchSources() {
    //ПАТЧИ ИСХОДНОГО КОДА МОЖНО ТОЛЬКО 1 РАЗ
    sources_patched = true;
    auto vTempPatch = (char*)memory::PatternScan(g_PatternConfig.vPatchLanLocator.c_str());
    if (vTempPatch != nullptr) {
        vPatchLanLocator = vTempPatch;

        DWORD oldProtect;
        if (VirtualProtect(vTempPatch, 2, PAGE_EXECUTE_READWRITE, &oldProtect))
        {
            if (*vTempPatch == 0x74)
            {
                *vTempPatch = 0x75;
            }
            else {
                MessageBoxA(NULL, "Failed patch multiplayer: locator", "Waves::Error", MB_OK);
                return;
            }
            VirtualProtect(vTempPatch, 2, oldProtect, &oldProtect);
            FlushInstructionCache(GetCurrentProcess(), vTempPatch, 2);
        }
    }
    else {
        MessageBoxA(NULL, "Failed patch lan locator", "Waves::Update", MB_OK);
        MessageBoxA(NULL, g_PatternConfig.vPatchLanLocator.c_str(), "Waves::Update", MB_OK);
        return;
    }

    vTempPatch = (char*)memory::PatternScan(g_PatternConfig.vPatchLanMultiplayer.c_str());
    if (vTempPatch != nullptr) {
        vPatchLanMultiplayer = vTempPatch;

        DWORD oldProtect;
        if (VirtualProtect(vTempPatch, 2, PAGE_EXECUTE_READWRITE, &oldProtect))
        {
            if (*vTempPatch == 0x74)
            {
                *vTempPatch = 0x75;
            }
            else {
                MessageBoxA(NULL, "Failed patch multiplayer: server", "Waves::Error", MB_OK);
                return;
            }
            VirtualProtect(vTempPatch, 2, oldProtect, &oldProtect);
            FlushInstructionCache(GetCurrentProcess(), vTempPatch, 2);
        }
    }
    else {
        MessageBoxA(NULL, "Failed to find lan multiplayer pattern", "Waves::Update", MB_OK);
        return;
    }

    vTempPatch = (char*)memory::PatternScan(g_PatternConfig.mPatchPasteDesignLength_p1.c_str());
    if (vTempPatch != nullptr) {
        mPatchPasteDesignLength_p1 = vTempPatch;

        DWORD oldProtect;
        if (VirtualProtect(vTempPatch, 5, PAGE_EXECUTE_READWRITE, &oldProtect))
        {
            // Заменяем первые 5 байт на B8 20 00 02 00
            vTempPatch[0] = 0xB8;
            vTempPatch[1] = 0x20;
            vTempPatch[2] = 0x00;
            vTempPatch[3] = 0x02;
            vTempPatch[4] = 0x00;

            VirtualProtect(vTempPatch, 5, oldProtect, &oldProtect);
            FlushInstructionCache(GetCurrentProcess(), vTempPatch, 5);
        }
    }
    else {
        MessageBoxA(NULL, "Failed to find paste design length pattern (p1)", "Waves::Update", MB_OK);
        return;
    }

    vTempPatch = (char*)memory::PatternScan(g_PatternConfig.mPatchPasteDesignLength_p2.c_str());
    if (vTempPatch != nullptr) {
        mPatchPasteDesignLength_p2 = vTempPatch;

        DWORD oldProtect;
        if (VirtualProtect(vTempPatch, 6, PAGE_EXECUTE_READWRITE, &oldProtect))
        {
            // Заменяем первые 6 байт на 41 B8 FF FF 01 00
            vTempPatch[0] = 0x41;
            vTempPatch[1] = 0xB8;
            vTempPatch[2] = 0xFF;
            vTempPatch[3] = 0xFF;
            vTempPatch[4] = 0x01;
            vTempPatch[5] = 0x00;

            VirtualProtect(vTempPatch, 6, oldProtect, &oldProtect);
            FlushInstructionCache(GetCurrentProcess(), vTempPatch, 6);
        }
    }
    else {
        MessageBoxA(NULL, "Failed to find paste design length pattern (p2)", "Waves::Update", MB_OK);
        return;
    }

    vTempPatch = (char*)memory::PatternScan(g_PatternConfig.mPatchPasteDesignLength_p3.c_str());
    if (vTempPatch != nullptr) {
        mPatchPasteDesignLength_p3 = vTempPatch;

        DWORD oldProtect;
        if (VirtualProtect(vTempPatch, 5, PAGE_EXECUTE_READWRITE, &oldProtect))
        {
            // Заменяем первые 5 байт на BA 00 00 02 00
            vTempPatch[0] = 0xBA;
            vTempPatch[1] = 0x00;
            vTempPatch[2] = 0x00;
            vTempPatch[3] = 0x02;
            vTempPatch[4] = 0x00;

            VirtualProtect(vTempPatch, 5, oldProtect, &oldProtect);
            FlushInstructionCache(GetCurrentProcess(), vTempPatch, 5);
        }
    }
    else {
        MessageBoxA(NULL, "Failed to find paste design length pattern (p3)", "Waves::Update", MB_OK);
        return;
    }
    vTempPatch = (char*)memory::PatternScan(g_PatternConfig.mPatchPasteDesignLength_p4.c_str());
    if (vTempPatch != nullptr) {
        mPatchPasteDesignLength_p4 = vTempPatch;

        DWORD oldProtect;
        if (VirtualProtect(vTempPatch, 7, PAGE_EXECUTE_READWRITE, &oldProtect))
        {
            //replace 48 81 C4 20 40 00 00 with 48 81 C4 20 00 02 00
            vTempPatch[0] = 0x48;
            vTempPatch[1] = 0x81;
            vTempPatch[2] = 0xC4;
            vTempPatch[3] = 0x20;
            vTempPatch[4] = 0x00;
            vTempPatch[5] = 0x02;
            vTempPatch[6] = 0x00;

            VirtualProtect(vTempPatch, 7, oldProtect, &oldProtect);
            FlushInstructionCache(GetCurrentProcess(), vTempPatch, 7);
        }
    }
    else {
        MessageBoxA(NULL, "Failed to find paste design length pattern (p3)", "Waves::Update", MB_OK);
        return;
    }
    //replay on local game
    //WARN: IN CAR EDITOR CRASH, so i made hook to lock it
    vTempPatch = (char*)memory::OpToAddr(memory::PatternScan(g_PatternConfig.vPatchReplay.c_str()), 2, 6);
    if (vTempPatch != nullptr) {
        vPatchReplay = vTempPatch;

        uintptr_t targetAddr = (uintptr_t)vTempPatch;
        size_t patchSize = 6;

        DWORD oldProtect;
        if (VirtualProtect(vTempPatch, patchSize, PAGE_EXECUTE_READWRITE, &oldProtect)) {
            if (vTempPatch[0] != 0x41) {
                printf("Wrong, %d\n", vTempPatch[0]);
                MessageBoxA(MB_OK, "wrong", "info", NULL);
                return;
            }
            //MessageBoxA(MB_OK, "ok", "info", NULL);

            memset((void*)targetAddr, 0x90, patchSize);

            VirtualProtect(vTempPatch, patchSize, oldProtect, &oldProtect);
            FlushInstructionCache(GetCurrentProcess(), vTempPatch, patchSize);
        }
    }
    else {
        MessageBoxA(NULL, "Failed to find paste design length pattern (p3)", "Waves::Update", MB_OK);
        return;
    }
    /////////////////////////////////////////////
}



// Suspend all threads except the current one
void xocore::SuspendThreads() noexcept {
    HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (hSnapshot == INVALID_HANDLE_VALUE) return;

    THREADENTRY32 te32;
    te32.dwSize = sizeof(THREADENTRY32);
    const DWORD currentPID = GetCurrentProcessId();
    const DWORD currentTID = GetCurrentThreadId();

    if (Thread32First(hSnapshot, &te32)) {
        do {
            if (te32.th32OwnerProcessID == currentPID &&
                te32.th32ThreadID != currentTID) {
                HANDLE hThread = OpenThread(THREAD_SUSPEND_RESUME, FALSE, te32.th32ThreadID);
                if (hThread) {
                    SuspendThread(hThread);
                    CloseHandle(hThread);
                }
            }
        } while (Thread32Next(hSnapshot, &te32));
    }
    CloseHandle(hSnapshot);
}

// Resume all suspended threads
void xocore::ResumeThreads() noexcept {
    HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (hSnapshot == INVALID_HANDLE_VALUE) return;

    THREADENTRY32 te32;
    te32.dwSize = sizeof(THREADENTRY32);
    const DWORD currentPID = GetCurrentProcessId();

    if (Thread32First(hSnapshot, &te32)) {
        do {
            if (te32.th32OwnerProcessID == currentPID) {
                HANDLE hThread = OpenThread(THREAD_SUSPEND_RESUME, FALSE, te32.th32ThreadID);
                if (hThread) {
                    ResumeThread(hThread);
                    CloseHandle(hThread);
                }
            }
        } while (Thread32Next(hSnapshot, &te32));
    }
    CloseHandle(hSnapshot);
}
