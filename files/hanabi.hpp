// 花火策略擂台。你只要寫一個函式：
//
//     #include "hanabi.hpp"
//     Action decide(const Game& g) { ... }
//
// 輪到你的時候會呼叫它，g 是你看得到的一切，回傳你要做的動作：
//     playCard(i)      打出自己的第 i 張牌
//     discardCard(i)   棄掉自己的第 i 張牌
//     hintColor(p, c)  提示玩家 p 顏色 c（RED YELLOW GREEN BLUE WHITE，也就是 0～4）
//     hintRank(p, r)   提示玩家 p 數字 r（1～5）
//
// 在自己電腦上：g++ -O2 -std=c++20 my.cpp -o my && ./my
//     ./my             2～5 人各 100 局的平均
//     ./my 3 500       3 人局 500 局
//     ./my 3 1 -v      看一局的每一步（可以再加 -s 種子，換一批牌）
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
#include <unistd.h>

enum Color { RED, YELLOW, GREEN, BLUE, WHITE };

// 固定容量的陣列，用法像 vector（size、[]、for、push_back、insert、erase…），但複製時不用配置記憶體
template <class T, int N> struct List {
    T a[N]{}; int n = 0;
    int size() const { return n; }
    bool empty() const { return n == 0; }
    T& operator[](int i) { return a[i]; }
    const T& operator[](int i) const { return a[i]; }
    T* begin() { return a; }
    T* end() { return a + n; }
    const T* begin() const { return a; }
    const T* end() const { return a + n; }
    T& back() { return a[n - 1]; }
    const T& back() const { return a[n - 1]; }
    void push_back(const T& x) { a[n++] = x; }
    void pop_back() { n--; }
    void clear() { n = 0; }
    void resize(int k) { n = k; }
    void insert(T* p, const T& x) { T y = x; for (T* q = a + n; q > p; q--) *q = q[-1]; *p = y; n++; }
    void erase(T* p) { for (n--; p < a + n; p++) *p = p[1]; }
    bool operator==(const List& o) const { return std::equal(begin(), end(), o.begin(), o.end()); }
};

// 一組牌可以用一個整數表示：第 c*5+r-1 個位元代表顏色 c、數字 r
inline int bit(int c, int r) { return 1 << (c * 5 + r - 1); }

struct Card {
    int color = -1, rank = 0;          // 顏色 0～4、數字 1～5。自己的牌看不到，是 -1 和 0
    int id = 0;                        // 這局的第幾張被抽到的牌（從 0 算），牌移動位置後 id 不變
    int hintMask = (1 << 25) - 1;      // 只看大家聽到的提示，可能是哪些牌（位元意思見 bit）
    bool hinted = false;               // 有沒有被提示指到過
    bool maybe(int c, int r) const { return hintMask & bit(c, r); }        // 只看提示，可不可能是這張牌
    bool maybeColor(int c) const { return hintMask & (31 << (c * 5)); }    // 可不可能是這個顏色
    bool maybeRank(int r) const { return hintMask & (0x108421 << (r - 1)); }   // 可不可能是這個數字
    bool knowsColor() const { return hintMask < (32 << (__builtin_ctz(hintMask) / 5 * 5)); }   // 持有人知不知道顏色
    bool knowsRank() const { return !(hintMask & ~(0x108421 << (__builtin_ctz(hintMask) % 5))); }   // 持有人知不知道數字
};

struct Action { enum Type { PLAY, DISCARD, HINT_COLOR, HINT_RANK } type = PLAY; int slot = -1, target = -1, value = 0; };
inline Action playCard(int i) { return {Action::PLAY, i, -1, 0}; }
inline Action discardCard(int i) { return {Action::DISCARD, i, -1, 0}; }
inline Action hintColor(int p, int c) { return {Action::HINT_COLOR, -1, p, c}; }
inline Action hintRank(int p, int r) { return {Action::HINT_RANK, -1, p, r}; }

