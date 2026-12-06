// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <array>
#include <cstddef>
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
    // A record with the second Joy-Con of the pair alone: found through guid2 only.
    const Record left_only{
        {"", "", ""}, {"engine:sdl,port:0,guid:left,axis_x:0,axis_y:1", ""}, {""}};
    REQUIRE(UsesController(left_only, "right", "left", "0"));
    REQUIRE_FALSE(UsesController(left_only, "right", "", "0"));
    // Keys with motion from a pad: the pad counts.
    const Record motion{{"engine:keyboard,code:67", "", ""},
                        {"", ""},
                        {"engine:sdl,motion:0,port:0,guid:pad"}};
    REQUIRE(UsesController(motion, "pad", "", "0"));
    REQUIRE_FALSE(UsesController(motion, "other", "", "0"));
}

TEST_CASE("Records that read the same controller through any binding share it",
          "[channel][players]") {
    using Channel::Players::ParamValue;
    REQUIRE(ParamValue("engine:sdl,port:0,guid:abc,button:1", "guid") == "abc");
    REQUIRE(ParamValue("engine:sdl,port:10,guid:abc", "port") == "10");
    REQUIRE(ParamValue("engine:sdl,portx:1,port:2", "port") == "2");
    REQUIRE(ParamValue("engine:sdl,button:1", "guid").empty());
    REQUIRE(ParamValue("", "guid").empty());

    struct Record {
        std::array<std::string, 3> buttons;
        std::array<std::string, 2> analogs;
        std::array<std::string, 1> motions;
    };
    // A on the keyboard, B and the left stick on pad X.
    Record mixed{{"engine:keyboard,code:65", "engine:sdl,port:0,guid:x,button:0", ""},
                 {"engine:sdl,port:0,guid:x,axis_x:0,axis_y:1", "engine:keyboard,code:66"},
                 {""}};
    // Nothing on A, the stick on pad X.
    const Record no_a{{"", "", "[empty]"}, {"engine:sdl,port:0,guid:x,axis_x:0,axis_y:1", ""}, {""}};
    const Record pad_x{{"engine:sdl,port:0,guid:x,button:1", "", ""}, {"", ""}, {""}};
    const Record pad_x_port1{{"engine:sdl,port:1,guid:x,button:1", "", ""}, {"", ""}, {""}};
    const Record keys{{"engine:keyboard,code:65", "", ""}, {"", ""}, {""}};

    REQUIRE(Channel::Players::HasBindings(no_a));
    REQUIRE(Channel::Players::HasBindings(keys));
    REQUIRE_FALSE(
        Channel::Players::HasBindings(Record{{"", "[empty]", ""}, {"", "[empty]"}, {""}}));

    using Channel::Players::OnKeyboard;
    REQUIRE(OnKeyboard(keys, 0));
    REQUIRE(OnKeyboard(mixed, 0)); // A on a key
    REQUIRE_FALSE(OnKeyboard(pad_x, 0));
    REQUIRE_FALSE(OnKeyboard(no_a, 0)); // nothing on a key
    // A unbound, B on a custom key: still the keyboard, so its keys are kept.
    REQUIRE(OnKeyboard(Record{{"[empty]", "engine:keyboard,code:90", ""}, {"", ""}, {""}}, 0));
    // A on a pad, B on a key: the pad's.
    REQUIRE_FALSE(OnKeyboard(
        Record{{"engine:sdl,port:0,guid:x,button:1", "engine:keyboard,code:90", ""}, {"", ""}, {""}},
        0));

    REQUIRE(Channel::Players::ReadsController(mixed));
    REQUIRE(Channel::Players::ReadsController(no_a));
    REQUIRE_FALSE(Channel::Players::ReadsController(keys));

    REQUIRE(Channel::Players::SharesController(no_a, pad_x));
    REQUIRE(Channel::Players::SharesController(pad_x, mixed));
    REQUIRE_FALSE(Channel::Players::SharesController(pad_x, pad_x_port1)); // same model, another pad
    REQUIRE_FALSE(Channel::Players::SharesController(keys, mixed)); // the keyboard isn't held
    REQUIRE_FALSE(Channel::Players::SharesController(pad_x, keys));

    // The keys stay; only what reads the other player's pad is replaced.
    using Channel::Players::BindingKind;
    // Keys 100 up for buttons, 200 up for sticks, 300 up for motion.
    const auto default_key = [](BindingKind kind, std::size_t index) {
        const std::size_t base = kind == BindingKind::Button   ? 100
                                 : kind == BindingKind::Analog ? 200
                                                               : 300;
        return "engine:keyboard,code:" + std::to_string(base + index);
    };
    Channel::Players::ReplaceShared(mixed, pad_x, default_key);
    REQUIRE(mixed.buttons[0] == "engine:keyboard,code:65");
    REQUIRE(mixed.buttons[1] == "engine:keyboard,code:101");
    REQUIRE(mixed.buttons[2].empty()); // unbound before, so left unbound
    REQUIRE(mixed.analogs[0] == "engine:keyboard,code:200");
    REQUIRE(mixed.analogs[1] == "engine:keyboard,code:66");
    REQUIRE(mixed.motions[0].empty());
    REQUIRE_FALSE(Channel::Players::SharesController(mixed, pad_x));

    // A on the held pad, B on a custom key, motion from another pad: only A changes.
    Record pad_a{{"engine:sdl,port:0,guid:x,button:0", "engine:keyboard,code:90", ""},
                 {"", ""},
                 {"engine:sdl,port:0,guid:y,motion:0"}};
    Channel::Players::ReplaceShared(pad_a, pad_x, default_key);
    REQUIRE(pad_a.buttons[0] == "engine:keyboard,code:100");
    REQUIRE(pad_a.buttons[1] == "engine:keyboard,code:90");
    REQUIRE(pad_a.motions[0] == "engine:sdl,port:0,guid:y,motion:0");
    REQUIRE(OnKeyboard(pad_a, 0));

    // A stick made from buttons with a direction on the held pad: the stick takes default keys.
    // One made from keys alone stays.
    const std::string pad_stick =
        "engine:analog_from_button,up:engine$0sdl$1port$00$1guid$0x$1button$011,"
        "down:engine$0keyboard$1code$083,modifier:engine$0keyboard$1code$016,modifier_scale:0.5";
    const std::string key_stick = "engine:analog_from_button,up:engine$0keyboard$1code$087,"
                                  "down:engine$0keyboard$1code$083,modifier_scale:0.5";
    Record sticks{{"engine:keyboard,code:65", "", ""}, {pad_stick, key_stick}, {""}};
    REQUIRE(Channel::Players::UsesController(sticks, "x", "", "0"));
    REQUIRE_FALSE(Channel::Players::UsesController(sticks, "x", "", "1"));
    REQUIRE(Channel::Players::ReadsController(sticks));
    REQUIRE(Channel::Players::SharesController(sticks, pad_x));
    Channel::Players::ReplaceShared(sticks, pad_x, default_key);
    REQUIRE(sticks.analogs[0] == "engine:keyboard,code:200");
    REQUIRE(sticks.analogs[1] == key_stick);
    REQUIRE_FALSE(Channel::Players::SharesController(sticks, pad_x));
    REQUIRE(Channel::Players::Unescape("a$0b$1c$2d$3") == "a:b,c$d$3");

    // Up on the held pad, down and the modifier on custom keys: only up takes the default key,
    // and the stick's own settings stay.
    const auto key_sticks = [](BindingKind kind, std::size_t index) -> std::string {
        if (kind != BindingKind::Analog) {
            return "engine:keyboard,code:" + std::to_string(100 + index);
        }
        return "engine:analog_from_button,up:engine$0keyboard$1code$0300,"
               "down:engine$0keyboard$1code$0301,left:engine$0keyboard$1code$0302,"
               "right:engine$0keyboard$1code$0303,modifier:engine$0keyboard$1code$0304,"
               "modifier_scale:0.5";
    };
    Record mixed_stick{{"", "", ""}, {pad_stick, ""}, {""}};
    Channel::Players::ReplaceShared(mixed_stick, pad_x, key_sticks);
    REQUIRE(mixed_stick.analogs[0] ==
            "engine:analog_from_button,up:engine$0keyboard$1code$0300,"
            "down:engine$0keyboard$1code$083,modifier:engine$0keyboard$1code$016,"
            "modifier_scale:0.5");
    REQUIRE_FALSE(Channel::Players::SharesController(mixed_stick, pad_x));

    // Only the modifier on the held pad: the pad is read and shared, and only the modifier takes
    // the default key. The directions and the stick's own settings stay.
    const std::string modifier_stick =
        "engine:analog_from_button,up:engine$0keyboard$1code$087,"
        "down:engine$0keyboard$1code$083,modifier:engine$0sdl$1port$00$1guid$0x$1button$04,"
        "modifier_scale:0.5";
    Record modifier_only{{"", "", ""}, {modifier_stick, ""}, {""}};
    REQUIRE(Channel::Players::ReadsController(modifier_only));
    REQUIRE(Channel::Players::SharesController(modifier_only, pad_x));
    Channel::Players::ReplaceShared(modifier_only, pad_x, key_sticks);
    REQUIRE(modifier_only.analogs[0] ==
            "engine:analog_from_button,up:engine$0keyboard$1code$087,"
            "down:engine$0keyboard$1code$083,modifier:engine$0keyboard$1code$0304,"
            "modifier_scale:0.5");
    REQUIRE_FALSE(Channel::Players::SharesController(modifier_only, pad_x));
    REQUIRE(Channel::Players::WithParam("engine:x,a:1", "b", "2") == "engine:x,a:1,b:2");
    REQUIRE(Channel::Players::WithParam("engine:x,a:1,b:3", "a", "2") == "engine:x,a:2,b:3");
    REQUIRE(Channel::Players::WithParam("engine:x,a:1,b:3", "a", "") == "engine:x,b:3");
    REQUIRE(Channel::Players::WithParam("engine:x,ab:1", "a", "2") == "engine:x,ab:1,a:2");

    // Cleared instead, nothing reads the pad any more.
    Record cleared{{"engine:sdl,port:0,guid:x,button:0", "", ""}, {"", ""}, {""}};
    Channel::Players::ReplaceShared(cleared, pad_x,
                                    [](BindingKind, std::size_t) { return std::string{}; });
    REQUIRE_FALSE(Channel::Players::HasBindings(cleared));
}

