#ifndef REPOSITORY_H
#define REPOSITORY_H

#include "Cat.h"
#include "FeedingPoint.h"
#include "FeedingRecord.h"
#include <vector>
#include <memory>
#include <algorithm>
#include <stdexcept>

// ============================================================
// Repository：泛型仓储，统一管理某一类实体的增删改查
// 职责：内存容器 + 自增 id 生成 + 按 id 定位（越界抛 OutOfRangeException）
// ============================================================

template <typename T>
class Repository {
public:
    // 新增实体，自动分配自增 id，返回最终 id
    int add(std::shared_ptr<T> entity) {
        int newId = nextId_++;
        entity->setId(newId);
        items_.push_back(entity);
        return newId;
    }

    // 按 id 查找（找不到返回 nullptr，不抛异常）
    std::shared_ptr<T> find(int id) const {
        for (auto& e : items_) if (e->id() == id) return e;
        return nullptr;
    }

    // 按 id 取引用，找不到抛 OutOfRangeException（考核点 5：越界访问）
    std::shared_ptr<T> get(int id) const {
        auto e = find(id);
        if (!e) throw OutOfRangeException("未找到 id=" + std::to_string(id) + " 的" + T().typeName());
        return e;
    }

    // 删除，返回是否成功
    bool remove(int id) {
        for (auto it = items_.begin(); it != items_.end(); ++it) {
            if ((*it)->id() == id) { items_.erase(it); return true; }
        }
        return false;
    }

    const std::vector<std::shared_ptr<T>>& all() const { return items_; }
    std::vector<std::shared_ptr<T>>& all() { return items_; }
    size_t size() const { return items_.size(); }
    void clear() { items_.clear(); nextId_ = 1; }

    // 从持久化数据重建（加载完成后校正自增 id）
    void loadFrom(const std::vector<std::shared_ptr<T>>& data) {
        items_ = data;
        int maxId = 0;
        for (auto& e : items_) if (e->id() > maxId) maxId = e->id();
        nextId_ = maxId + 1;
    }

private:
    std::vector<std::shared_ptr<T>> items_;
    int nextId_ = 1;
};

#endif // REPOSITORY_H
