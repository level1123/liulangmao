#ifndef FEEDING_RECORD_H
#define FEEDING_RECORD_H

#include "Entity.h"
#include <string>

// ============================================================
// FeedingRecord：投喂流水记录实体（继承 Entity）
// ============================================================

class FeedingRecord : public Entity {
public:
    FeedingRecord();
    FeedingRecord(int id, int pointId, std::string pointName,
                  std::string volunteer, int grams, std::string dateTime,
                  std::string catRef, std::string note);

    std::vector<std::string> toFields() const override;
    void fromFields(const std::vector<std::string>& fields) override;
    std::string displayName() const override;
    std::string typeName() const override { return "投喂记录"; }

    // ---- 访问器 ----
    int pointId() const { return pointId_; }
    const std::string& pointName() const { return pointName_; }
    const std::string& volunteer() const { return volunteer_; }
    int grams() const { return grams_; }
    const std::string& dateTime() const { return dateTime_; }
    const std::string& catRef() const { return catRef_; }
    const std::string& note() const { return note_; }

    void setPointId(int v) { pointId_ = v; }
    void setPointName(const std::string& v) { pointName_ = v; }
    void setVolunteer(const std::string& v) { volunteer_ = v; }
    void setGrams(int v) { grams_ = v; }
    void setDateTime(const std::string& v) { dateTime_ = v; }
    void setCatRef(const std::string& v) { catRef_ = v; }
    void setNote(const std::string& v) { note_ = v; }

private:
    int pointId_ = 0;             // 关联点位 id
    std::string pointName_;       // 冗余存点位名，便于列表展示
    std::string volunteer_;       // 投喂人
    int grams_ = 0;               // 投喂克数
    std::string dateTime_;        // 时间 YYYY-MM-DD HH:MM
    std::string catRef_;          // 见到的猫（昵称，可空）
    std::string note_;            // 备注
};

#endif // FEEDING_RECORD_H