struct Event {                         // 發生過的一個動作
    int player = 0; Action action;     // 誰做了什麼
    Card card; bool success = false;   // 打出或棄掉的牌；打出有沒有成功
    List<int, 5> touched;              // 提示指到對方的哪幾個位置
};

struct History {                       // 用法像 const vector<Event>。內容放在函式庫裡，所以複製 Game 不會複製整串歷史
    const Event* a = nullptr; int n = 0;
    int size() const { return n; }
    bool empty() const { return n == 0; }
    const Event& operator[](int i) const { return a[i]; }
    const Event* begin() const { return a; }
    const Event* end() const { return a + n; }
    const Event& back() const { return a[n - 1]; }
};

struct Game {                          // 可以直接複製（Game x = g;）拿去模擬，很便宜
    int players = 0, me = 0;           // 幾個人；我是第幾個（從 0 算）
    int hints = 8, strikes = 0;        // 剩幾個提示、失誤幾次
    int deck = 0;                      // 牌堆剩幾張
    int turnsLeft = -1;                // 牌堆抽完後，包含這回合還剩幾回合；還沒抽完是 -1
    int fireworks[5] = {0};            // 每種顏色打到幾
    int discarded[5][6] = {{0}};       // discarded[顏色][數字]：棄掉或打錯了幾張
    List<List<Card, 5>, 5> hands;      // hands[p][i]：玩家 p 的第 i 張牌，0 是最新抽到的
    History history;                   // 這局到目前為止的所有動作

    static int copies(int r) { return r == 1 ? 3 : r == 5 ? 1 : 2; }                    // 每種顏色的數字 r 有幾張
    int next(int k = 1) const { return (me + k) % players; }                            // 我後面第 k 個人
    const List<Card, 5>& myHand() const { return hands[me]; }
    int score() const { int s = 0; for (int x : fireworks) s += x; return s; }

    // 某張牌現在的狀態（c 是顏色、r 是數字；也可以直接傳看得到的牌）
    bool playable(int c, int r) const { return fireworks[c] + 1 == r; }                 // 現在打出會成功
    bool useless(int c, int r) const {                                                  // 再也用不到了
        if (r <= fireworks[c]) return true;
        for (int k = fireworks[c] + 1; k < r; k++) if (discarded[c][k] == copies(k)) return true;
        return false;
    }
    bool critical(int c, int r) const { return !useless(c, r) && discarded[c][r] == copies(r) - 1; }   // 最後一張，棄掉就拿不到滿分
    bool playable(const Card& x) const { return x.rank && playable(x.color, x.rank); }
    bool useless(const Card& x) const { return x.rank && useless(x.color, x.rank); }
    bool critical(const Card& x) const { return x.rank && critical(x.color, x.rank); }

    // 我還沒看到幾張（在牌堆裡或我自己手上）
    int unseen(int c, int r) const {
        int k = copies(r) - discarded[c][r] - (fireworks[c] >= r);
        for (auto& h : hands) for (auto& x : h) if (x.color == c && x.rank == r) k--;
        return k;
    }
    // 用整數表示的一組牌（位元意思見 bit），要大量計算時比較快
    int playableMask() const { int m = 0; for (int c = 0; c < 5; c++) if (fireworks[c] < 5) m |= bit(c, fireworks[c] + 1); return m; }   // 現在能打的
    int uselessMask() const {                                                           // 再也用不到的
        int m = 0;
        for (int c = 0; c < 5; c++) { int r = fireworks[c] + 1; while (r <= 5 && discarded[c][r] < copies(r)) r++; int low = (1 << fireworks[c]) - 1, high = 31 & ~((1 << (r < 5 ? r : 5)) - 1); m |= (low | high) << (c * 5); }
        return m;
    }
    int unseenMask() const {                                                            // 我還沒全部看到的
        signed char k[32]; int m = 0;
        for (int c = 0, i = 0; c < 5; c++) for (int r = 1; r <= 5; r++, i++) k[i] = copies(r) - discarded[c][r] - (fireworks[c] >= r);
        for (auto& h : hands) for (auto& x : h) if (x.rank) k[x.color * 5 + x.rank - 1]--;
        for (int i = 0; i < 25; i++) m |= (k[i] > 0) << i;
        return m;
    }
    int possibleMask(int i) const { return hands[me][i].hintMask & unseenMask(); }      // 我的第 i 張可能是哪些

