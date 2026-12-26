#ifndef EXCEPTIONS_H
#define EXCEPTIONS_H

#include <stdexcept>
#include <string>

// ============================================================
// 异常体系：所有业务异常的根基类
// 考核点 5：异常处理机制（非法输入 / 文件错误 / 越界访问）
// ============================================================

class AppException : public std::runtime_error {
public:
    explicit AppException(const std::string& msg) : std::runtime_error(msg) {}
};

// 非法输入：字段为空、数值非法、枚举越界等
class InvalidInputException : public AppException {
public:
    explicit InvalidInputException(const std::string& msg)
        : AppException("[输入非法] " + msg) {}
};

// 文件打开失败 / 读写错误
class FileException : public AppException {
public:
    explicit FileException(const std::string& msg)
        : AppException("[文件错误] " + msg) {}
};

// 越界访问：下标越界、找不到指定 id 的实体等
class OutOfRangeException : public AppException {
public:
    explicit OutOfRangeException(const std::string& msg)
        : AppException("[越界访问] " + msg) {}
};

#endif // EXCEPTIONS_H
