#include "FeedingPoint.h"
#include "Exceptions.h"

using namespace std;

FeedingPoint::FeedingPoint()
    : Entity(0), stockG_(0), capacityG_(1000), intervalHours_(24), risk_(LOW) {}

FeedingPoint::FeedingPoint(int id, string name, string location,
                           string foodType, int stockG, int capacityG,
                           int intervalHours, RiskLevel risk, string keeper,
                           string lastFeedDate)
    : Entity(id), name_(move(name)), location_(move(location)),
      foodType_(move(foodType)), stockG_(stockG), capacityG_(capacityG),
      intervalHours_(intervalHours), risk_(risk),
      keeper_(move(keeper)), lastFeedDate_(move(lastFeedDate)) {}

vector<string> FeedingPoint::toFields() const {
    return {
        to_string(id_), name_, location_, foodType_,
        to_string(stockG_), to_string(capacityG_),
        to_string(intervalHours_), to_string((int)risk_),
        keeper_, lastFeedDate_
    };
}

void FeedingPoint::fromFields(const vector<string>& f) {
    if (f.size() < 10)
        throw InvalidInputException("点位记录字段数量不足（需要10个字段，实际" + to_string(f.size()) + "个）");
    int hid = 0;
    if (!toInt(f[0], hid)) throw InvalidInputException("点位 id 非法：" + f[0]);
    id_ = hid;
    name_     = trim(f[1]);
    location_ = trim(f[2]);
    foodType_ = trim(f[3]);
    if (!toInt(f[4], stockG_) || stockG_ < 0)
        throw InvalidInputException("存量克数非法：" + f[4]);
    if (!toInt(f[5], capacityG_) || capacityG_ <= 0)
        throw InvalidInputException("容量克数非法：" + f[5]);
    if (!toInt(f[6], intervalHours_) || intervalHours_ <= 0 || intervalHours_ > 720)
        throw InvalidInputException("投喂间隔非法：" + f[6]);
    int r = 0;
    if (!toInt(f[7], r) || r < 0 || r > 2)
        throw InvalidInputException("风险等级非法：" + f[7]);
    risk_ = (RiskLevel)r;
    keeper_       = trim(f[8]);
    lastFeedDate_ = trim(f[9]);
}

string FeedingPoint::displayName() const {
    return name_ + "｜" + location_
         + "｜库存 " + to_string(stockG_) + "/" + to_string(capacityG_) + "g"
         + "｜" + riskText(risk_);
}

int FeedingPoint::stockPercent() const {
    if (capacityG_ <= 0) return 0;
    int pct = stockG_ * 100 / capacityG_;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    return pct;
}

void FeedingPoint::feed(int grams) {
    if (grams <= 0)
        throw InvalidInputException("投喂克数必须为正数");
    if (grams > stockG_)
        throw OutOfRangeException("点位「" + name_ + "」库存不足：当前 "
            + to_string(stockG_) + "g，无法投喂 " + to_string(grams) + "g");
    stockG_ -= grams;
}

const char* FeedingPoint::riskText(RiskLevel r) {
    switch (r) {
        case LOW:    return "低风险";
        case MEDIUM: return "中风险";
        case HIGH:   return "高风险";
    }
    return "未知";
}
