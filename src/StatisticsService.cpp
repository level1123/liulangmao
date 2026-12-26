#include "StatisticsService.h"
#include <map>
#include <string>

using namespace std;

int StatisticsService::totalGrams() const {
    int sum = 0;
    for (const auto& r : records_.all()) sum += r->grams();
    return sum;
}

int StatisticsService::lowStockPoints() const {
    int n = 0;
    for (const auto& p : points_.all())
        if (p->needsRefill()) ++n;
    return n;
}

int StatisticsService::sterilizedCats() const {
    int n = 0;
    for (const auto& c : cats_.all())
        if (c->sterilized()) ++n;
    return n;
}

string StatisticsService::topVolunteer() const {
    map<string, int> cnt;
    for (const auto& r : records_.all()) {
        string v = r->volunteer();
        if (!v.empty()) cnt[v]++;
    }
    string best;
    int bestN = 0;
    for (const auto& kv : cnt)
        if (kv.second > bestN) { bestN = kv.second; best = kv.first; }
    if (best.empty()) return "暂无";
    return best + "（" + to_string(bestN) + "次）";
}

int StatisticsService::todayRecordCount(const string& today) const {
    int n = 0;
    for (const auto& r : records_.all())
        if (r->dateTime().size() >= 10 && r->dateTime().substr(0, 10) == today)
            ++n;
    return n;
}