    // 我的第 i 張可能是哪些牌：同時考慮提示和我看到的牌
    std::vector<Card> possible(int i) const {
        std::vector<Card> v; int m = possibleMask(i); v.reserve(__builtin_popcount(m));
        for (; m; m &= m - 1) { int b = __builtin_ctz(m); Card y = hands[me][i]; y.color = b / 5; y.rank = b % 5 + 1; v.push_back(y); }
        return v;
    }
    bool surePlay(int i) const { int m = possibleMask(i); return m && !(m & ~playableMask()); }      // 我的第 i 張一定能打
    bool sureUseless(int i) const { int m = possibleMask(i); return m && !(m & ~uselessMask()); }    // 我的第 i 張一定沒用

    // 這個提示會指到對方哪幾個位置
    List<int, 5> touched(const Action& a) const {
        List<int, 5> v; if (a.target < 0 || a.target >= players) return v; const auto& h = hands[a.target];
        for (int i = 0; i < (int)h.size(); i++) if ((a.type == Action::HINT_COLOR && h[i].color == a.value) || (a.type == Action::HINT_RANK && h[i].rank == a.value)) v.push_back(i);
        return v;
    }
    bool legal(const Action& a) const {
        if (a.type == Action::PLAY || a.type == Action::DISCARD) return a.slot >= 0 && a.slot < hands[me].size() && (a.type == Action::PLAY || hints < 8);
        if (hints <= 0 || a.target < 0 || a.target >= players || a.target == me || (a.type == Action::HINT_COLOR ? a.value < 0 || a.value > 4 : a.value < 1 || a.value > 5)) return false;
        for (auto& x : hands[a.target]) if ((a.type == Action::HINT_COLOR ? x.color : x.rank) == a.value) return true;
        return false;
    }
    // 動作為什麼不合法；合法的話是空字串
    std::string whyIllegal(const Action& a) const {
        if (legal(a)) return "";
        if (a.type == Action::PLAY || a.type == Action::DISCARD) return a.slot < 0 || a.slot >= hands[me].size() ? "沒有第 " + std::to_string(a.slot) + " 張牌" : "提示有 8 個時不能棄牌";
        if (hints <= 0) return "沒有提示可以用了";
        if (a.target < 0 || a.target >= players) return "沒有玩家 " + std::to_string(a.target);
        if (a.target == me) return "不能提示自己";
        if (a.type == Action::HINT_COLOR && (a.value < 0 || a.value > 4)) return "顏色要是 0～4";
        if (a.type == Action::HINT_RANK && (a.value < 1 || a.value > 5)) return "數字要是 1～5";
        return "這個提示沒有指到任何牌";
    }
};

Action decide(const Game& g);          // ← 你要寫的函式

// 可以不寫。每個動作（包括你自己的）發生時會呼叫，g 是動作發生「之前」的狀態。想讓隊友的動作帶有約定的意思時很好用。
// 要記東西就用全域變數：每位玩家各有一份，每局重新開始。
void watch(const Game& g, const Event& e) __attribute__((weak));

