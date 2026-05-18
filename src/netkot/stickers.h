#ifndef sosal
#define sosal
#include <vector>
#include <fstream>
#include <string>
#include <cstring>
#include <windows.h>    // дл˙ HeapCreate/HeapAlloc/HeapFree
#endif

namespace stickers {
	void ExportPics(const std::string& pic_path, const std::string& tfh_path);
}