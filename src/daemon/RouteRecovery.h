// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace v4w::routing {
// pw-link prints each endpoint once, then its peers as indented |-> / |<- rows.
// Compare full endpoint names; regex/substrings can mistake FL for FR or vice versa.
inline bool has_link(const std::string &listing,const std::string &from,const std::string &to) {
    std::istringstream lines(listing);std::string line,endpoint;
    while(std::getline(lines,line)) {
        if(!line.empty()&&line.back()=='\r')line.pop_back();
        if(line.empty())continue;
        if(line.front()!=' '&&line.front()!='\t'){endpoint=line;continue;}
        auto arrow=line.find("|-> ");
        if(arrow!=std::string::npos&&endpoint==from&&line.substr(arrow+4)==to)return true;
        arrow=line.find("|<- ");
        if(arrow!=std::string::npos&&endpoint==to&&line.substr(arrow+4)==from)return true;
    }
    return false;
}
inline std::string shell_quote(const std::string &value) {
    std::string result="'";
    for(char c:value)result+=c=='\''?"'\\''":std::string(1,c);
    return result+"'";
}
inline std::vector<std::pair<std::string,std::string>> missing_links(
    const std::string &listing,const std::vector<std::pair<std::string,std::string>> &wanted) {
    std::vector<std::pair<std::string,std::string>> missing;
    for(const auto &link:wanted)if(!has_link(listing,link.first,link.second))missing.push_back(link);
    return missing;
}
}
