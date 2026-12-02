#pragma once

// 封装文件（.fp）的读写 + 元件库目录扫描，不依赖 wxWidgets。

#include "FootprintItem.hpp"
#include "Graphicitem.hpp"
#include "GeometryTypes.hpp"

#include <string>
#include <vector>

// 元件库里的一个封装文件
struct FootprintEntry
{
    std::string name;      // 封装名
    std::string category;  // 分类（子目录名），根目录下的算“未分类”
    std::string path;      // 文件完整路径
};

// 单个封装文件的读写
std::string SerializeFootprint(const Footprint& footprint);
bool ParseFootprint(const std::string& text, Footprint& out, std::string* error);
bool SaveFootprintFile(const std::string& path, const Footprint& footprint, std::string* error);
bool LoadFootprintFile(const std::string& path, Footprint& out, std::string* error);

// 元件库目录
std::vector<FootprintEntry> ScanFootprintDirectory(const std::string& directory, std::string* error);
std::string DefaultFootprintDirectory();
