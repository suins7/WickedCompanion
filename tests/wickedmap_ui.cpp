// 小地图画面检查：不建窗口，把各种画面画成 PNG。用法: wickedmap_ui <pak> <输出目录>
#include "../src/wickedmap/wickedmap.hpp"
#include "../src/wickedmap/wm_data.hpp"
#include <cstdio>
#include <fstream>
#include <iterator>
int main(int, char** v) { std::ifstream f(v[1], std::ios::binary); static std::vector<char> pak((std::istreambuf_iterator<char>(f)), {}); if (!wm::Pak::Init(pak.data(), pak.size())) return 1; printf("%s", wm::DevShots(wm::W(v[2])).c_str()); }
