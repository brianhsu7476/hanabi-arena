// 最簡單的範本：只用自己收到的提示，不用任何約定。可以從這裡改起。
// 規則：從 stdin 讀訊息；讀到 TURN 時，往 stdout 印剛好一行動作，再繼續讀。訊息格式見 README.md。
#include <bits/stdc++.h>
using namespace std;

int main() {
    srand(random_device{}());             // 評分時每局都重新啟動，不設種子的話每局會抽到同一串數字
    int n = 0, me = 0, H = 0, D = 0, hints = 8, stacks[5] = {0};
    vector<vector<string>> hand;          // 別人的牌；自己的是 "??"
    vector<array<bool, 10>> can;          // 自己每張牌：前 5 格 = 可能的顏色，後 5 格 = 可能的數字
    const string COL = "RYGBW";
    auto fresh = [] { array<bool, 10> a; a.fill(true); return a; };
    auto playable = [&](const string& c) { return stacks[COL.find(c[0])] == c[1] - '1'; };
    string line;
    while (getline(cin, line)) {
        istringstream in(line); string cmd; in >> cmd;
        if (cmd == "GAME") { in >> n >> me >> H >> D; hand.assign(n, {}); can.clear(); hints = 8; fill(stacks, stacks + 5, 0); }
        else if (cmd == "DRAW") { int p; string c; in >> p >> c; hand[p].insert(hand[p].begin(), c); if (p == me) can.insert(can.begin(), fresh()); }
        else if (cmd == "PLAY" || cmd == "DISCARD") {
            int p, s, ok = 0; string c; in >> p >> s >> c; if (cmd == "PLAY") in >> ok;
            hand[p].erase(hand[p].begin() + s); if (p == me) can.erase(can.begin() + s);
            if (cmd == "DISCARD") hints++;
            else if (ok) { stacks[COL.find(c[0])]++; if (c[1] == '5' && hints < 8) hints++; }
        } else if (cmd == "HINT") {
            int p, t; string k, v, mask; in >> p >> t >> k >> v >> mask; hints--;
            if (t == me) for (size_t i = 0; i < mask.size(); i++) {
                int base = k == "C" ? 0 : 5, x = k == "C" ? (int)COL.find(v[0]) : v[0] - '1';
                for (int j = 0; j < 5; j++) if ((mask[i] == '1') != (j == x)) can[i][base + j] = false;
            }
        } else if (cmd == "TURN") {
            string act;
            for (size_t i = 0; i < can.size() && act.empty(); i++) {      // 確定可以打的就打
                bool ok = true; for (int c = 0; c < 5; c++) for (int r = 0; r < 5; r++) if (can[i][c] && can[i][5 + r] && stacks[c] != r) ok = false;
                if (ok) act = "PLAY " + to_string(i);
            }
            if (act.empty() && hints > 0) for (int d = 1; d < n && act.empty(); d++) {   // 有人有可打的牌就提示（顏色或數字隨機）
                int q = (me + d) % n; for (auto& c : hand[q]) if (playable(c)) { act = "HINT " + to_string(q) + (rand() % 2 ? string(" C ") + c[0] : string(" R ") + c[1]); break; }
            }
            if (act.empty()) act = hints < 8 ? "DISCARD " + to_string(can.size() - 1) : "HINT " + to_string((me + 1) % n) + " R " + hand[(me + 1) % n][0][1];
            cout << act << endl;
        }
    }
}
