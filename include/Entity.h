#ifndef ENTITY_H
#define ENTITY_H

#include <string>
#include <vector>

// ============================================================
// 抽象基类 Entity：所有持久化实体的公共契约
// 考核点 3：继承与多态——serialize() / displayName() 为虚函数
// ============================================================

class Entity {
public:
    Entity() = default;
    explicit Entity(int id) : id_(id) {}
    virtual ~Entity() = default;

    int  id() const { return id_; }
    void setId(int id) { id_ = id; }

    // 多态：把实体序列化为一行 CSV 字段（不含逗号、换行）
    virtual std::vector<std::string> toFields() const = 0;

    // 多态：从一行 CSV 字段还原实体（字段数量不符抛 InvalidInputException）
    virtual void fromFields(const std::vector<std::string>& fields) = 0;

    // 多态：在界面列表中展示的一行文字
    virtual std::string displayName() const = 0;

    // 多态：实体类型名（用于日志、提示）
    virtual std::string typeName() const = 0;

protected:
    int id_ = 0;
};

// ---- CSV 字段辅助函数（实体与持久化层共用）----
std::string escapeCsv(const std::string& s);              // 转义引号/逗号/换行
std::vector<std::string> splitCsv(const std::string& line); // 按逗号切分（支持引号包裹）
std::string trim(const std::string& s);
bool toInt(const std::string& s, int& out);
bool toDouble(const std::string& s, double& out);

#endif // ENTITY_H
