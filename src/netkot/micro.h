#pragma once
#include <cstdint>
#include <filesystem>
#include "curlik.h"
#include "base64.h"
#include <unordered_map>
#include <string_view>
//#include "auth.h"

struct poebota {
	const char* pData;    // +0: Указатель на начало строки (техническое имя)
	unsigned int length;  // +8: Текущая длина строки
	unsigned int capacity;// +12: Зарезервированный размер буфера (необязательно)
};

__declspec(align(16)) struct hyestr_noconst {
	char* data;         // m128i_i64[0] (байты 0-7)
	int32_t length;     // m128i_i32[2] (байты 8-11)
	int32_t padding;    // m128i_i32[3] (байты 12-15) — вероятно, не используется или занулен
};


namespace micro {
	using tReadLua = bool(__fastcall)(__int64 a1, const char*, char a3);

	inline tReadLua* ExecLuaOrig;
	bool CustomExecLua(__int64 a1, const char* a2, char a3);

	using tGetLocalize = const char8_t* (__fastcall)(poebota* a1, unsigned int a2);
	inline tGetLocalize* LocalizeOrig;
	const char8_t* CustomLocalize(poebota* a1, unsigned int a2);

	using tLogin = __int64* (__fastcall)(__int64 a1, __int64* a2,const char* login, const char* password,__int64 a5,__int64 a6,char a7,int a8,__int64 a9);
	inline tLogin* LoginOrig;
	#ifdef FUCKING_AUTH
	__int64* CustomLogin(__int64 a1, __int64* a2, const char* login, const char* password, __int64 a5, __int64 a6, char a7, int a8, __int64 a9);
	#endif
	using tReadAsset = __int64* (__fastcall)(__int64* a1, hyestr_noconst* a2, int a3, int a4);
	inline tReadAsset* ReadAssetOrig;
	__int64* CustomReadAsset(__int64* a1, hyestr_noconst* a2, int a3, int a4);

	inline std::string netmodLink;
	inline std::string netmodVersion;
	inline std::string missionLink;

	inline std::string loginPath;
}