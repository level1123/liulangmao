#include "Entity.h"
#include "Exceptions.h"
#include <cctype>
#include <sstream>

using namespace std;

// ---- CSV 转义：字段内含逗号/引号/换行时用双引号包裹，内部引号 doubled ----
string escapeCsv(const string& s) {
    bool needQuote = s.find_first_of(",\"\n\r") != string::npos;
    string out;
    for (char c : s) {
        if (c == '"') { out += "\"\""; }
        else if (c == '\r') {}
        else if (c == '\n') { out += "\\n"; }
        else { out += c; }
    }
    if (needQuote) return "\"" + out + "\"";
    return out;
}

// ---- 按逗号切分，支持双引号包裹与转义引号 ----
vector<string> splitCsv(const string& line) {
    vector<string> fields;
    string cur;
    bool inQuote = false;
    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (inQuote) {
            if (c == '"') {
                if (i + 1 < line.size() && line[i + 1] == '"') { cur += '"'; ++i; }
                else inQuote = false;
            } else cur += c;
        } else {
            if (c == '"') inQuote = true;
            else if (c == ',') { fields.push_back(cur); cur.clear(); }
            else cur += c;
        }
    }
    fields.push_back(cur);
    return fields;
}

string trim(const string& s) {
    size_t b = s.find_first_not_of(" \t\r\n");
    if (b == string::npos) return "";
    size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

bool toInt(const string& s, int& out) {
    string t = trim(s);
    if (t.empty()) return false;
    try {
        size_t pos = 0;
        out = stoi(t, &pos);
        return pos == t.size();
    } catch (...) { return false; }
}

bool toDouble(const string& s, double& out) {
    string t = trim(s);
    if (t.empty()) return false;
    try {
        size_t pos = 0;
        out = stod(t, &pos);
        return pos == t.size();
    } catch (...) { return false; }
}