// ==================== 以下是函式庫內部，不用看 ====================
namespace hanabi_detail {
inline const char* LETTERS = "RYGBW";
inline std::string name(int c, int r) { return c < 0 ? "??" : std::string(1, LETTERS[c]) + char('0' + r); }

struct Line {                          // 從 fd 一行一行讀
    int fd; std::string buf; size_t pos = 0;
    bool get(std::string& s) {
        for (;;) {
            size_t e = buf.find('\n', pos);
            if (e != std::string::npos) { s = buf.substr(pos, e - pos); pos = e + 1; return true; }
            buf.erase(0, pos); pos = 0; char t[4096]; ssize_t k = ::read(fd, t, sizeof t); if (k <= 0) return false; buf.append(t, k);
        }
    }
};
inline bool put(int fd, const std::string& s) { size_t o = 0; while (o < s.size()) { ssize_t k = ::write(fd, s.data() + o, s.size() - o); if (k <= 0) return false; o += k; } return true; }
inline std::string text(const Action& a) {
    if (a.type == Action::PLAY) return "PLAY " + std::to_string(a.slot) + "\n";
    if (a.type == Action::DISCARD) return "DISCARD " + std::to_string(a.slot) + "\n";
    if (a.type == Action::HINT_COLOR) return "HINT " + std::to_string(a.target) + " C " + (a.value >= 0 && a.value < 5 ? LETTERS[a.value] : '?') + "\n";
    return "HINT " + std::to_string(a.target) + " R " + std::to_string(a.value) + "\n";
}

// 玩家：讀訊息、更新 g、輪到時呼叫 decide
inline int colorOf(char ch) { return int(std::strchr(LETTERS, ch) - LETTERS); }
inline void player(int in, int out) {
    static std::vector<Event> log; log.clear(); log.reserve(256);
    Line L{in, {}}; Game g; std::string s; int drawn = 0; bool ending = false;
    auto done = [&](const Event& e) { log.push_back(e); g.history = {log.data(), (int)log.size()}; ending = true; };
    while (L.get(s)) {
        const char* w[8] = {"", "", "", "", "", "", "", ""}; int nw = 0;      // 用空白切開
        for (char* q = s.data(); *q && nw < 8;) { w[nw++] = q; while (*q && *q != ' ') q++; if (*q) *q++ = 0; }
        std::string_view cmd = w[0]; int p = std::atoi(w[1]);
        // 一個動作後面可能還有抽牌，所以等下一個訊息才算回合結束
        if (cmd != "DRAW" && ending) { if (g.turnsLeft > 0) g.turnsLeft--; ending = false; }
        if (cmd == "GAME") { g.players = p; g.me = std::atoi(w[2]); g.deck = std::atoi(w[4]); g.hands.resize(p); }
        else if (cmd == "DRAW") {
            Card x; x.id = drawn++; if (w[2][0] != '?') { x.color = colorOf(w[2][0]); x.rank = w[2][1] - '0'; }
            g.hands[p].insert(g.hands[p].begin(), x); if (--g.deck == 0) g.turnsLeft = g.players + 1;
        } else if (cmd == "TURN") { if (!put(out, text(decide(g)))) return; }
        else if (cmd == "PLAY" || cmd == "DISCARD") {
            Event e; int slot = std::atoi(w[2]); bool play = cmd == "PLAY", ok = w[4][0] == '1'; e.player = p; e.action = play ? playCard(slot) : discardCard(slot); e.success = ok;
            e.card = g.hands[p][slot]; e.card.color = colorOf(w[3][0]); e.card.rank = w[3][1] - '0';
            if (watch) watch(g, e);
            g.hands[p].erase(g.hands[p].begin() + slot);
            if (ok) { g.fireworks[e.card.color]++; if (e.card.rank == 5 && g.hints < 8) g.hints++; }
            else { g.discarded[e.card.color][e.card.rank]++; if (play) g.strikes++; else g.hints++; }
            done(e);
        } else if (cmd == "HINT") {
            Event e; int t = std::atoi(w[2]); const char* mask = w[5]; e.player = p; bool col = w[3][0] == 'C';
            e.action = col ? hintColor(t, colorOf(w[4][0])) : hintRank(t, w[4][0] - '0');
            for (int j = 0; mask[j]; j++) if (mask[j] == '1') e.touched.push_back(j);
            if (watch) watch(g, e);
            g.hints--; int set = col ? 31 << (e.action.value * 5) : 0x108421 << (e.action.value - 1);
            for (int j = 0; mask[j]; j++) { Card& x = g.hands[t][j]; bool hit = mask[j] == '1'; x.hinted |= hit; x.hintMask &= hit ? set : ~set; }
            done(e);
        } else if (cmd == "END" || cmd == "QUIT") return;
    }
}
}  // namespace hanabi_detail

