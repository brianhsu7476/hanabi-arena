// server 行程：只負責規則與溝通，不含任何策略。
// fork + exec 出 n 個 player，各用兩條 pipe 溝通（server 寫 player 的 stdin、讀 player 的 stdout）。
// 每個 player 只會收到：別人的手牌、所有人的動作（含打出 / 棄掉的牌）、誰提示誰什麼；永遠看不到自己的牌。
//
// 用法：./server -n 人數 [-g 局數] [-o 起始局號] [-s 種子] [-p player 路徑] [-v] [-- player 的參數...]
// 洗牌：第 g 局的種子 = s × 1000003 + n × 100000007 + g，所以同一局就是同一副牌。
#include <bits/stdc++.h>
#include <unistd.h>
#include <sys/wait.h>
#include <signal.h>
#include "protocol.hpp"
using namespace std;

static const int COPIES[6] = {0, 3, 2, 2, 2, 1};

struct Player { pid_t pid; FILE* to; FILE* from; };

struct Rules {
    int n, H;
    vector<vector<int>> hands;
    vector<int> deck;
    size_t deckPos = 0;
    int stacks[5] = {0}, hints = 8, strikes = 0, finalTurnsLeft = -1;
    Rules(int n_, uint64_t seed) : n(n_), H(n_ <= 3 ? 5 : 4), hands(n_) {
        for (int c = 0; c < 5; c++) for (int r = 1; r <= 5; r++) for (int k = 0; k < COPIES[r]; k++) deck.push_back(c * 5 + r - 1);
        mt19937_64 rng(seed);
        shuffle(deck.begin(), deck.end(), rng);
    }
    int score() const { int s = 0; for (int c = 0; c < 5; c++) s += stacks[c]; return s; }
    int draw(int p) {   // 回傳抽到的牌，牌堆空了回傳 -1
        if (deckPos >= deck.size()) return -1;
        int id = deck[deckPos++];
        hands[p].insert(hands[p].begin(), id);
        if (deckPos == deck.size()) finalTurnsLeft = n + 1;
        return id;
    }
};

static void sendTo(Player& pl, const string& s) {
    if (fputs(s.c_str(), pl.to) == EOF || fflush(pl.to) == EOF) { fprintf(stderr, "server: 寫給 player 失敗\n"); exit(1); }
}

