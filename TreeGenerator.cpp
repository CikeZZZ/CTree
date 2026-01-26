#include "TreeGenerator.h"
#include "Lang.h"
#include "Utils.h"
#include <cstdio>
#include <vector>
#include <string>
#include <fstream>
#include <iostream>
#include <algorithm>

// 显式初始化成员变量
struct LineParsingResult {
    int level = 0;
    std::wstring name = L"";
    bool isDir = false;
    bool isValid = false;
};

LineParsingResult ParseLineRobust(const std::wstring& lineRaw) {
    LineParsingResult res;
    res.isValid = true;

    if (lineRaw.empty()) {
        res.isValid = false;
        return res;
    }

    std::wstring line = lineRaw;
    const wchar_t* ws = L" \t\n\r";
    size_t lastChar = line.find_last_not_of(ws);
    if (lastChar != std::wstring::npos) {
        line.erase(lastChar + 1);
    }
    else {
        res.isValid = false;
        return res;
    }

    const std::vector<std::wstring> prefixes = { L"├── ", L"└── ", L"│   ", L"    " };
    size_t pos = 0;
    while (pos + 4 <= line.size()) {
        std::wstring chunk = line.substr(pos, 4);
        bool match = false;
        for (const auto& p : prefixes) {
            if (chunk == p) {
                res.level++;
                pos += 4;
                match = true;
                break;
            }
        }
        if (!match) break;
    }

    res.name = line.substr(pos);
    if (res.name.empty()) {
        res.isValid = false;
        return res;
    }

    if (res.name.back() == L'\\' || res.name.back() == L'/') {
        res.isDir = true;
        res.name.pop_back();
    }

    return res;
}

void RebuildTreeFromFile(const fs::path& treeFile, const fs::path& destRoot, bool emptyFolder) {
    if (!fs::exists(treeFile)) {
        std::cerr << "Error: File not found." << std::endl;
        return;
    }

    std::vector<std::wstring> cleanLines;
    {
        std::ifstream file(treeFile, std::ios::binary);
        if (!file.is_open()) return;

        unsigned char bom[3] = { 0 };
        file.read((char*)bom, 3);
        if (!(bom[0] == 0xEF && bom[1] == 0xBB && bom[2] == 0xBF)) file.seekg(0);

        std::string lineUTF8;

        while (std::getline(file, lineUTF8)) {
            if (!lineUTF8.empty() && lineUTF8.back() == '\r') lineUTF8.pop_back();

            // --- 1. 处理行后注释 (同义处理 #, //, \\) ---
            size_t cutPos = std::string::npos;
            auto updateCutPos = [&](size_t pos) {
                if (pos != std::string::npos && (cutPos == std::string::npos || pos < cutPos))
                    cutPos = pos;
                };

            updateCutPos(lineUTF8.find('#'));
            updateCutPos(lineUTF8.find("//"));
            updateCutPos(lineUTF8.find("\\\\"));

            if (cutPos != std::string::npos) lineUTF8 = lineUTF8.substr(0, cutPos);

            // --- 2. 预处理检查 ---
            std::string trimmed = lineUTF8;
            size_t first = trimmed.find_first_not_of(" \t");
            if (first == std::string::npos) continue; // 跳过空行

            size_t last = trimmed.find_last_not_of(" \t");
            trimmed = trimmed.substr(first, (last - first + 1));


            if (trimmed.find(L':') != std::string::npos) continue; 

            cleanLines.push_back(to_wide(lineUTF8));
        }
    }

    if (cleanLines.empty()) return;

    std::error_code ec;
    if (emptyFolder && fs::exists(destRoot)) fs::remove_all(destRoot, ec);
    fs::create_directories(destRoot, ec);

    // pathStack[0] 始终是 destRoot
    std::vector<fs::path> pathStack;
    pathStack.reserve(32);
    pathStack.push_back(destRoot);

    int countSuccess = 0, countSkip = 0, countError = 0;

    for (size_t i = 0; i < cleanLines.size(); ++i) {
        LineParsingResult info = ParseLineRobust(cleanLines[i]);
        if (!info.isValid) continue;

        // 重构根逻辑：level 0 也要创建并入栈
        // parentIdx 逻辑：level N 的父节点在栈中的位置是 N
        size_t parentIdx = static_cast<size_t>(info.level);

        if (parentIdx >= pathStack.size()) {
            countError++;
            continue;
        }

        pathStack.resize(parentIdx + 1);
        fs::path fullPath = pathStack.back() / info.name;

        if (info.isDir || info.level == 0) { // level 0 强制视为目录
            if (fs::exists(fullPath)) {
                pathStack.push_back(fullPath);
                countSkip++;
            }
            else {
                fs::create_directories(fullPath, ec);
                if (!ec) {
                    pathStack.push_back(fullPath);
                    countSuccess++;
                    std::cout << "Dir: " << to_utf8(fullPath.wstring()) << std::endl;
                }
                else {
                    countError++;
                }
            }
        }
        else {
            if (fs::exists(fullPath)) {
                countSkip++;
            }
            else {
                std::ofstream outfile(fullPath);
                if (outfile) {
                    countSuccess++;
                    std::cout << "File: " << to_utf8(fullPath.wstring()) << std::endl;
                }
                else {
                    countError++;
                }
            }
        }
    }
    printf("\nRebuild Done. Created: %d, Skipped: %d, Errors: %d\n", countSuccess, countSkip, countError);
}