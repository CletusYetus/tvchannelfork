// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <array>
#include <atomic>
#include <mutex>
#include <string>
#include <utility>

#include <QCoreApplication>
#include <QTimer>

#include "common/input.h"
#include "common/param_package.h"
#include "common/settings.h"
#include "lichii/channel/own_sticks.h"

namespace Channel::OwnSticks {

namespace {

constexpr std::size_t Records = Players::HandheldIndex + 1;
constexpr std::size_t Sticks = Settings::NativeAnalog::NumAnalogs;
constexpr int RefreshMs = 250;

// A part of a stick made from buttons, read through an input device of its own. The device's
// callback shares `pressed`, so a press it is still delivering finds it however they go.
struct Part {
    std::shared_ptr<std::atomic<bool>> pressed = std::make_shared<std::atomic<bool>>(false);
    std::unique_ptr<Common::Input::InputDevice> device;
};

// A stick that doesn't move for its player as the emulated one does. Of a stick made from buttons,
// only this player's parts are read, in StickParts' order: another player's are never pressed
// here. A stick on another player's controller has none, so it never moves.
struct Stick {
    std::array<std::unique_ptr<Part>, 5> parts;
    double modifier_scale = 0.5;
};

using Table = std::array<std::array<std::unique_ptr<Stick>, Sticks>, Records>;

struct State {
    // Guards `table` for Read. Never held while input devices are made or let go: an input engine
    // calls Read while it holds its own lock, which making or letting go of a device takes.
    std::mutex mutex;
    Table table;
    // GUI thread only: the records the table was built from.
    std::optional<std::array<Settings::PlayerInput, 10>> seen;
    QTimer* timer = nullptr;
    std::size_t users = 0;
};

// Never destroyed: the input engines are gone by then.
State& GetState() {
    static State* const state = new State;
    return *state;
}

bool SameBindings(const Settings::PlayerInput& a, const Settings::PlayerInput& b) {
    return a.connected == b.connected && a.buttons == b.buttons && a.analogs == b.analogs &&
           a.motions == b.motions;
}

Table Build(const std::array<Settings::PlayerInput, 10>& players) {
    constexpr std::size_t a = Settings::NativeButton::A;
    constexpr std::array<const char*, 5> names{"up", "down", "left", "right", "modifier"};
    Table table;
    for (std::size_t record = 0; record < Records; ++record) {
        const int player = record == Players::HandheldIndex ? 0 : static_cast<int>(record);
        for (std::size_t s = 0; s < Sticks; ++s) {
            const std::string& binding = players[record].analogs[s];
            if (!Players::HasParam(binding, "engine", "analog_from_button")) {
                if (Players::InputReadsOthersPad(players, player, binding, a)) {
                    table[record][s] = std::make_unique<Stick>();
                }
                continue;
            }
            const Players::StickParts others =
                Players::OthersStickParts(players, player, binding, a);
            if (!Players::AnyPart(others)) {
                continue;
            }
            auto stick = std::make_unique<Stick>();
            const Common::ParamPackage params(binding);
            stick->modifier_scale = static_cast<double>(params.Get("modifier_scale", 0.5f));
            const std::array<bool, 5> theirs{others.up, others.down, others.left, others.right,
                                             others.modifier};
            for (std::size_t p = 0; p < names.size(); ++p) {
                const std::string input = params.Get(names[p], "");
                if (theirs[p] || input.empty() || input == "[empty]") {
                    continue;
                }
                auto part = std::make_unique<Part>();
                part->device = Common::Input::CreateInputDeviceFromString(input);
                // As the emulated stick reads them: the modifier may be inverted.
                Common::Input::InputCallback callback{
                    .on_change =
                        [pressed = part->pressed](const Common::Input::CallbackStatus& status) {
                            *pressed = status.button_status.value;
                        },
                };
                if (p == 4) {
                    callback.on_change =
                        [pressed = part->pressed](const Common::Input::CallbackStatus& status) {
                            const auto& button = status.button_status;
                            *pressed = button.inverted ? !button.value : button.value;
                        };
                }
                part->device->SetCallback(std::move(callback));
                stick->parts[p] = std::move(part);
            }
            table[record][s] = std::move(stick);
        }
    }
    return table;
}

void Release() {
    State& state = GetState();
    if (--state.users > 0) {
        return;
    }
    state.timer->stop();
    state.seen.reset();
    Table old;
    {
        std::scoped_lock<std::mutex> lock{state.mutex};
        std::swap(old, state.table);
    }
}

} // namespace

std::shared_ptr<void> Use() {
    State& state = GetState();
    if (state.users++ == 0) {
        if (state.timer == nullptr) {
            state.timer = new QTimer(QCoreApplication::instance());
            state.timer->setInterval(RefreshMs);
            QObject::connect(state.timer, &QTimer::timeout, [] { Refresh(); });
        }
        state.timer->start();
    }
    Refresh();
    return std::shared_ptr<void>(nullptr, [](void*) { Release(); });
}

void Refresh() {
    State& state = GetState();
    if (state.users == 0) {
        return;
    }
    const auto& players = Settings::values.players.GetValue();
    if (state.seen &&
        std::equal(players.begin(), players.end(), state.seen->begin(), SameBindings)) {
        return;
    }
    state.seen = players;
    Table table = Build(players);
    {
        std::scoped_lock<std::mutex> lock{state.mutex};
        std::swap(table, state.table);
    }
    // The old table goes here, outside the lock: see State::mutex.
}

std::optional<Players::OwnStick> Read(std::size_t record, std::size_t stick) {
    if (record >= Records || stick >= Sticks) {
        return std::nullopt;
    }
    State& state = GetState();
    std::scoped_lock<std::mutex> lock{state.mutex};
    const Stick* const entry = state.table[record][stick].get();
    if (entry == nullptr) {
        return std::nullopt;
    }
    Players::StickParts pressed;
    const std::array<bool*, 5> fields{&pressed.up, &pressed.down, &pressed.left, &pressed.right,
                                      &pressed.modifier};
    for (std::size_t p = 0; p < fields.size(); ++p) {
        if (Part* const part = entry->parts[p].get()) {
            // As the input engine holds it now: its own callbacks may not have reached ours yet.
            part->device->ForceUpdate();
            *fields[p] = *part->pressed;
        }
    }
    return Players::OwnButtonStick(pressed, {}, static_cast<float>(entry->modifier_scale));
}

ControllerNavigation::StickReader ForNavigation() {
    return [use = Use()](std::size_t record,
                         std::size_t stick) -> std::optional<Common::Input::StickStatus> {
        const auto own = Read(record, stick);
        if (!own) {
            return std::nullopt;
        }
        Common::Input::StickStatus status{};
        status.x.value = own->x;
        status.y.value = own->y;
        status.left = own->left;
        status.right = own->right;
        status.up = own->up;
        status.down = own->down;
        return status;
    };
}

} // namespace Channel::OwnSticks
