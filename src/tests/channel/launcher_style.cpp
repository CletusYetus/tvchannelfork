// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <catch2/catch_test_macros.hpp>

#include "lichii/channel/launcher_style.h"

TEST_CASE("Style chooser appears once per release", "[channel][launcher_style]") {
    using Channel::NeverAsked;
    using Channel::ShouldAskLauncherStyle;
    // First start of any build.
    REQUIRE(ShouldAskLauncherStyle(457, NeverAsked, false, true));
    REQUIRE(ShouldAskLauncherStyle(0, NeverAsked, false, true));
    // Same release again: never.
    REQUIRE_FALSE(ShouldAskLauncherStyle(457, 457, false, true));
    REQUIRE_FALSE(ShouldAskLauncherStyle(0, 0, false, true));
    // A new release asks again, in either direction.
    REQUIRE(ShouldAskLauncherStyle(458, 457, false, true));
    REQUIRE(ShouldAskLauncherStyle(457, 458, false, true));
    REQUIRE(ShouldAskLauncherStyle(0, 457, false, true));
    // Never while a game is launched from the command line.
    REQUIRE_FALSE(ShouldAskLauncherStyle(457, NeverAsked, true, true));
    REQUIRE_FALSE(ShouldAskLauncherStyle(458, 457, true, true));
}

TEST_CASE("Other home screens are offered once while off", "[channel][launcher_style]") {
    using Channel::AlternatesAfterChoice;
    using Channel::EffectiveLauncherStyle;
    using Channel::NeverAsked;
    using Channel::ShouldAskLauncherStyle;
    // Off (the default): the chooser is offered on the first start that has it, a fresh start or
    // the first after updating, and never while a game is launched from the command line.
    REQUIRE(ShouldAskLauncherStyle(457, NeverAsked, false, false));
    REQUIRE(ShouldAskLauncherStyle(0, NeverAsked, false, false));
    REQUIRE_FALSE(ShouldAskLauncherStyle(457, NeverAsked, true, false));
    // Once answered, not again while off, at a release change either.
    REQUIRE_FALSE(ShouldAskLauncherStyle(457, 457, false, false));
    REQUIRE_FALSE(ShouldAskLauncherStyle(458, 457, false, false));
    REQUIRE_FALSE(ShouldAskLauncherStyle(0, 0, false, false));
    // Choosing Lichii's own home keeps them off; Basic or Channel turns them on. Once on, any
    // choice keeps them on.
    enum class Style { Classic, Spotlight, Channel };
    REQUIRE_FALSE(AlternatesAfterChoice(Style::Spotlight, Style::Spotlight, false));
    REQUIRE(AlternatesAfterChoice(Style::Classic, Style::Spotlight, false));
    REQUIRE(AlternatesAfterChoice(Style::Channel, Style::Spotlight, false));
    REQUIRE(AlternatesAfterChoice(Style::Spotlight, Style::Spotlight, true));
    REQUIRE(AlternatesAfterChoice(Style::Channel, Style::Spotlight, true));
    // A saved Basic or Channel style is not used while off.
    REQUIRE(EffectiveLauncherStyle(Style::Channel, Style::Spotlight, false) == Style::Spotlight);
    REQUIRE(EffectiveLauncherStyle(Style::Classic, Style::Spotlight, false) == Style::Spotlight);
    // On: the saved style and the chooser work as before.
    REQUIRE(EffectiveLauncherStyle(Style::Channel, Style::Spotlight, true) == Style::Channel);
    REQUIRE(ShouldAskLauncherStyle(457, NeverAsked, false, true));
}
