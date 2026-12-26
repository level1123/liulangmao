#include "NotificationEngine.h"
#include <ctime>
#include <sstream>

using namespace std;

// 把 YYYY-MM-DD 转成 epoch 天，便于比较间隔
static int daysSinceEpoch(const string& date) {
    if (date.size() < 10) return 0;
    int y = 0, m = 0, d = 0;
    try {
        y = stoi(date.substr(0, 4));
        m = stoi(date.substr(5, 2));
        d = stoi(date.substr(8, 2));
    } catch (...) { return 0; }
    std::tm t = {};
    t.tm_year = y - 1900;
    t.tm_mon  = m - 1;
    t.tm_mday = d;
    return (int)std::mktime(&t) / 86400;
}

vector<string> NotificationEngine::generate(const string& today,
                                            const Repository<Cat>& cats) const {
    vector<string> msgs;
    int todayDays = daysSinceEpoch(today);

    for (const auto& p : points_.all()) {
        // 规则①：低库存
        if (p->needsRefill()) {
            msgs.push_back("💧 点位「" + p->name() + "」库存仅 "
                + to_string(p->stockG()) + "g（≤20%），请尽快补粮！");
        }
        // 规则②：距上次投喂超过建议间隔（按天粗算）
        if (!p->lastFeedDate().empty() && todayDays > 0) {
            int gapDays = todayDays - daysSinceEpoch(p->lastFeedDate());
            int intervalDays = p->intervalHours() / 24;
            if (intervalDays < 1) intervalDays = 1;
            if (gapDays >= intervalDays) {
                msgs.push_back("⏰ 点位「" + p->name() + "」已 "
                    + to_string(gapDays) + " 天未投喂（建议 "
                    + to_string(intervalDays) + " 天/次），请安排巡点。");
            }
        }
    }
    // 规则③：猫咪健康异常（虚弱/受伤/生病）提醒跟进
    for (const auto& c : cats.all()) {
        if (c->health() == Cat::HEALTHY) continue;
        msgs.push_back("🩺 猫咪「" + c->name() + "」目前" + Cat::healthText(c->health())
            + "，负责志愿者 " + c->volunteer() + "，请及时跟进。");
    }
    if (msgs.empty())
        msgs.push_back("✅ 一切正常：所有点位库存充足、投喂及时，谢谢爱心志愿者们！");
    if ((int)msgs.size() > MAX_ALERTS) msgs.resize(MAX_ALERTS);
    return msgs;
}
