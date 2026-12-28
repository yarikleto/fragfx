#include "players.h"
#include <algorithm>

namespace players {

const engine::Player *Find(const std::vector<engine::Player> &players, const killrules::Who &who) {
    using killrules::Who;
    const int watched = who.kind == Who::kWatched ? engine::GetWatchedUserId() : 0;
    const auto found = std::find_if(players.begin(), players.end(), [&](const engine::Player &p) {
        switch (who.kind) {
        case Who::kSteamId: return p.steamId == who.value;
        case Who::kNumber: return p.userId == int(who.value);
        case Who::kKey: return p.key == int(who.value);
        case Who::kWatched: return p.userId == watched;
        case Who::kNobody: break;
        }
        return false;
    });
    return found == players.end() ? nullptr : &*found;
}

} // namespace players
