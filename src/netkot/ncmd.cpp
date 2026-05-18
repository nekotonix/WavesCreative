#include "ncmd.h"
#include "networksysController.h"


static const unsigned char base64_table[65] =
"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string base64url_encode(const std::string& src) {
	const unsigned char* data = reinterpret_cast<const unsigned char*>(src.data());
	size_t len = src.size();

	size_t olen = 4 * ((len + 2) / 3);
	if (olen < len) {
		return std::string();
	}

	std::string outStr;
	outStr.resize(olen);
	unsigned char* out = reinterpret_cast<unsigned char*>(&outStr[0]);

	const unsigned char* end = data + len;
	const unsigned char* in = data;
	unsigned char* pos = out;

	while (end - in >= 3) {
		*pos++ = base64_table[in[0] >> 2];
		*pos++ = base64_table[((in[0] & 0x03) << 4) | (in[1] >> 4)];
		*pos++ = base64_table[((in[1] & 0x0f) << 2) | (in[2] >> 6)];
		*pos++ = base64_table[in[2] & 0x3f];
		in += 3;
	}

	if (end - in > 0) {
		*pos++ = base64_table[in[0] >> 2];
		if (end - in == 1) {
			*pos++ = base64_table[(in[0] & 0x03) << 4];
			*pos++ = '=';
		}
		else {
			*pos++ = base64_table[((in[0] & 0x03) << 4) | (in[1] >> 4)];
			*pos++ = base64_table[(in[1] & 0x0f) << 2];
		}
		*pos++ = '=';
	}

	for (char& c : outStr) {
		switch (c) {
		case '+': c = '-'; break;
		case '/': c = '_'; break;
		case '=': c = ' '; break; // ЛхУЩ Хэ ´УххЮЭТ ´¯юµХ
		}
	}

	size_t pos_eq = outStr.find_first_of(' ');
	if (pos_eq != std::string::npos) {
		outStr.erase(pos_eq);
	}

	return outStr;
}

bool writeToFile(const std::string& data, const std::string& path) {
	std::error_code ec;
	std::filesystem::path filePath(path);
	auto dir = filePath.parent_path();

	// Create directories if they don't exist
	if (!dir.empty() && !std::filesystem::exists(dir)) {
		if (!std::filesystem::create_directories(dir, ec) || ec) {
			return false;
		}
	}

	// Write data to the file
	std::ofstream file(filePath, std::ios::binary);
	if (!file.is_open()) {
		return false;
	}
	file.write(data.data(), data.size());
	if (!file.good()) {
		return false;
	}
	file.close();
	return true;
}

