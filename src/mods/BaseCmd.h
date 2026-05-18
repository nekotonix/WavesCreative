#pragma once
#include <cstdint>
#include <string.h>
#include "../core/xocore.h"

namespace BaseCommands {
   
    static void ExecuteDebugCommand(const char* cmd)
    {

        //exe
        uint64_t cmdLength = strlen(cmd);
        uint8_t struct1[16] = { 0 };  //v5[30]
        uint8_t struct2[16] = { 0 };  //v5[29]
        *(const char**)(&struct1[0]) = cmd;
        *(uint32_t*)(&struct1[8]) = cmdLength;

        //вĺлčęčй ěоěĺнň čńňčнű (вűзовű)
        xocore::fAddCommandToBuffer(cmdLength, struct1, struct2, 1);
        xocore::fExecuteCommandBuffer();
    }


    static void ExecuteLua(const char* luastr)
    {
        //ű
        std::vector<char> luastr_copy(luastr, luastr + strlen(luastr) + 1);

        std::string strd = "scriptrun ";
        strd += luastr;

        ExecuteDebugCommand(strd.c_str());
        //xocore::fLeExecuteLuaStr(luastr_copy.data(), luastr_copy.data(), "concmd_string");
    }
}