#include "Cat.h"
#include "Exceptions.h"

using namespace std;

Cat::Cat() : Entity(0), health_(HEALTHY), sterilized_(false) {}

Cat::Cat(int id, string name, string furColor, string gender,
         HealthStatus health, bool sterilized, string foundPlace,
         string volunteer, string note)
    : Entity(id), name_(move(name)), furColor_(move(furColor)),
      gender_(move(gender)), health_(health), sterilized_(sterilized),
      foundPlace_(move(foundPlace)), volunteer_(move(volunteer)),
      note_(move(note)) {}

vector<string> Cat::toFields() const {
    return {
        to_string(id_),
        name_, furColor_, gender_,
        to_string((int)health_),
        sterilized_ ? "1" : "0",
        foundPlace_, volunteer_, note_
    };
}

void Cat::fromFields(const vector<string>& f) {
    if (f.size() < 9)
        throw InvalidInputException("猫咪记录字段数量不足（需要9个字段，实际" + to_string(f.size()) + "个）");
    int hid = 0;
    if (!toInt(f[0], hid)) throw InvalidInputException("猫咪 id 非法：" + f[0]);
    id_ = hid;
    name_      = trim(f[1]);
    furColor_  = trim(f[2]);
    gender_    = trim(f[3]);
    int h = 0;
    if (!toInt(f[4], h) || h < 0 || h > 3)
        throw InvalidInputException("猫咪健康状态非法：" + f[4]);
    health_ = (HealthStatus)h;
    int s = 0;
    toInt(f[5], s);
    sterilized_ = (s != 0);
    foundPlace_ = trim(f[6]);
    volunteer_  = trim(f[7]);
    note_       = trim(f[8]);
}

string Cat::displayName() const {
    return name_ + "（" + furColor_ + "·" + gender_ + "）"
         + "[" + healthText(health_) + (sterilized_ ? "·已绝育" : "") + "]";
}

const char* Cat::healthText(HealthStatus s) {
    switch (s) {
        case HEALTHY: return "健康";
        case WEAK:    return "体弱";
        case INJURED: return "受伤";
        case SICK:    return "生病";
    }
    return "未知";
}

const char* Cat::settleText(bool sterilized) {
    return sterilized ? "已绝育" : "未绝育";
}
