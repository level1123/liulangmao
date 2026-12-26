#ifndef STATISTICS_SERVICE_H
#define STATISTICS_SERVICE_H

#include "Repository.h"
#include <string>

// ============================================================
// StatisticsService：统计与报表服务（只读，不修改数据）
// ============================================================

class StatisticsService {
public:
    StatisticsService(const Repository<Cat>& cats,
                      const Repository<FeedingPoint>& points,
                      const Repository<FeedingRecord>& records)
        : cats_(cats), points_(points), records_(records) {}

    int totalCats() const { return (int)cats_.size(); }
    int totalPoints() const { return (int)points_.size(); }
    int totalRecords() const { return (int)records_.size(); }

    // 累计投喂克数
    int totalGrams() const;
    // 需补粮点位数（库存 <= 20%）
    int lowStockPoints() const;
    // 已绝育猫咪数
    int sterilizedCats() const;
    // 最活跃志愿者（投喂次数最多者）
    std::string topVolunteer() const;
    // 今日投喂次数
    int todayRecordCount(const std::string& today) const;

private:
    const Repository<Cat>& cats_;
    const Repository<FeedingPoint>& points_;
    const Repository<FeedingRecord>& records_;
};

#endif // STATISTICS_SERVICE_H
