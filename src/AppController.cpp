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

    // ---- 8 只猫咪档案 ----
    cats_.add(make_shared<Cat>(0, "橘胖", "橘白相间", "公",
        Cat::HEALTHY, true, "3号宿舍楼下", "林小满", "亲人，会翻肚皮，虎斑加白"));
    cats_.add(make_shared<Cat>(0, "墨墨", "深灰短毛", "母",
        Cat::WEAK, false, "图书馆侧门", "周子昂", "胆小，需循序渐进，毛色偏深的灰猫"));
    cats_.add(make_shared<Cat>(0, "三花", "三花色", "母",
        Cat::HEALTHY, true, "食堂后巷", "林小满", "已绝育，亲人，三花母猫"));
    cats_.add(make_shared<Cat>(0, "大橘", "橘色虎斑", "公",
        Cat::HEALTHY, false, "一教楼前草坪", "周子昂", "体型壮硕，橘猫"));
    cats_.add(make_shared<Cat>(0, "小白", "纯白长毛", "母",
        Cat::INJURED, false, "女生宿舍区", "陈安乐", "左前爪受伤已包扎，临清狮子猫"));
    cats_.add(make_shared<Cat>(0, "狸花", "狸花纹", "公",
        Cat::HEALTHY, true, "二教走廊", "林小满", "机警，中华田园狸花猫"));
    cats_.add(make_shared<Cat>(0, "咪咪", "灰白双色", "母",
        Cat::SICK, false, "操场看台", "陈安乐", "感冒流涕，已喂药，英短串"));
    cats_.add(make_shared<Cat>(0, "小虎", "虎斑加白", "公",
        Cat::HEALTHY, false, "图书馆后门", "周子昂", "年轻公猫，活泼，美短串"));

    // ---- 8 个投喂点位 ----
    string today = todayString();
    auto p1 = make_shared<FeedingPoint>(0, "3号宿舍楼下", "宿舍区东侧花坛石凳旁",
        "成猫粮", 850, 1000, 24, FeedingPoint::LOW, "林小满", "2026-12-24");
    auto p2 = make_shared<FeedingPoint>(0, "图书馆侧门", "台阶右侧纸箱窝点",
        "幼猫粮", 120, 800, 12, FeedingPoint::MEDIUM, "周子昂", today);
    auto p3 = make_shared<FeedingPoint>(0, "食堂后巷", "垃圾桶旁靠墙",
        "成猫粮", 60, 500, 24, FeedingPoint::HIGH, "陈安乐", "2026-12-20");
    auto p4 = make_shared<FeedingPoint>(0, "一教楼前", "草坪边长椅下",
        "成猫粮", 600, 1000, 24, FeedingPoint::LOW, "周子昂", today);
    auto p5 = make_shared<FeedingPoint>(0, "女生宿舍区", "10栋门口花台",
        "幼猫粮", 350, 600, 12, FeedingPoint::MEDIUM, "陈安乐", "2026-12-25");
    auto p6 = make_shared<FeedingPoint>(0, "二教走廊", "走廊转角猫窝",
        "成猫粮", 480, 800, 48, FeedingPoint::LOW, "林小满", "2026-12-23");
    auto p7 = make_shared<FeedingPoint>(0, "操场看台", "北看台第二排",
        "冻干零食", 80, 300, 24, FeedingPoint::MEDIUM, "陈安乐", today);
    auto p8 = make_shared<FeedingPoint>(0, "图书馆后门", "后勤仓库旁",
        "成猫粮", 220, 800, 24, FeedingPoint::LOW, "周子昂", "2026-12-22");
    // ---- 地图版新增的 3 个点位（点位列表 / 仪表盘 / 提醒中心同步生效）----
    auto p9 = make_shared<FeedingPoint>(0, "东门草坪", "保安亭旁灌木丛下",
        "成猫粮", 320, 800, 24, FeedingPoint::MEDIUM, "陈安乐", "2026-12-25");
    auto p10 = make_shared<FeedingPoint>(0, "教工食堂旁", "空调外机下的纸箱窝",
        "幼猫粮", 90, 400, 12, FeedingPoint::HIGH, "周子昂", "2026-12-21");
    auto p11 = make_shared<FeedingPoint>(0, "南区快递站", "快递架后方角落",
        "成猫粮", 540, 1000, 24, FeedingPoint::LOW, "林小满", today);

    int id1 = points_.add(p1);
    int id2 = points_.add(p2);
    int id3 = points_.add(p3);
    int id4 = points_.add(p4);
    int id5 = points_.add(p5);
    int id6 = points_.add(p6);
    int id7 = points_.add(p7);
    int id8 = points_.add(p8);
    int id9  = points_.add(p9);
    int id10 = points_.add(p10);
    int id11 = points_.add(p11);

    // ---- 30 条投喂记录 ----
    records_.add(make_shared<FeedingRecord>(0, id1, "3号宿舍楼下",
        "林小满", 150, today + " 08:12", "橘胖", "食欲良好"));
    records_.add(make_shared<FeedingRecord>(0, id2, "图书馆侧门",
        "周子昂", 80, today + " 18:40", "墨墨", "躲在窝里"));
    records_.add(make_shared<FeedingRecord>(0, id4, "一教楼前",
        "周子昂", 200, today + " 07:30", "大橘", "吃了很多"));
    records_.add(make_shared<FeedingRecord>(0, id7, "操场看台",
        "陈安乐", 50, today + " 17:20", "咪咪", "精神好转"));
    records_.add(make_shared<FeedingRecord>(0, id1, "3号宿舍楼下",
        "林小满", 120, "2026-12-25 19:00", "橘胖", "带了罐头"));
    records_.add(make_shared<FeedingRecord>(0, id3, "食堂后巷",
        "陈安乐", 100, "2026-12-25 12:30", "三花", "三花怀孕需加强营养"));
    records_.add(make_shared<FeedingRecord>(0, id5, "女生宿舍区",
        "陈安乐", 90, "2026-12-25 18:00", "小白", "伤口换药"));
    records_.add(make_shared<FeedingRecord>(0, id6, "二教走廊",
        "林小满", 150, "2026-12-24 12:00", "狸花", "狸花很警惕"));
    records_.add(make_shared<FeedingRecord>(0, id8, "图书馆后门",
        "周子昂", 100, "2026-12-24 18:30", "小虎", "小虎活泼好动"));
    records_.add(make_shared<FeedingRecord>(0, id2, "图书馆侧门",
        "周子昂", 80, "2026-12-24 19:00", "墨墨", "墨墨开始亲人了"));
    records_.add(make_shared<FeedingRecord>(0, id4, "一教楼前",
        "林小满", 180, "2026-12-23 08:00", "大橘", "大橘带了朋友来"));
    records_.add(make_shared<FeedingRecord>(0, id7, "操场看台",
        "陈安乐", 60, "2026-12-23 17:00", "咪咪", "咪咪还在咳嗽"));
    records_.add(make_shared<FeedingRecord>(0, id1, "3号宿舍楼下",
        "林小满", 150, "2026-12-22 08:00", "橘胖", "常规投喂"));
    records_.add(make_shared<FeedingRecord>(0, id3, "食堂后巷",
        "陈安乐", 100, "2026-12-22 12:00", "三花", "常规投喂"));
    records_.add(make_shared<FeedingRecord>(0, id6, "二教走廊",
        "林小满", 150, "2026-12-21 12:00", "狸花", "常规投喂"));
    records_.add(make_shared<FeedingRecord>(0, id2, "图书馆侧门",
        "周子昂", 75, today + " 12:20", "墨墨", "中午巡点"));
    records_.add(make_shared<FeedingRecord>(0, id5, "女生宿舍区",
        "陈安乐", 90, today + " 12:05", "小白", "伤口已结痂"));
    records_.add(make_shared<FeedingRecord>(0, id6, "二教走廊",
        "林小满", 150, "2026-12-25 12:10", "狸花", "狸花愿意靠近了"));
    records_.add(make_shared<FeedingRecord>(0, id4, "一教楼前",
        "周子昂", 190, "2026-12-25 07:40", "大橘", "大橘守着饭盆"));
    records_.add(make_shared<FeedingRecord>(0, id8, "图书馆后门",
        "周子昂", 95, "2026-12-23 18:20", "小虎", "顺路巡点"));
    records_.add(make_shared<FeedingRecord>(0, id1, "3号宿舍楼下",
        "林小满", 160, "2026-12-23 19:10", "橘胖", "加了营养膏"));
    records_.add(make_shared<FeedingRecord>(0, id7, "操场看台",
        "陈安乐", 55, "2026-12-22 17:30", "咪咪", "咳嗽减轻"));
    records_.add(make_shared<FeedingRecord>(0, id5, "女生宿舍区",
        "陈安乐", 85, "2026-12-22 18:10", "小白", "常规投喂"));
    records_.add(make_shared<FeedingRecord>(0, id2, "图书馆侧门",
        "周子昂", 70, "2026-12-21 19:05", "墨墨", "雨天巡点"));
    records_.add(make_shared<FeedingRecord>(0, id6, "二教走廊",
        "林小满", 140, "2026-12-20 12:15", "狸花", "常规投喂"));
    records_.add(make_shared<FeedingRecord>(0, id1, "3号宿舍楼下",
        "林小满", 150, "2026-12-20 08:10", "橘胖", "常规投喂"));
    records_.add(make_shared<FeedingRecord>(0, id4, "一教楼前",
        "周子昂", 180, "2026-12-19 07:45", "大橘", "常规投喂"));
    records_.add(make_shared<FeedingRecord>(0, id8, "图书馆后门",
        "周子昂", 90, "2026-12-19 18:25", "小虎", "常规投喂"));
    records_.add(make_shared<FeedingRecord>(0, id7, "操场看台",
        "陈安乐", 60, "2026-12-18 17:15", "咪咪", "精神不错"));
    records_.add(make_shared<FeedingRecord>(0, id5, "女生宿舍区",
        "陈安乐", 80, "2026-12-17 18:20", "小白", "常规投喂"));

    // ---- 新增 3 个点位的投喂记录 ----
    records_.add(make_shared<FeedingRecord>(0, id9, "东门草坪",
        "陈安乐", 120, today + " 07:50", "大橘", "草坪上晒太阳"));
    records_.add(make_shared<FeedingRecord>(0, id10, "教工食堂旁",
        "周子昂", 60, "2026-12-25 12:40", "墨墨", "两只幼猫在窝里"));
    records_.add(make_shared<FeedingRecord>(0, id11, "南区快递站",
        "林小满", 150, today + " 08:30", "小虎", "快递架后很安静"));
    records_.add(make_shared<FeedingRecord>(0, id9, "东门草坪",
        "陈安乐", 100, "2026-12-24 18:10", "大橘", "常规投喂"));
    records_.add(make_shared<FeedingRecord>(0, id10, "教工食堂旁",
        "周子昂", 50, "2026-12-23 12:20", "墨墨", "加了羊奶粉"));
    records_.add(make_shared<FeedingRecord>(0, id11, "南区快递站",
        "林小满", 140, "2026-12-23 18:40", "小虎", "顺路巡点"));
    records_.add(make_shared<FeedingRecord>(0, id9, "东门草坪",
        "陈安乐", 110, "2026-12-21 18:00", "大橘", "常规投喂"));
    records_.add(make_shared<FeedingRecord>(0, id10, "教工食堂旁",
        "周子昂", 40, "2026-12-21 12:30", "墨墨", "幼猫胃口好"));
    records_.add(make_shared<FeedingRecord>(0, id11, "南区快递站",
        "林小满", 130, "2026-12-20 18:30", "小虎", "常规投喂"));
}
