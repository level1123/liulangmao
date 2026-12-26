#ifndef FEEDING_POINT_H
#define FEEDING_POINT_H

#include "Entity.h"
#include <string>

// ============================================================
// FeedingPoint：投喂点位实体（系统核心对象）
// ============================================================

class FeedingPoint : public Entity {
public:
    enum RiskLevel { LOW = 0, MEDIUM = 1, HIGH = 2 };

    FeedingPoint();
    FeedingPoint(int id, std::string name, std::string location,
                 std::string foodType, int stockG, int capacityG,
                 int intervalHours, RiskLevel risk, std::string keeper,
                 std::string lastFeedDate);

    std::vector<std::string> toFields() const override;
    void fromFields(const std::vector<std::string>& fields) override;
    std::string displayName() const override;
    std::string typeName() const override { return "点位"; }

    // ---- 业务方法 ----
    bool needsRefill() const { return stockG_ <= capacityG_ * 0.2; } // 库存低于 20% 需补粮
    int  stockPercent() const;                                        // 剩余百分比 0-100
    void feed(int grams);                                              // 投喂（扣减库存，越界抛异常）

    // ---- 访问器 ----
    const std::string& name() const { return name_; }
    const std::string& location() const { return location_; }
    const std::string& foodType() const { return foodType_; }
    int  stockG() const { return stockG_; }
    int  capacityG() const { return capacityG_; }
    int  intervalHours() const { return intervalHours_; }
    RiskLevel risk() const { return risk_; }
    const std::string& keeper() const { return keeper_; }
    const std::string& lastFeedDate() const { return lastFeedDate_; }

    void setName(const std::string& v) { name_ = v; }
    void setLocation(const std::string& v) { location_ = v; }
    void setFoodType(const std::string& v) { foodType_ = v; }
    void setStockG(int v) { stockG_ = v; }
    void setCapacityG(int v) { capacityG_ = v; }
    void setIntervalHours(int v) { intervalHours_ = v; }
    void setRisk(RiskLevel r) { risk_ = r; }
    void setKeeper(const std::string& v) { keeper_ = v; }
    void setLastFeedDate(const std::string& v) { lastFeedDate_ = v; }

    static const char* riskText(RiskLevel r);

private:
    std::string name_;         // 点位名，如 "3号宿舍楼下"
    std::string location_;     // 详细位置/坐标描述
    std::string foodType_;     // 猫粮类型：成猫粮/幼猫粮/罐头/冻干
    int stockG_      = 0;      // 当前存量（克）
    int capacityG_   = 1000;   // 容器容量（克）
    int intervalHours_ = 24;    // 建议投喂间隔（小时）
    RiskLevel risk_  = LOW;    // 风险等级（人流/天敌/道路）
    std::string keeper_;       // 负责志愿者
    std::string lastFeedDate_; // 最近投喂日期 YYYY-MM-DD
};

#endif // FEEDING_POINT_H
