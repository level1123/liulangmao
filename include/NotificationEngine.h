#ifndef NOTIFICATION_ENGINE_H
#define NOTIFICATION_ENGINE_H

#include "Repository.h"
#include "Cat.h"
#include <string>
#include <vector>
#include <ctime>

// ============================================================
// NotificationEngine：智能提醒引擎
// 规则：①库存 <=20% 提醒补粮  ②距上次投喂超过建议间隔提醒巡点
//       ③猫咪健康异常（虚弱/受伤/生病）提醒跟进
// 提醒最多返回 MAX_ALERTS 条，供提醒中心滚动查看
// ============================================================

class NotificationEngine {
public:
    explicit NotificationEngine(const Repository<FeedingPoint>& points)
        : points_(points) {}

    // 上限要能装下全部点位提醒 + 猫咪健康提醒，否则条数被截断会让统计数字和实际不符
    static const int MAX_ALERTS = 40;

    // 生成提醒列表；today 格式 YYYY-MM-DD
    std::vector<std::string> generate(const std::string& today,
                                      const Repository<Cat>& cats) const;

private:
    const Repository<FeedingPoint>& points_;
};

#endif // NOTIFICATION_ENGINE_H
