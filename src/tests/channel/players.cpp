// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <array>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "lichii/channel/players.h"

namespace {
struct FakePlayer {
    bool connected;
    std::string profile;
};

std::array<FakePlayer, 10> MakePlayers() {
    return {{{true, "pro"},
             {true, "dualsense"},
             {false, "xbox"},
             {true, "joycon"},
             {false, ""},
             {false, ""},
             {false, ""},
             {false, ""},
             {false, "handheld"},
             {false, "other"}}};
}
} // namespace

TEST_CASE("Swapping players moves the whole record", "[channel][players]") {
    auto players = MakePlayers();
    REQUIRE(Channel::Players::Swap(players, 0, 3));
    REQUIRE(players[0].profile == "joycon");
    REQUIRE(players[3].profile == "pro");
    REQUIRE(players[0].connected);
    REQUIRE(players[3].connected);
    // Swapping into an empty slot moves the connection with it.
    REQUIRE(Channel::Players::Swap(players, 1, 2));
    REQUIRE_FALSE(players[1].connected);
    REQUIRE(players[2].connected);
    REQUIRE(players[2].profile == "dualsense");
}

TEST_CASE("Swaps stay within the eight players", "[channel][players]") {
    auto players = MakePlayers();
    REQUIRE_FALSE(Channel::Players::Swap(players, 0, 8)); // handheld is not a player slot
    REQUIRE_FALSE(Channel::Players::Swap(players, -1, 2));
    REQUIRE_FALSE(Channel::Players::Swap(players, 2, 2));
    REQUIRE(players[8].profile == "handheld");
    REQUIRE(Channel::Players::Shift(players, 0, -1) == 0); // already first
    REQUIRE(Channel::Players::Shift(players, 0, +1) == 1);
    REQUIRE(players[1].profile == "pro");
    REQUIRE(Channel::Players::Shift(players, 7, +1) == 7); // already last
}

TEST_CASE("Bindings compare by value", "[channel][players]") {
    using Channel::Players::CanonicalBinding;
    // An unmapped binding as MapPad leaves it and as Settings saves it.
    REQUIRE(CanonicalBinding("") == CanonicalBinding("[empty]"));
    REQUIRE(CanonicalBinding("[empty]").empty());
    // The same parameters saved in another order.
    REQUIRE(CanonicalBinding("engine:sdl,guid:abc,port:0,button:1") ==
            CanonicalBinding("button:1,port:0,guid:abc,engine:sdl"));
    // A changed value, or a binding against none, stays different.
    REQUIRE(CanonicalBinding("engine:sdl,guid:abc,port:0,button:1") !=
            CanonicalBinding("engine:sdl,guid:abc,port:0,button:2"));
    REQUIRE(CanonicalBinding("engine:sdl,guid:abc,port:0,motion:0") != CanonicalBinding(""));
}

TEST_CASE("A controller acts for the first connected record that maps it", "[channel][players]") {
    auto players = MakePlayers();
    const auto maps = [](const std::string& profile) {
        return [profile](const FakePlayer& player) { return player.profile == profile; };
    };
    REQUIRE(Channel::Players::OwnerOf(players, maps("joycon")) == 3);
    // Disconnected records keep their mapping but own nothing.
    REQUIRE(Channel::Players::OwnerOf(players, maps("xbox")) == -1);
    REQUIRE(Channel::Players::OwnerOf(players, maps("handheld")) == -1);
    // The handheld is player 1, ahead of players 2 to 8.
    players[8].connected = true;
    players[3].profile = "handheld";
    REQUIRE(Channel::Players::OwnerOf(players, maps("handheld")) == 0);
    // Mapped to two players, it acts for the first.
    players[3].profile = "dualsense";
    REQUIRE(Channel::Players::OwnerOf(players, maps("dualsense")) == 1);
    // The "other" record is no player.
    players[9].connected = true;
    REQUIRE(Channel::Players::OwnerOf(players, maps("other")) == -1);
}

TEST_CASE("Any binding names the controllers a record reads", "[channel][players]") {
    using Channel::Players::HasParam;
    using Channel::Players::UsesController;
    REQUIRE(HasParam("engine:sdl,port:0,guid:abc,button:1", "guid", "abc"));
    REQUIRE(HasParam("engine:sdl,port:0,guid:abc,button:1", "button", "1"));
    REQUIRE_FALSE(HasParam("engine:sdl,port:0,guid:abcd,button:1", "guid", "abc"));
    REQUIRE_FALSE(HasParam("engine:sdl,port:10,guid:abc", "port", "1"));
    REQUIRE_FALSE(HasParam("", "engine", "sdl"));

    struct Record {
        std::array<std::string, 3> buttons;
        std::array<std::string, 2> analogs;
        std::array<std::string, 1> motions;
    };
    // Player 1 on a Joy-Con pair: A on the right Joy-Con, the left stick on the left one.
    const Record pair{{"engine:sdl,port:0,guid:right,button:1", "", "[empty]"},
                      {"engine:sdl,port:0,guid:left,axis_x:0,axis_y:1", ""},
                      {"engine:keyboard,code:65"}};
    REQUIRE(UsesController(pair, "right", "", "0"));
    REQUIRE(UsesController(pair, "left", "", "0"));
    REQUIRE(UsesController(pair, "right", "left", "0")); // the pair as one device
    REQUIRE_FALSE(UsesController(pair, "left", "", "1")); // another pair's left Joy-Con
    // Keys with motion from a pad: the pad counts.
    const Record motion{{"engine:keyboard,code:67", "", ""},
                        {"", ""},
                        {"engine:sdl,motion:0,port:0,guid:pad"}};
    REQUIRE(UsesController(motion, "pad", "", "0"));
    REQUIRE_FALSE(UsesController(motion, "other", "", "0"));
}

TEST_CASE("Disconnect and first free slot", "[channel][players]") {
    auto players = MakePlayers();
    REQUIRE(Channel::Players::FirstFreeSlot(players) == 2);
    REQUIRE(Channel::Players::Disconnect(players, 1));
    REQUIRE_FALSE(Channel::Players::Disconnect(players, 1)); // already off
    REQUIRE(Channel::Players::FirstFreeSlot(players) == 1);
    for (auto& p : players) {
        p.connected = true;
    }
    REQUIRE(Channel::Players::FirstFreeSlot(players) == -1);
}