#ifdef __wasm__
int main() {                           // 在評分機上：動作走 3 號通道，所以你的程式可以隨意 printf / cout，不影響比賽
    ::write(3, "", 0); std::srand(std::random_device{}());
    hanabi_detail::player(0, 3);
}
#else
// 在自己電腦上：發牌、當裁判、算分。每位玩家是獨立的行程，和評分機一樣看不到彼此的變數。
#include <csignal>
#include <sys/wait.h>
namespace hanabi_detail {
struct Seat { pid_t pid; int to; Line from; };
[[noreturn]] inline void stop(const std::string& s) { std::fflush(stdout); std::fprintf(stderr, "\n%s\n", s.c_str()); std::exit(1); }

inline int referee(int n, uint64_t seed, int no, bool show) {
    std::vector<int> deck; for (int c = 0; c < 5; c++) for (int r = 1; r <= 5; r++) for (int k = 0; k < Game::copies(r); k++) deck.push_back(c * 5 + r - 1);
    std::mt19937_64 rng(seed * 1000003ULL + (uint64_t)n * 100000007ULL + no); std::shuffle(deck.begin(), deck.end(), rng);
    std::fflush(stdout); std::cout.flush(); std::vector<Seat> S;
    for (int p = 0; p < n; p++) {
        int a[2], b[2]; if (pipe(a) || pipe(b)) stop("開不了 pipe"); pid_t pid = fork(); if (pid < 0) stop("開不了新的行程");
        if (!pid) {
            for (auto& s : S) { close(s.to); close(s.from.fd); } close(a[1]); close(b[0]);
            std::srand(unsigned(seed * 7919 + no * 31 + p)); player(a[0], b[1]); std::fflush(stdout); std::cout.flush(); _exit(0);
        }
        close(a[0]); close(b[1]); S.push_back({pid, a[1], {b[0], {}}});
    }
    Game G; G.players = n; G.hands.resize(n); int H = n <= 3 ? 5 : 4, fin = -1; size_t pos = 0;
    auto all = [&](const std::string& s) { for (auto& x : S) put(x.to, s); };
    auto draw = [&](int p) {
        if (pos >= deck.size()) return;
        int id = deck[pos++]; Card x; x.color = id / 5; x.rank = id % 5 + 1; G.hands[p].insert(G.hands[p].begin(), x); if (pos == deck.size()) fin = n + 1;
        for (int q = 0; q < n; q++) put(S[q].to, "DRAW " + std::to_string(p) + " " + (q == p ? "??" : name(x.color, x.rank)) + "\n");
    };
    for (int p = 0; p < n; p++) put(S[p].to, "GAME " + std::to_string(n) + " " + std::to_string(p) + " " + std::to_string(H) + " " + std::to_string(deck.size()) + "\n");
    for (int p = 0; p < n; p++) for (int k = 0; k < H; k++) draw(p);
    for (int p = 0, t = 1;; p = (p + 1) % n, t++) {
        std::string where = std::to_string(n) + " 人局第 " + std::to_string(no) + " 局第 " + std::to_string(t) + " 回合，玩家 " + std::to_string(p), s, say;
        put(S[p].to, "TURN\n"); if (!S[p].from.get(s)) stop(where + "：程式當掉或提早結束了");
        std::istringstream i(s); std::string cmd, k, v; int a = -1; i >> cmd >> a >> k >> v; G.me = p; Action act;
        if (cmd == "PLAY") act = playCard(a); else if (cmd == "DISCARD") act = discardCard(a);
        else if (k == "C") { const char* q = std::strchr(LETTERS, v[0]); act = hintColor(a, q && *q ? int(q - LETTERS) : -1); } else act = hintRank(a, std::atoi(v.c_str()));
        if (show) {
            std::printf("\n回合 %d  分數 %d  提示 %d  失誤 %d  牌堆 %d  煙火", t, G.score(), G.hints, G.strikes, int(deck.size() - pos)); for (int c = 0; c < 5; c++) std::printf(" %c%d", LETTERS[c], G.fireworks[c]); std::printf("\n");
            for (int q = 0; q < n; q++) { std::printf("  %s玩家 %d ", q == p ? "→ " : "   ", q); for (auto& x : G.hands[q]) std::printf(" %s", name(x.color, x.rank).c_str()); std::printf("\n"); }
        }
        std::string why = G.whyIllegal(act); if (!why.empty()) stop(where + " 的動作不合法：" + why + "（比賽時這局會是 0 分）");
        if (act.slot >= 0) {
            Card x = G.hands[p][act.slot]; G.hands[p].erase(G.hands[p].begin() + act.slot); bool ok = act.type == Action::PLAY && G.playable(x);
            if (ok) { G.fireworks[x.color]++; if (x.rank == 5 && G.hints < 8) G.hints++; } else if (act.type == Action::PLAY) G.strikes++; else G.hints++;
            say = (act.type == Action::PLAY ? "打出第 " : "棄掉第 ") + std::to_string(act.slot) + " 張 " + name(x.color, x.rank) + (act.type == Action::PLAY ? ok ? "，成功" : "，失誤" : "");
            all(cmd + " " + std::to_string(p) + " " + std::to_string(act.slot) + " " + name(x.color, x.rank) + (act.type == Action::PLAY ? ok ? " 1" : " 0" : "") + "\n"); draw(p);
        } else {
            std::string mask(G.hands[a].size(), '0'), at; for (int j : G.touched(act)) { mask[j] = '1'; at += " " + std::to_string(j); } G.hints--;
            say = "提示玩家 " + std::to_string(a) + (k == "C" ? " 顏色 " : " 數字 ") + v + "，指到位置" + at; all("HINT " + std::to_string(p) + " " + std::to_string(a) + " " + k + " " + v + " " + mask + "\n");
        }
        if (show) std::printf("  玩家 %d %s\n", p, say.c_str());
        if (G.strikes >= 3 || G.score() == 25 || (fin >= 0 && --fin <= 0)) break;
    }
    all("END\n"); for (auto& x : S) { close(x.to); close(x.from.fd); } for (auto& x : S) { int st; waitpid(x.pid, &st, 0); }
    return G.score();
}
}  // namespace hanabi_detail

