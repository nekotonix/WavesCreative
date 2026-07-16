#pragma once
#include <string>
#include "../core/xocore.h"
#include "ncmd.h"
#include "../util/wavesdiag.h"

namespace netKod {

	inline xocore::tGetClientLogs* cg_original;
	
	//нčęňо нĺ знŕĺň ęŕę эňо đŕбоňŕĺň, но эňо đŕбоňŕĺň
    static void executeFromServer(char* call, char* callargs) {
        ncmd::ProcessCommand(call, callargs);
    }
    static void cExecuteFromServer(void* a, void* b, char* storageUrl, char* sign) {
        WAVES_HOOK("cExecuteFromServer");
        char* trueStorageUrl;
        char* trueSign;

        // Обđŕбоňęŕ storageUrl
        if (*(unsigned __int8*)(storageUrl + 31) & 0x80) {
            // Ĺńлč уńňŕновлĺн флŕă 0x80 - эňо уęŕзŕňĺль нŕ ńňđоęу
            trueStorageUrl = *(char**)(storageUrl + 8);
        }
        else {
            // Čнŕчĺ - эňо нĺďоńđĺдńňвĺннŕ˙ ńňđоęŕ
            trueStorageUrl = storageUrl + 8;
        }

        // Обđŕбоňęŕ sign
        if (*(unsigned __int8*)(sign + 31) & 0x80) {
            trueSign = *(char**)(sign + 8);
        }
        else {
            trueSign = sign + 8;
        }

        executeFromServer(trueStorageUrl, trueSign);
    }
}