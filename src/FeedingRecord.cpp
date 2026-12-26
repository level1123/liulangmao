#include "FeedingRecord.h"
#include "Exceptions.h"

using namespace std;

FeedingRecord::FeedingRecord() : Entity(0), pointId_(0), grams_(0) {}

FeedingRecord::FeedingRecord(int id, int pointId, string pointName,
                             string volunteer, int grams, string dateTime,
                             string catRef, string note)
    : Entity(id), pointId_(pointId), pointName_(move(pointName)),
      volunteer_(move(volunteer)), grams_(grams),
      dateTime_(move(dateTime)), catRef_(move(catRef)), note_(move(note)) {}

vector<string> FeedingRecord::toFields() const {
    return {
        to_string(id_), to_string(pointId_), pointName_,
        volunteer_, to_string(grams_), dateTime_, catRef_, note_
    };
}

void FeedingRecord::fromFields(const vector<string>& f) {
    if (f.size() < 8)
        throw InvalidInputException("投喂记录字段数量不足（需要8个字段，实际" + to_string(f.size()) + "个）");
    int hid = 0;
    if (!toInt(f[0], hid)) throw InvalidInputException("记录 id 非法：" + f[0]);
    id_ = hid;
    if (!toInt(f[1], pointId_)) throw InvalidInputException("关联点位 id 非法：" + f[1]);
    pointName_ = trim(f[2]);
    volunteer_ = trim(f[3]);
    if (!toInt(f[4], grams_) || grams_ < 0 || grams_ > 5000)
        throw InvalidInputException("投喂克数非法：" + f[4]);
    dateTime_ = trim(f[5]);
    catRef_   = trim(f[6]);
    note_     = trim(f[7]);
}

string FeedingRecord::displayName() const {
    return dateTime_ + "｜" + pointName_ + "｜" + volunteer_
         + " 投喂 " + to_string(grams_) + "g"
         + (catRef_.empty() ? "" : "｜见到：" + catRef_);
}
