// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "online.h"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace openkai2::launcher {

inline std::string profile_status(unsigned availability,bool playing,bool inRoom,bool host) {
    if(playing)return "in a match";
    if(inRoom)return host ? "hosting" : "joining";
    return availability==2 ? "do not disturb" : availability==1 ? "away" : "online";
}

inline std::string search_text(std::string value) {
    for(auto& c:value)c=char(std::tolower(static_cast<unsigned char>(c)));
    return value;
}
inline bool matches_online_search(const std::string& text,const std::string& query) {
    const auto folded=search_text(text);
    std::istringstream terms(search_text(query));
    std::string term;
    while (terms >> term)
        if (folded.find(term)==std::string::npos) return false;
    return true;
}
inline bool matches_player_search(const online::Player& player,const std::string& query) {
    return matches_online_search(player.name,query) || player.id==search_text(query);
}
inline std::vector<online::Room> browse_rooms(const std::vector<online::Room>& rooms,
                                            const std::string& version,unsigned filter,const std::string& query) {
    std::vector<online::Room> result;
    for(const auto& room:rooms)
        if((filter==1 || room.version==version) && (filter!=2 || !room.locked) &&
           matches_online_search(room.name+" "+room.host,query))result.push_back(room);
    return result;
}
// A short invite code for a room, worked out from its ID: eight Crockford base32 letters shown as "ABCD-EFGH".
// Anyone given the code can find the room, hidden rooms included, without the code ever leaving the launcher.
inline std::string invite_code(const std::string& roomId) {
    if (roomId.size()<10) return {};
    uint64_t value=0;
    for (size_t i=0;i<10;++i) {
        const char c=char(std::tolower(static_cast<unsigned char>(roomId[i])));
        const int digit=c>='0' && c<='9' ? c-'0' : c>='a' && c<='f' ? c-'a'+10 : -1;
        if (digit<0) return {};
        value=value<<4|uint64_t(digit);
    }
    static constexpr char alphabet[]="0123456789ABCDEFGHJKMNPQRSTVWXYZ";
    std::string code(9,'-');
    for (int i=7;i>=0;--i) {code[size_t(i<4 ? i : i+1)]=alphabet[value&31u];value>>=5;}
    return code;
}
// Reads a typed code: any case, with or without the dash or spaces, and O, I or L read as 0, 1 and 1.
// Returns the code in its shown form, or empty when the text is not a code.
inline std::string read_invite_code(const std::string& text) {
    static constexpr char alphabet[]="0123456789ABCDEFGHJKMNPQRSTVWXYZ";
    std::string letters;
    for (const unsigned char raw:text) {
        if (raw=='-' || raw==' ') continue;
        char c=char(std::toupper(raw));
        if (c=='O') c='0';
        else if (c=='I' || c=='L') c='1';
        if (!std::char_traits<char>::find(alphabet,32,c)) return {};
        letters.push_back(c);
    }
    if (letters.size()!=8) return {};
    return letters.substr(0,4)+"-"+letters.substr(4);
}
inline std::optional<online::Room> find_invite(const std::vector<online::Room>& rooms,const std::string& text) {
    const auto code=read_invite_code(text);
    if (code.empty()) return std::nullopt;
    for (const auto& room:rooms) if (invite_code(room.id)==code) return room;
    return std::nullopt;
}
template<class IsFriend>
std::vector<online::Player> browse_players(const std::vector<online::Player>& players,
                                         bool friendsOnly,const std::string& query,IsFriend isFriend) {
    std::vector<online::Player> result;
    for(const auto& player:players)
        if((!friendsOnly || isFriend(player.id)) && matches_player_search(player,query))result.push_back(player);
    return result;
}

}