int main(int argc, char** argv) {
    int n = 5, games = 1, offset = 0, verbose = 0;
    uint64_t seed = 1;
    string playerPath = "./player";
    vector<string> pargs;
    for (int i = 1; i < argc; i++) {
        string a = argv[i];
        if (a == "--") { for (i++; i < argc; i++) pargs.push_back(argv[i]); break; }
        else if (a == "-n" && i + 1 < argc) n = atoi(argv[++i]);
        else if (a == "-g" && i + 1 < argc) games = atoi(argv[++i]);
        else if (a == "-o" && i + 1 < argc) offset = atoi(argv[++i]);
        else if (a == "-s" && i + 1 < argc) seed = strtoull(argv[++i], 0, 10);
        else if (a == "-p" && i + 1 < argc) playerPath = argv[++i];
        else if (a == "-v") verbose = 1;
        else { fprintf(stderr, "用法：%s -n 人數 [-g 局數] [-o 起始局號] [-s 種子] [-p player] [-v] [-- player 參數]\n", argv[0]); return 2; }
    }
    if (n < 2 || n > 5) { fprintf(stderr, "server: 人數要在 2～5\n"); return 2; }
    signal(SIGPIPE, SIG_IGN);

    // ---- 啟動 player 行程 ----
    vector<Player> pl(n);
    for (int p = 0; p < n; p++) {
        int down[2], up[2];   // down：server → player，up：player → server
        if (pipe(down) < 0 || pipe(up) < 0) { perror("pipe"); return 1; }
        pid_t pid = fork();
        if (pid < 0) { perror("fork"); return 1; }
        if (pid == 0) {
            dup2(down[0], STDIN_FILENO); dup2(up[1], STDOUT_FILENO);
            close(down[0]); close(down[1]); close(up[0]); close(up[1]);
            for (int q = 0; q < p; q++) { fclose(pl[q].to); fclose(pl[q].from); }   // 不要繼承別的 player 的 pipe
            vector<char*> av; av.push_back((char*)playerPath.c_str());
            for (auto& s : pargs) av.push_back((char*)s.c_str());
            av.push_back(nullptr);
            execv(playerPath.c_str(), av.data());
            perror("execv"); _exit(127);
        }
        close(down[0]); close(up[1]);
        pl[p] = {pid, fdopen(down[1], "w"), fdopen(up[0], "r")};
    }
    auto bcast = [&](const string& s) { for (auto& x : pl) sendTo(x, s); };
    char buf[256];

    double total = 0; int perfect = 0;
    for (int g = offset; g < offset + games; g++) {
        uint64_t sd = seed * 1000003ULL + (uint64_t)n * 100000007ULL + g;
        Rules R(n, sd);
        for (int p = 0; p < n; p++) { snprintf(buf, sizeof buf, "GAME %d %d %d %zu\n", n, p, R.H, R.deck.size()); sendTo(pl[p], buf); }
        auto drawEvent = [&](int p) {
            int id = R.draw(p);
            if (id < 0) return;
            for (int q = 0; q < n; q++) { snprintf(buf, sizeof buf, "DRAW %d %s\n", p, q == p ? "??" : cardStr(id).c_str()); sendTo(pl[q], buf); }
        };
        for (int p = 0; p < n; p++) for (int k = 0; k < R.H; k++) drawEvent(p);   // 發牌

        int p = 0, t = 0;
        while (true) {
            t++;
            sendTo(pl[p], "TURN\n");
            if (!fgets(buf, sizeof buf, pl[p].from)) { fprintf(stderr, "server: player %d 沒有回應\n", p); return 1; }
            char cmd[16] = {0}; int a = -1; char k[4] = {0}, vs[4] = {0};
            sscanf(buf, "%15s", cmd);
            string c = cmd, ev;
            auto& h = R.hands[p];
            if (c == "PLAY" && sscanf(buf, "%*s %d", &a) == 1 && a >= 0 && a < (int)h.size()) {
                int id = h[a]; h.erase(h.begin() + a);
                bool ok = R.stacks[id / 5] + 1 == id % 5 + 1;
                if (ok) { R.stacks[id / 5]++; if (id % 5 == 4 && R.hints < 8) R.hints++; } else R.strikes++;
                snprintf(buf, sizeof buf, "PLAY %d %d %s %d\n", p, a, cardStr(id).c_str(), ok ? 1 : 0); ev = buf; bcast(ev);
                drawEvent(p);
            } else if (c == "DISCARD" && sscanf(buf, "%*s %d", &a) == 1 && a >= 0 && a < (int)h.size() && R.hints < 8) {
                int id = h[a]; h.erase(h.begin() + a); R.hints++;
                snprintf(buf, sizeof buf, "DISCARD %d %d %s\n", p, a, cardStr(id).c_str()); ev = buf; bcast(ev);
                drawEvent(p);
            } else if (c == "HINT" && sscanf(buf, "%*s %d %3s %3s", &a, k, vs) == 3 && a >= 0 && a < n && a != p && R.hints > 0) {
                int kind = k[0] == 'C' ? 0 : k[0] == 'R' ? 1 : -1, v = kind == 0 ? parseColor(vs) : kind == 1 ? atoi(vs) - 1 : -1;
                if (kind < 0 || v < 0 || v > 4) { fprintf(stderr, "server: player %d 的提示格式不對：%s", p, buf); return 1; }
                string mask; bool any = false;
                for (int id : R.hands[a]) { bool m = (kind == 0 ? id / 5 : id % 5) == v; mask += m ? '1' : '0'; any |= m; }
                if (!any) { fprintf(stderr, "server: player %d 的提示沒有指到任何牌：%s", p, buf); return 1; }
                R.hints--;
                snprintf(buf, sizeof buf, "HINT %d %d %s %s %s\n", p, a, kind == 0 ? "C" : "R", vs, mask.c_str()); ev = buf; bcast(ev);
            } else { fprintf(stderr, "server: player %d 的動作不合法：%s", p, buf); return 1; }
            if (verbose) fprintf(stderr, "[局 %d 回合 %d] %s", g, t, ev.c_str());
            if (R.strikes >= 3 || R.score() == 25) break;
            if (R.finalTurnsLeft >= 0) { R.finalTurnsLeft--; if (R.finalTurnsLeft <= 0) break; }
            p = (p + 1) % n;
        }
        snprintf(buf, sizeof buf, "END %d\n", R.score()); bcast(buf);
        printf("game %d score %d\n", g, R.score()); fflush(stdout);
        total += R.score(); perfect += R.score() == 25;
    }
    bcast("QUIT\n");
    for (auto& x : pl) { fclose(x.to); fclose(x.from); }
    for (auto& x : pl) { int st; waitpid(x.pid, &st, 0); }
    printf("players %d games %d mean %.4f perfect %.2f%%\n", n, games, total / games, 100.0 * perfect / games);
    return 0;
}
