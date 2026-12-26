#ifndef CAT_H
#define CAT_H

#include "Entity.h"
#include <string>

// ============================================================
// Cat：流浪猫档案实体（继承 Entity，多态实现序列化契约）
// ============================================================

class Cat : public Entity {
public:
    enum HealthStatus { HEALTHY = 0, WEAK = 1, INJURED = 2, SICK = 3 };
    enum SettleStatus { FREE = 0, STERILIZED = 1, ADOPTED = 2 };

    Cat();
    Cat(int id, std::string name, std::string furColor, std::string gender,
        HealthStatus health, bool sterilized, std::string foundPlace,
        std::string volunteer, std::string note);

    std::vector<std::string> toFields() const override;
    void fromFields(const std::vector<std::string>& fields) override;
    std::string displayName() const override;
    std::string typeName() const override { return "猫咪"; }

    // ---- 业务字段访问器 ----
    const std::string& name() const { return name_; }
    const std::string& furColor() const { return furColor_; }
    const std::string& gender() const { return gender_; }
    HealthStatus health() const { return health_; }
    bool sterilized() const { return sterilized_; }
    const std::string& foundPlace() const { return foundPlace_; }
    const std::string& volunteer() const { return volunteer_; }
    const std::string& note() const { return note_; }

    void setName(const std::string& v) { name_ = v; }
    void setFurColor(const std::string& v) { furColor_ = v; }
    void setGender(const std::string& v) { gender_ = v; }
    void setHealth(HealthStatus h) { health_ = h; }
    void setSterilized(bool s) { sterilized_ = s; }
    void setFoundPlace(const std::string& v) { foundPlace_ = v; }
    void setVolunteer(const std::string& v) { volunteer_ = v; }
    void setNote(const std::string& v) { note_ = v; }

    static const char* healthText(HealthStatus s);
    static const char* settleText(bool sterilized);

private:
    std::string name_;        // 昵称
    std::string furColor_;    // 毛色特征
    std::string gender_;      // 性别：公/母/未知
    HealthStatus health_;     // 健康状态
    bool sterilized_;         // 是否已绝育（TNR）
    std::string foundPlace_;  // 发现地点
    std::string volunteer_;   // 负责志愿者
    std::string note_;        // 备注（性格、亲人程度等）
};

#endif // CAT_H
