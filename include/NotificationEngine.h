#ifndef NOTIFICATION_ENGINE_H
#define NOTIFICATION_ENGINE_H

#include "Repository.h"
#include <string>
#include <vector>
#include <ctime>

// ============================================================
// NotificationEngine：智能提醒引擎
// 规则：①库存 <=20% 提醒补粮  ②距上次投喂超过建议间隔提醒巡点
// ============================================================

class NotificationEngine {
public:
    explicit NotificationEngine(const Repository<FeedingPoint>& points)
        : points_(points) {}

    // 生成提醒列表；today 格式 YYYY-MM-DD
    std::vector<std::string> generate(const std::string& today) const;

private:
    const Repository<FeedingPoint>& points_;
};

#endif // NOTIFICATION_ENGINE_H
