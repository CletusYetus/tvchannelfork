// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "lichii/channel/restart_args.h"

using Args = std::vector<std::string>;

TEST_CASE("A restart keeps the session's options", "[channel][restart]") {
    using Channel::RestartArguments;
    REQUIRE(RestartArguments({}).empty());
    // Qt's own, with a value as the next token or after "=", with one dash or two.
    REQUIRE(RestartArguments({"-platform", "xcb"}) == Args{"-platform", "xcb"});
    REQUIRE(RestartArguments({"--platform=wayland", "-style", "fusion", "-reverse"}) ==
            Args{"--platform=wayland", "-style", "fusion", "-reverse"});
    // How Lichii runs: its configuration, the debugger port, fullscreen, the renderer.
    REQUIRE(RestartArguments({"-c", "my.ini", "-d", "6543", "-f", "-n"}) ==
            Args{"-c", "my.ini", "-d", "6543", "-f", "-n"});
    REQUIRE(RestartArguments({"--config=my.ini", "--debug", "6543", "--singlecore"}) ==
            Args{"--config=my.ini", "--debug", "6543", "--singlecore"});
    REQUIRE(RestartArguments({"-cmy.ini", "-x", "*:Debug", "--display", "1"}) ==
            Args{"-cmy.ini", "-x", "*:Debug", "--display", "1"});
}

TEST_CASE("A restart starts no content", "[channel][restart]") {
    using Channel::RestartArguments;
    // The game, however it is named, and anything after "--".
    REQUIRE(RestartArguments({"game.nsp"}).empty());
    REQUIRE(RestartArguments({"-g", "game.nsp", "-platform", "xcb"}) == Args{"-platform", "xcb"});
    REQUIRE(RestartArguments({"--game=game.nsp", "-ggame.nsp", "--game", "game.nsp"}).empty());
    REQUIRE(RestartArguments({"-f", "--", "-game-named-like-an-option.nsp"}) == Args{"-f"});
    // The game's arguments: -p reads its value and the token after it.
    REQUIRE(RestartArguments({"-p", "value", "args", "-f"}) == Args{"-f"});
    REQUIRE(RestartArguments({"--program", "args", "-f"}) == Args{"-f"});
    // The home menu, homebrew and the setup, and the NUP jobs.
    REQUIRE(RestartArguments({"-qlaunch", "-hlaunch", "-setup"}).empty());
    REQUIRE(RestartArguments({"--pack-nup", "dump", "out.nup", "--clear-nup-icon"}).empty());
    REQUIRE(RestartArguments({"--edit-nup", "a.nup", "--nup-name", "Name", "-s"}) == Args{"-s"});
    // The user chosen at the first start: the user may have switched since.
    REQUIRE(RestartArguments({"-u", "1", "-uPlayer", "--user=2", "-f"}) == Args{"-f"});
    // Several short options in one token: the ones kept stay together.
    REQUIRE(RestartArguments({"-fnu", "1"}) == Args{"-fn"});
    REQUIRE(RestartArguments({"-fc", "my.ini"}) == Args{"-fc", "my.ini"});
    REQUIRE(RestartArguments({"-hv"}).empty());
}
