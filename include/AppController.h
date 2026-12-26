#ifndef APP_CONTROLLER_H
#define APP_CONTROLLER_H

#include "Repository.h"
#include "StatisticsService.h"
#include "NotificationEngine.h"
#include "Exceptions.h"
#include <string>

// ============================================================
// AppController：应用门面（Facade）
// 统一持有三大仓储 + 两个服务，负责：
//   启动加载（文件不存在则建演示数据）、退出保存、
//   业务用例（登记猫咪/新增点位/执行投喂/删除实体）
// ============================================================

class AppController {
public:
    AppController();

    // ---- 生命周期 ----
    void load();   // 从 CSV 加载；首次运行写入演示数据
    void save();   // 保存全部仓储到 CSV

    // ---- 业务用例（全部可能抛 AppException 体系异常）----
    int  addCat(const std::string& name, const std::string& furColor,
                const std::string& gender, int healthIdx, bool sterilized,
                const std::string& foundPlace, const std::string& volunteer,
                const std::string& note);

    int  addPoint(const std::string& name, const std::string& location,
                  const std::string& foodType, int stockG, int capacityG,
                  int intervalHours, int riskIdx, const std::string& keeper);

    // 执行一次投喂：扣库存 + 写流水 + 更新点位最近投喂日期
    int  feedPoint(int pointId, const std::string& volunteer, int grams,
                   const std::string& catRef, const std::string& note,
                   const std::string& dateTime);

    void removeCat(int id);
    void removePoint(int id);   // 同时删除该点位的全部投喂流水
    void removeRecord(int id);

    // ---- 只读访问 ----
    Repository<Cat>& cats()   { return cats_; }
    Repository<FeedingPoint>& points() { return points_; }
    Repository<FeedingRecord>& records(){ return records_; }

    StatisticsService statistics() const {
        return StatisticsService(cats_, points_, records_);
    }
    NotificationEngine notifications() const {
        return NotificationEngine(points_);
    }

    static std::string todayString();      // YYYY-MM-DD
    static std::string dateTimeString();    // YYYY-MM-DD HH:MM

private:
    Repository<Cat> cats_;
    Repository<FeedingPoint> points_;
    Repository<FeedingRecord> records_;

    std::string dataDir_ = "data";
    std::string catFile()     const { return dataDir_ + "/cats.csv"; }
    std::string pointFile()   const { return dataDir_ + "/points.csv"; }
    std::string recordFile()  const { return dataDir_ + "/records.csv"; }

    void seedDemoData();
    static void validateNonEmpty(const std::string& v, const std::string& field);
};

#endif // APP_CONTROLLER_H
