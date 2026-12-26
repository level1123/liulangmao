#include "AppController.h"
#include "CsvStore.h"
#include <windows.h>
#include <ctime>
#include <iostream>

using namespace std;

AppController::AppController() {
    // 确保数据目录存在
    CreateDirectoryA(dataDir_.c_str(), nullptr);
}

string AppController::todayString() {
    time_t now = time(nullptr);
    tm t;
    localtime_s(&t, &now);
    char buf[16];
    strftime(buf, sizeof(buf), "%Y-%m-%d", &t);
    return string(buf);
}

string AppController::dateTimeString() {
    time_t now = time(nullptr);
    tm t;
    localtime_s(&t, &now);
    char buf[24];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &t);
    return string(buf);
}

void AppController::validateNonEmpty(const string& v, const string& field) {
    if (trim(v).empty())
        throw InvalidInputException(field + " 不能为空");
}

// ---------------- 加载 / 保存 ----------------

void AppController::load() {
    try {
        auto catItems = CsvStore::load<Cat>(catFile(),
            [](const vector<string>& f) {
                auto c = make_shared<Cat>();
                c->fromFields(f);
                return c;
            });
        cats_.loadFrom(catItems);
    } catch (const FileException&) {
        // 首次运行：文件不存在 -> 写入演示数据
        seedDemoData();
        save();
        return;
    }

    try {
        auto pItems = CsvStore::load<FeedingPoint>(pointFile(),
            [](const vector<string>& f) {
                auto p = make_shared<FeedingPoint>();
                p->fromFields(f);
                return p;
            });
        points_.loadFrom(pItems);
    } catch (const FileException&) {
        seedDemoData();
    }

    try {
        auto rItems = CsvStore::load<FeedingRecord>(recordFile(),
            [](const vector<string>& f) {
                auto r = make_shared<FeedingRecord>();
                r->fromFields(f);
                return r;
            });
        records_.loadFrom(rItems);
    } catch (const FileException&) {
        // 忽略，空流水
    }

    if (points_.size() == 0) {
        seedDemoData();
    }
}

void AppController::save() {
    CsvStore::save(catFile(), cats_.all());
    CsvStore::save(pointFile(), points_.all());
    CsvStore::save(recordFile(), records_.all());
}

// ---------------- 业务用例 ----------------

int AppController::addCat(const string& name, const string& furColor,
                          const string& gender, int healthIdx, bool sterilized,
                          const string& foundPlace, const string& volunteer,
                          const string& note) {
    validateNonEmpty(name, "猫咪昵称");
    if (healthIdx < 0 || healthIdx > 3)
        throw InvalidInputException("健康状态取值非法");
    auto c = make_shared<Cat>(0, name, furColor, gender,
                              (Cat::HealthStatus)healthIdx, sterilized,
                              foundPlace, volunteer, note);
    return cats_.add(c);
}

int AppController::addPoint(const string& name, const string& location,
                           const string& foodType, int stockG, int capacityG,
                           int intervalHours, int riskIdx, const string& keeper) {
    validateNonEmpty(name, "点位名称");
    validateNonEmpty(location, "点位位置");
    if (stockG < 0 || stockG > 50000)
        throw InvalidInputException("初始存量须在 0~50000 克之间");
    if (capacityG <= 0 || capacityG > 50000)
        throw InvalidInputException("容器容量须在 1~50000 克之间");
    if (intervalHours <= 0 || intervalHours > 720)
        throw InvalidInputException("投喂间隔须在 1~720 小时之间");
    if (riskIdx < 0 || riskIdx > 2)
        throw InvalidInputException("风险等级取值非法");
    auto p = make_shared<FeedingPoint>(0, name, location, foodType,
                                      stockG, capacityG, intervalHours,
                                      (FeedingPoint::RiskLevel)riskIdx,
                                      keeper, "");
    return points_.add(p);
}

int AppController::feedPoint(int pointId, const string& volunteer, int grams,
                             const string& catRef, const string& note,
                             const string& dateTime) {
    validateNonEmpty(volunteer, "投喂人");
    auto p = points_.get(pointId);           // 找不到 -> OutOfRangeException
    p->feed(grams);                          // 库存不足 -> OutOfRangeException
    p->setLastFeedDate(dateTime.substr(0, 10));

    auto r = make_shared<FeedingRecord>(0, p->id(), p->name(),
                                        volunteer, grams, dateTime,
                                        catRef, note);
    return records_.add(r);
}

void AppController::removeCat(int id) {
    if (!cats_.remove(id))
        throw OutOfRangeException("要删除的猫咪不存在，可能已被移除");
}

void AppController::removePoint(int id) {
    auto p = points_.get(id);
    // 级联删除该点位的流水
    auto& recs = records_.all();
    recs.erase(std::remove_if(recs.begin(), recs.end(),
        [id](const shared_ptr<FeedingRecord>& r) { return r->pointId() == id; }),
        recs.end());
    points_.remove(id);
}

void AppController::removeRecord(int id) {
    if (!records_.remove(id))
        throw OutOfRangeException("要删除的投喂记录不存在");
}

// ---------------- 演示数据 ----------------

void AppController::seedDemoData() {
    cats_.clear();
    points_.clear();
    records_.clear();

    cats_.add(make_shared<Cat>(0, "橘胖", "橘白相间", "公",
        Cat::HEALTHY, true, "3号宿舍楼下", "林小满", "亲人，会翻肚皮"));
    cats_.add(make_shared<Cat>(0, "墨墨", "纯黑", "母",
        Cat::WEAK, false, "图书馆侧门", "周子昂", "胆小，需循序渐进"));
    cats_.add(make_shared<Cat>(0, "三花", "三花色", "母",
        Cat::HEALTHY, true, "食堂后巷", "林小满", "已确认有孕反？待复查"));

    string today = todayString();
    auto p1 = make_shared<FeedingPoint>(0, "3号宿舍楼下", "宿舍区东侧花坛石凳旁",
        "成猫粮", 850, 1000, 24, FeedingPoint::LOW, "林小满", "2026-12-24");
    auto p2 = make_shared<FeedingPoint>(0, "图书馆侧门", "台阶右侧纸箱窝点",
        "幼猫粮", 120, 800, 12, FeedingPoint::MEDIUM, "周子昂", today);
    auto p3 = make_shared<FeedingPoint>(0, "食堂后巷", "垃圾桶旁靠墙",
        "成猫粮", 60, 500, 24, FeedingPoint::HIGH, "陈安乐", "2026-12-20");

    int id1 = points_.add(p1);
    int id2 = points_.add(p2);
    points_.add(p3);

    records_.add(make_shared<FeedingRecord>(0, id1, "3号宿舍楼下",
        "林小满", 150, today + " 08:12", "橘胖", "食欲良好"));
    records_.add(make_shared<FeedingRecord>(0, id2, "图书馆侧门",
        "周子昂", 80, today + " 18:40", "墨墨", "躲在窝里"));
}