TEST_CASE("A pad binding acts for the pad's owner only", "[channel][players]") {
    using Channel::Players::PadOwner;
    using Channel::Players::ReadsOthersPad;
    struct Record {
        std::array<std::string, 16> buttons;
        std::array<std::string, 2> analogs;
        std::array<std::string, 2> motions;
        std::size_t connected = 0; // As wide as the strings' alignment: no padding.
    };
    std::array<Record, 10> players{};
    // Player 1: A on a key and DRight (button 14) on pad X's button 3. Player 2: A on that button.
    const std::string x3 = "engine:sdl,port:0,guid:x,button:3";
    players[0].connected = 1;
    players[0].buttons[0] = "engine:keyboard,code:65";
    players[0].buttons[14] = x3;
    players[1].connected = 1;
    players[1].buttons[0] = x3;
    // A record whose A reads a pad owns it, ahead of an earlier player's other bindings.
    REQUIRE(PadOwner(players, "x", "0", 0) == 1);
    REQUIRE(ReadsOthersPad(players, 0, players[0].buttons[14], 0));
    REQUIRE_FALSE(ReadsOthersPad(players, 1, players[1].buttons[0], 0));
    REQUIRE_FALSE(ReadsOthersPad(players, 0, players[0].buttons[0], 0)); // a key
    REQUIRE(PadOwner(players, "y", "0", 0) == -1); // no connected record reads pad Y
    // The same model on another port is another pad.
    REQUIRE_FALSE(ReadsOthersPad(players, 0, "engine:sdl,port:1,guid:x,button:3", 0));
    // A stick made from buttons is another player's when every direction it sets is: a direction
    // on a key still moves it, in that direction only.
    const std::string up_on_x =
        "engine:analog_from_button,up:engine$0sdl$1port$00$1guid$0x$1button$03";
    REQUIRE(ReadsOthersPad(players, 0, up_on_x, 0));
    const std::string mixed = up_on_x + ",down:engine$0keyboard$1code$083";
    REQUIRE_FALSE(ReadsOthersPad(players, 0, mixed, 0));
    const auto parts = Channel::Players::OthersStickParts(players, 0, mixed, 0);
    REQUIRE(parts.up);
    REQUIRE_FALSE(parts.down);
    REQUIRE_FALSE(parts.modifier);
    // Its modifier alone moves nothing, but scales the stick (see the stick keys below).
    const std::string modifier_on_x = "engine:analog_from_button,up:engine$0keyboard$1code$087,"
                                      "modifier:engine$0sdl$1port$00$1guid$0x$1button$03";
    REQUIRE_FALSE(ReadsOthersPad(players, 0, modifier_on_x, 0));
    REQUIRE(Channel::Players::OthersStickParts(players, 0, modifier_on_x, 0).modifier);
    // Player 2 released: player 1's binding is the only one reading pad X, which is its own.
    players[1].connected = 0;
    REQUIRE(PadOwner(players, "x", "0", 0) == 0);
    REQUIRE_FALSE(ReadsOthersPad(players, 0, players[0].buttons[14], 0));
    // Player 1 playing on the handheld is still player 1.
    players[0].connected = 0;
    players[8].connected = 1;
    players[8].buttons[0] = "engine:sdl,port:0,guid:h,button:0";
    REQUIRE(PadOwner(players, "h", "0", 0) == 0);

    // A record acts for its player while one of its bindings reads something that player owns.
    // Player 2 with A on player 1's pad still has its key for B; without it, nothing.
    using Channel::Players::ActsFor;
    players = {};
    const std::string g0 = "engine:sdl,port:0,guid:g,button:0";
    players[0].connected = 1;
    players[0].buttons[0] = g0;
    players[1].connected = 1;
    players[1].buttons[0] = g0;
    players[1].buttons[1] = "engine:keyboard,code:66";
    REQUIRE(ActsFor(players, 0, players[0], 0));
    REQUIRE(ActsFor(players, 1, players[1], 0));
    players[1].buttons[1] = "[empty]";
    REQUIRE_FALSE(ActsFor(players, 1, players[1], 0));
}

