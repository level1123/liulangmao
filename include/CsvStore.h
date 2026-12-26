#ifndef CSV_STORE_H
#define CSV_STORE_H

#include "Entity.h"
#include "Exceptions.h"
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <memory>
#include <iostream>
#include <functional>

// ============================================================
// CsvStore：文件持久化层（CSV 文本文件，UTF-8）
// 考核点 4：系统关闭后数据不丢失
// 利用 Entity 的多态接口 serialize/deserialize，
// 使本类与具体实体类型解耦（模板 + 工厂回调）
// ============================================================

class CsvStore {
public:
    // 保存一组实体到文件：每行一个实体，字段以逗号分隔
    template <typename T>
    static void save(const std::string& path,
                     const std::vector<std::shared_ptr<T>>& items) {
        std::ofstream out(path, std::ios::trunc);
        if (!out.is_open())
            throw FileException("无法写入文件：" + path);
        for (const auto& e : items) {
            std::vector<std::string> f = e->toFields();
            for (size_t i = 0; i < f.size(); ++i) {
                if (i) out << ",";
                out << escapeCsv(f[i]);
            }
            out << "\n";
        }
        if (out.bad())
            throw FileException("写入文件时发生错误：" + path);
    }

    // 从文件加载一组实体；factory 根据行字段构造具体实体（多态对象）
    template <typename T>
    static std::vector<std::shared_ptr<T>> load(
            const std::string& path,
            const std::function<std::shared_ptr<T>(const std::vector<std::string>&)>& factory) {
        std::vector<std::shared_ptr<T>> result;
        std::ifstream in(path);
        if (!in.is_open())
            throw FileException("无法打开数据文件：" + path + "（首次运行时将自动创建）");

        std::string line;
        int lineNo = 0;
        while (std::getline(in, line)) {
            ++lineNo;
            if (line.empty()) continue;
            // 去掉 BOM
            if (lineNo == 1 && line.size() >= 3 &&
                (unsigned char)line[0] == 0xEF && (unsigned char)line[1] == 0xBB &&
                (unsigned char)line[2] == 0xBF)
                line = line.substr(3);
            if (line.empty()) continue;

            std::vector<std::string> fields = splitCsv(line);
            try {
                auto e = factory(fields);
                if (e) result.push_back(e);
            } catch (const InvalidInputException& ex) {
                std::cerr << "[数据文件] 第" << lineNo << "行已跳过：" << ex.what() << "\n";
            }
        }
        return result;
    }
};

#endif // CSV_STORE_H
