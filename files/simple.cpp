// 範本：只照聽到的提示打牌，沒有任何暗號。從這裡改起！
#include "hanabi.hpp"

Action decide(const Game& g) {
    int n = g.myHand().size();

    // 1. 有確定能打的牌就打
    for (int i = 0; i < n; i++)
        if (g.surePlay(i)) return playCard(i);

    // 2. 有人拿著現在能打的牌，就告訴他一件他還不知道的事
    if (g.hints > 0)
        for (int k = 1; k < g.players; k++) {
            int p = g.next(k);
            for (const Card& c : g.hands[p])
                if (g.playable(c)) {
                    if (!c.knowsRank()) return hintRank(p, c.rank);
                    if (!c.knowsColor()) return hintColor(p, c.color);
                }
        }

    // 3. 棄牌：先棄確定沒用的，沒有的話棄最舊的
    if (g.hints < 8) {
        for (int i = 0; i < n; i++)
            if (g.sureUseless(i)) return discardCard(i);
        return discardCard(n - 1);
    }

    // 4. 提示滿了不能棄牌，隨便給個提示
    int p = g.next();
    return hintRank(p, g.hands[p][0].rank);
}