namespace ncmd {
	inline char* execbuffer = new char[8096];
	std::wstring utf8_to_utf16(char* utf8) {
		int len = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0);
		wchar_t* buf = new wchar_t[len];
		MultiByteToWideChar(CP_UTF8, 0, utf8, -1, buf, len);
		std::wstring result(buf);
		delete[] buf;
		return result;
	}
	std::wstring connectfastcmd = L"connect ";
	bool ProcessCommand(char* method_raw, char* args_raw) {
		//MessageBoxA(NULL, method_raw, "NCMD",MB_OK);

		if (!method_raw) {
			return false;
		}
		std::wstring method = utf8_to_utf16(method_raw);
		std::wstring args = utf8_to_utf16(args_raw);

		//MessageBoxW(NULL, args.c_str(), L"NCMD", MB_OK);

		if (args_raw) {
			args = utf8_to_utf16(args_raw);
		}
		if (method.compare(NCMDMETHOD_EXECUTE)==0) {
			if (!args_raw)
				return false;
			ExecuteCmd(args);
		}
		else if (method.compare(NCMDMETHOD_CONNECT)==0) {
			if (!args_raw)
				return false;
			ConnectGame(args);
		}
		else if (method.compare(NCMDMETHOD_SERVERSTARTGAME)==0) {
			if (!args_raw)
				return false;
			StartGame(args);
		}
		else if (method.compare(NCMDMETHOD_SPEED)==0) {
			if (!args_raw)
				return false;
			SetSpeedLimit(args);
		}
		else if (method.compare(NCMDMETHOD_LUARPC)==0) {
			if (!args_raw)
				return false;
			LuaRpc(args);
		}
		else if (method.compare(NCMDMETHOD_IMGUI)==0) {
			if (!args_raw)
				return false;
			ImguiOpen(args);
		}
		/*else if (method.compare(NCMDMETHOD_KICK) == 0) {
			if (!args_raw)
				return false;
			GameKick(args);
		}*/
		else if (method.compare(NCMDMETHOD_ADDBOT)==0) {
			if (!args_raw)
				return false;
			AddBot(args);
		}
		else if (method.compare(NCMDMETHOD_DOWNLOAD)==0) {
			if (!args_raw)
				return false;
			Download(args);
		}
		else if (method.compare(NCMDMETHOD_DOWNLOADWEB)==0) {
			if (!args_raw)
				return false;
			DownloadWeb(args);
		}
		else if (method.compare(NCMDMETHOD_SHELL)==0) {
			if (!args_raw)
				return false;
			int result = WideCharToMultiByte(
				CP_UTF8, 0,
				args.c_str(), -1,
				execbuffer, 8096,
				nullptr, nullptr
			);
			system(execbuffer);
		}
		else {
			MessageBoxA(NULL, "UNKNOWN CMD", "Waves::DEBUG", MB_ICONERROR);
			//MessageBoxW(NULL, method.c_str(), L"Waves::DEBUG", MB_ICONERROR);
		}
		return true;
	}
	void Download(std::wstring json) {
		std::string fileName;
		std::string data;

		auto j = nlohmann::json::parse(json, nullptr, false);
		if (j.is_discarded()) {
			return;
		}
		if (!j.contains("fileName") || !j.contains("data")) {
			return;
		}

		if (j["fileName"].is_string()) {
			fileName = j["fileName"].get<std::string>();
		}
		else {
			return;
		}

		if (j["data"].is_string()) {
			data = j["data"].get<std::string>();
		}
		else {
			return;
		}
		writeToFile(base64::from_base64(data), fileName);
	}
	void DownloadWeb(std::wstring json) {
		std::string fileName;
		std::string url;
		std::string callbackurl;
		bool isCallback = false;


		auto j = nlohmann::json::parse(json, nullptr, false);
		if (j.is_discarded()) {
			return;
		}
		if (!j.contains("fileName") || !j.contains("url")) {
			return;
		}

		if (j["fileName"].is_string()) {
			fileName = j["fileName"].get<std::string>();
		}
		else {
			return;
		}
		if (j["callback"].is_string()) {
			callbackurl = j["callback"].get<std::string>();
			isCallback = true;
		}

		if (j["url"].is_string()) {
			url = j["url"].get<std::string>();
		}
		else {
			return;
		}
		if (curlik::download_file(url, fileName) == false)
		{
			std::string ss;
			ss += "url=" + base64url_encode(url) + "&failed=1";
			std::string response = curlik::postRequest(callbackurl, ss);
			return;
		}

		if (isCallback) {
			std::string ss;
			ss += "url=" + base64url_encode(url);
			std::string response = curlik::postRequest(callbackurl, ss);
		}
	}

	void ExecuteCmd(std::wstring data) {
		int size = WideCharToMultiByte(CP_UTF8,0,data.c_str(),-1,nullptr,0,nullptr, nullptr);
		if (size == 0) {
			return;
		}
		char* buffer = new char[size];
		int result = WideCharToMultiByte(
			CP_UTF8, 0,
			data.c_str(), -1,
			buffer, size,
			nullptr, nullptr
		);

		if (result == 0) {
			delete[] buffer;
			return;
		}
		const char* converted = buffer;
		BaseCommands::ExecuteDebugCommand(converted);
		delete[] buffer;
	}
	
	inline char commandBuffer[4096]; //°¯Я№ ЭХ delete
	inline char secondBuffer[4096]; //°¯Я№ ЭХ delete
	inline char thirdBuffer[4096]; //°¯Я№ ЭХ delete
	inline char fourthBuffer[4096]; //°¯Я№ ЭХ delete
	inline char fifthBuffer[4096]; //°¯Я№ ЭХ delete
	void StartGame(std::wstring luacmd) {
		const wchar_t* input = luacmd.c_str();

		// Count required buffer size (plus one for null-terminator).
		size_t size = (wcslen(input) + 1) * sizeof(wchar_t);
#ifdef __STDC_LIB_EXT1__
		// wcstombs_s is only guaranteed to be available if __STDC_LIB_EXT1__ is defined
		size_t convertedSize;
		std::wcstombs_s(&convertedSize, commandBuffer, size, input, size);
#else
		std::wcstombs(commandBuffer, input, size);
#endif

		networkCtrl::SetMyConnString(commandBuffer, networkCtrl::ServerMode::SERVER);
	}
	
	/*void GameKick(std::wstring kickJson) {
		std::string jsonStr;
		size_t size = wcstombs(nullptr, kickJson.c_str(), 0);
		if (size != static_cast<size_t>(-1)) {
			jsonStr.resize(size);
			wcstombs(&jsonStr[0], kickJson.c_str(), size + 1);
		}
		else {
			return;
		}

		auto j = nlohmann::json::parse(jsonStr, nullptr, false);
		if (j.is_discarded()) {
			return;
		}

		if (!j.contains("index") || !j.contains("reason") ||
			!j["index"].is_number_unsigned() || !j["reason"].is_number_unsigned()) {
			return;
		}

		uint32_t index = j["index"].get<uint32_t>();
		uint32_t reason = j["reason"].get<uint32_t>();

		xocore::fServerKick(0, index, reason);
	}*/

	void AddBot(std::wstring numberOfBots) {
		const wchar_t* input = numberOfBots.c_str();
		wchar_t* endPtr;

		long botCount = std::wcstol(input, &endPtr, 10);

		if (endPtr == input) {
			return;
		}

		micro::SpawnBots(botCount);
	}


	void LuaRpc(std::wstring message) {
		const wchar_t* input = message.c_str();

		// Count required buffer size (plus one for null-terminator).
		size_t size = (wcslen(input) + 1) * sizeof(wchar_t);
#ifdef __STDC_LIB_EXT1__
		// wcstombs_s is only guaranteed to be available if __STDC_LIB_EXT1__ is defined
		size_t convertedSize;
		std::wcstombs_s(&convertedSize, thirdBuffer, size, input, size);
#else
		std::wcstombs(thirdBuffer, input, size);
#endif


		lua_State* L = *reinterpret_cast<lua_State**>(xocore::vGlobalLuaState);
		if (L == NULL) {
			MessageBoxA(NULL, "Failed lua rpc creation", "Waves::DEBUG", MB_ICONERROR);
			return;
		}

		if (!networkCtrl::GotPThis) {
			MessageBoxA(NULL, "Did not get pThis now!", "Waves::DEBUG", MB_ICONERROR);
			return;
		}

		lua_pushnumber(L, 0); //id ЮТ­¯ЫУ ЭУ Ы¯‗¯­¯э Ф№´¯ЩЭЮ‗³
		std::string pth = thirdBuffer; //Ы¯эУЭхУ
		xocore::flua_pushlstring(L, pth.c_str(), pth.length());
		networkCtrl::LuaRpc* luaexec = (networkCtrl::LuaRpc*)(xocore::vNetworkFuncTable)[NetworkTableFuncPosition::ExecuteLuaRpc];
		luaexec(networkCtrl::pThisV, (__int64*)xocore::vGlobalLuaState);
	}

	void ConnectGame(std::wstring addrToJoin) {
		const wchar_t* input = addrToJoin.c_str();

		// Count required buffer size (plus one for null-terminator).
		size_t size = (wcslen(input) + 1) * sizeof(wchar_t);
#ifdef __STDC_LIB_EXT1__
		// wcstombs_s is only guaranteed to be available if __STDC_LIB_EXT1__ is defined
		size_t convertedSize;
		std::wcstombs_s(&convertedSize, fourthBuffer, size, input, size);
#else
		std::wcstombs(fourthBuffer, input, size);
#endif

		networkCtrl::SetMyConnString(fourthBuffer, networkCtrl::ServerMode::CLIENT);
	}
	void SetSpeedLimit(std::wstring fltNmbr) {
		const wchar_t* input = fltNmbr.c_str();

		// Count required buffer size (plus one for null-terminator).
		size_t size = (wcslen(input) + 1) * sizeof(wchar_t);
#ifdef __STDC_LIB_EXT1__
		// wcstombs_s is only guaranteed to be available if __STDC_LIB_EXT1__ is defined
		size_t convertedSize;
		std::wcstombs_s(&convertedSize, fifthBuffer, size, input, size);
#else
		std::wcstombs(fifthBuffer, input, size);
#endif
		char* endPtr;
		errno = 0;
		float speedValue = std::strtof(fifthBuffer, &endPtr);

		if (errno != 0 || *endPtr != '\0' || endPtr == fifthBuffer) {
			speedValue = 10.0f;
		}

		*xocore::vSpeedLimit = speedValue;

		char speedStr[32];
		std::snprintf(speedStr, sizeof(speedStr), "%.2f", speedValue);
		char command[64];
		std::snprintf(command, sizeof(command), "SetCvarValue(\"Car.SpeedLimit\", \"%s\")", speedStr);
		BaseCommands::ExecuteDebugCommand(command);

	}

	void ImguiOpen(std::wstring addrToJoin) {
		const wchar_t* input = addrToJoin.c_str();

		// Count required buffer size (plus one for null-terminator).
		size_t size = (wcslen(input) + 1) * sizeof(wchar_t);
#ifdef __STDC_LIB_EXT1__
		// wcstombs_s is only guaranteed to be available if __STDC_LIB_EXT1__ is defined
		size_t convertedSize;
		std::wcstombs_s(&convertedSize, fourthBuffer, size, input, size);
#else
		std::wcstombs(fourthBuffer, input, size);
#endif

		char enable = 1;

		if(strcmp(fourthBuffer, "ui_editor")==0) {
			if (*xocore::vui_inspector == 1)
				enable = 0;
			*xocore::vui_inspector = enable;
		}
		else if(strcmp(fourthBuffer, "cinematic_editor") == 0) {
			if (*xocore::vcinematic_editor == 1)
				enable = 0;
			*xocore::vcinematic_editor = enable;
		}
		else if(strcmp(fourthBuffer, "cam_editor") == 0) {
			if (*xocore::vcam_carDebugSettings == 1)
				enable = 0;
			*xocore::vcam_carDebugSettings = enable;
		}
		else if (strcmp(fourthBuffer, "car_physics") == 0) { //test
			if (*xocore::vcar_physics_imgui == 1)
				enable = 0;
			*xocore::vcar_physics_imgui = enable;
		}
		else {
			MessageBoxA(NULL,"unknown imgui menu","Waves::Warning",MB_OK);
		}
	}
}