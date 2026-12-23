// server 與 player 之間的文字協定（每則訊息一行，以 '\n' 結尾）。
//
// server → player
//   GAME <n> <me> <H> <decksize>        新的一局：人數、你的編號、每人手牌數、整副牌張數（發牌也算在內）
//   DRAW <p> <card>                     p 抽一張牌放在最左邊（slot 0）。p 是自己時 card 為 ??
//   TURN                                輪到你（搜尋用的亂數由 player 自己產生）
//   PLAY <p> <slot> <card> <ok>         p 打出 slot 的牌 card；ok = 1 成功、0 失誤
//   DISCARD <p> <slot> <card>           p 棄掉 slot 的牌 card
//   HINT <p> <target> <C|R> <value> <mask>
//                                       p 提示 target：C = 顏色（value 是 R/Y/G/B/W）、R = 數字（1～5）；
//                                       mask 是 target 每張牌（slot 0 起）是否被指到，例如 0110
//   END <score>                         這一局結束
//   QUIT                                全部結束，player 應該結束行程
//
// player → server（只在收到 TURN 後回一行）
//   PLAY <slot> | DISCARD <slot> | HINT <target> <C|R> <value>
//
// 牌的寫法：顏色字母 + 數字，例如 R1、W5。
#pragma once
#include <string>
#include <cstdio>
#include <cstring>

static const char COLOR_CH[] = "RYGBW";
inline std::string cardStr(int id) { if (id < 0) return "??"; char b[4] = {COLOR_CH[id / 5], char('1' + id % 5), 0}; return b; }
inline int parseCard(const char* s) {
    const char* c = strchr(COLOR_CH, s[0]);
    if (!c || !s[0] || s[1] < '1' || s[1] > '5') return -1;
    return int(c - COLOR_CH) * 5 + (s[1] - '1');
}
inline int parseColor(const char* s) { const char* c = strchr(COLOR_CH, s[0]); return (c && s[0]) ? int(c - COLOR_CH) : -1; }