int main(int argc, char** argv) {
    std::vector<int> num; bool show = false, each = false; uint64_t seed = 1;
    for (int i = 1; i < argc; i++) { std::string a = argv[i]; if (a == "-v") show = true; else if (a == "--each") each = true; else if (a == "-s" && i + 1 < argc) seed = std::strtoull(argv[++i], nullptr, 10); else num.push_back(std::atoi(a.c_str())); }
    int n = num.size() > 0 ? num[0] : 0, G = num.size() > 1 ? num[1] : show ? 1 : 100;
    if (num.size() > 2 || (n != 0 && (n < 2 || n > 5)) || G < 1) { std::fprintf(stderr, "用法：%s [人數 2～5] [局數] [-v] [-s 種子]\n", argv[0]); return 2; }
    std::signal(SIGPIPE, SIG_IGN); double total = 0;
    for (int q = n ? n : 2; q <= (n ? n : 5); q++) {
        double s = 0, s2 = 0; int full = 0;
        for (int g = 0; g < G; g++) { int x = hanabi_detail::referee(q, seed, g, show); s += x; s2 += double(x) * x; full += x == 25; if (each) std::printf("game %d score %d\n", g, x); }
        double m = s / G; total += m; std::printf("%s%d 人局 %d 局：平均 %.3f ± %.3f，滿分 %.1f%%\n", show ? "\n" : "", q, G, m, G > 1 ? std::sqrt(std::max(0.0, s2 / G - m * m) / (G - 1)) : 0.0, 100.0 * full / G);
    }
    if (!n) std::printf("總平均 %.3f\n", total / 4);
}
#endif