TEST_CASE("A stick acts for its owner in its own directions", "[channel][players]") {
    using Channel::Players::NewHold;
    using Channel::Players::OwnStickPosition;
    using Channel::Players::StickDirection;
    using Channel::Players::StickKeyActs;
    struct Record {
        std::array<std::string, 16> buttons;
        std::array<std::string, 2> analogs;
        std::array<std::string, 2> motions;
        std::size_t connected = 0; // As wide as the strings' alignment: no padding.
    };
    std::array<Record, 10> players{};
    // Player 2 owns pad X by its A.
    players[0].connected = 1;
    players[0].buttons[0] = "engine:keyboard,code:65";
    players[1].connected = 1;
    players[1].buttons[0] = "engine:sdl,port:0,guid:x,button:0";

    // Player 1's stick: up on W, right on player 2's pad.
    const std::string mixed = "engine:analog_from_button,up:engine$0keyboard$1code$087,"
                              "right:engine$0sdl$1port$00$1guid$0x$1button$014";
    // W alone: up, newly held, moves the menu.
    REQUIRE(NewHold(false, true, 0.0f, 0.0f, 0.0f, 1.0f));
    REQUIRE(StickKeyActs(players, 0, mixed, StickDirection::Up, true, 0));
    // Player 2's right, while W is held, sends right: player 2's, not player 1's.
    REQUIRE(NewHold(false, true, 0.0f, 1.0f, 0.707f, 0.707f));
    REQUIRE_FALSE(StickKeyActs(players, 0, mixed, StickDirection::Right, true, 0));
    // Player 2 letting go of right sends up again, held all along: not a press of player 1's.
    REQUIRE_FALSE(NewHold(true, true, 0.707f, 0.707f, 0.0f, 1.0f));
    REQUIRE_FALSE(StickKeyActs(players, 0, mixed, StickDirection::Up, false, 0));
    // The pointer: right is left out, up stays.
    REQUIRE(OwnStickPosition(players, 0, mixed, 0.707f, 0.707f, 0) ==
            std::pair<float, float>{0.0f, 0.707f});
    REQUIRE(OwnStickPosition(players, 0, mixed, -1.0f, 0.0f, 0) ==
            std::pair<float, float>{-1.0f, 0.0f});

    // Player 1's stick: up on W, the modifier on player 2's pad (scale 0.5).
    const std::string modifier = "engine:analog_from_button,up:engine$0keyboard$1code$087,"
                                 "modifier:engine$0sdl$1port$00$1guid$0x$1button$04";
    // W held, player 2 presses the modifier: the stick halves to 0.5, at the threshold a
    // direction is held above, so up is let go and no key is sent. Player 2 lets go: up again,
    // in the same direction, only longer: no new hold, so no key for player 1.
    REQUIRE_FALSE(NewHold(false, true, 0.0f, 0.5f, 0.0f, 1.0f));
    REQUIRE_FALSE(StickKeyActs(players, 0, modifier, StickDirection::Up, false, 0));
    // W pressed alone still moves the menu.
    REQUIRE(StickKeyActs(players, 0, modifier, StickDirection::Up, true, 0));
    // The pointer moves as far as without the modifier.
    REQUIRE(OwnStickPosition(players, 0, modifier, 0.0f, 0.5f, 0) ==
            std::pair<float, float>{0.0f, 1.0f});

    // A stick without parts on another player's pad counts as before, held or new.
    const std::string own = "engine:analog_from_button,up:engine$0keyboard$1code$087,"
                            "modifier:engine$0keyboard$1code$016";
    REQUIRE(StickKeyActs(players, 0, own, StickDirection::Up, false, 0));
    // A pad's own stick: its owner's, all of it.
    const std::string pad_stick = "engine:sdl,port:0,guid:x,axis_x:0,axis_y:1";
    REQUIRE_FALSE(StickKeyActs(players, 0, pad_stick, StickDirection::Up, true, 0));
    REQUIRE(StickKeyActs(players, 1, pad_stick, StickDirection::Up, false, 0));
    REQUIRE(OwnStickPosition(players, 0, pad_stick, 0.3f, 0.4f, 0) ==
            std::pair<float, float>{0.0f, 0.0f});
    // A direction turned the other way round is a new hold.
    REQUIRE(NewHold(false, true, 0.0f, 1.0f, 0.0f, -1.0f));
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
