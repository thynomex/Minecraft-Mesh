#pragma once
#include "../utilities/logger.h"
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

class FriendsManager {
public:
    static std::vector<std::string>& Friends() {
        static std::vector<std::string> friends;
        return friends;
    }

    static std::string Normalize(std::string name) {
        name.erase(std::remove_if(name.begin(), name.end(), [](unsigned char c) {
            return c == '\r' || c == '\n' || c == '\t';
        }), name.end());
        if (name.size() > 32) name.resize(32);
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) {
            return (char)std::tolower(c);
        });
        return name;
    }

    static bool IsFriend(const std::string& name) {
        std::string n = Normalize(name);
        auto& friends = Friends();
        return std::find(friends.begin(), friends.end(), n) != friends.end();
    }

    static bool Add(const std::string& name) {
        std::string n = Normalize(name);
        if (n.empty() || IsFriend(n)) return false;
        Friends().push_back(n);
        Logger::Info(("Friend added: " + n).c_str());
        return true;
    }

    static bool Remove(const std::string& name) {
        std::string n = Normalize(name);
        auto& friends = Friends();
        auto it = std::remove(friends.begin(), friends.end(), n);
        if (it == friends.end()) return false;
        friends.erase(it, friends.end());
        Logger::Info(("Friend removed: " + n).c_str());
        return true;
    }

    static bool Toggle(const std::string& name) {
        return IsFriend(name) ? Remove(name) : Add(name);
    }

    static void SetFriends(const std::vector<std::string>& values) {
        Friends().clear();
        for (const std::string& value : values)
            Add(value);
    }
};
