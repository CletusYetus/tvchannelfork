// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>

// Pure rules for the home screen style chooser, kept free of Qt so they can be unit-tested.
namespace Channel {

// launcher_style_asked_release before the chooser was ever shown.
inline constexpr std::uint32_t NeverAsked = 0xFFFFFFFFu;

// Whether the style chooser should appear at this start. Never while launching a game from the
// command line. On the first start that has it (the chooser was never shown), it appears once
// whether or not the other home screens are turned on, with Lichii's own home selected, so
// choosing that keeps the home as it was. With them on, it appears again whenever the release
// number changes. Local builds carry release 0, so they ask once and then remember 0.
[[nodiscard]] constexpr bool ShouldAskLauncherStyle(std::uint32_t build, std::uint32_t asked,
                                                    bool launching_content,
                                                    bool alternates_enabled) {
    if (launching_content) {
        return false;
    }
    return asked == NeverAsked || (alternates_enabled && asked != build);
}

// Whether the other home screens are on after choosing `chosen` in the chooser: any home but
// Lichii's own (`standard`) comes with them, so choosing one turns them on. Choosing Lichii's own
// leaves them as they were.
template <typename Style>
[[nodiscard]] constexpr bool AlternatesAfterChoice(Style chosen, Style standard,
                                                   bool alternates_enabled) {
    return alternates_enabled || chosen != standard;
}

// The home screen to show: the saved one only when the other home screens are turned on. Style
// stands for Settings::LauncherStyle, kept generic so this stays free of the settings headers.
template <typename Style>
[[nodiscard]] constexpr Style EffectiveLauncherStyle(Style saved, Style standard,
                                                     bool alternates_enabled) {
    return alternates_enabled ? saved : standard;
}

} // namespace Channel
