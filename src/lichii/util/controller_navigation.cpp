// SPDX-License-Identifier: GPL-2.0-or-later

#include "common/settings_input.h"
#include "hid_core/frontend/emulated_controller.h"
#include "hid_core/hid_core.h"
#include "lichii/util/controller_navigation.h"

namespace {
// The handheld's record in Settings::values.players.
constexpr std::size_t HandheldRecord = 8;
} // namespace

ControllerNavigation::ControllerNavigation(Core::HID::HIDCore& hid_core, QWidget* parent) {
    player1_controller = hid_core.GetEmulatedController(Core::HID::NpadIdType::Player1);
    handheld_controller = hid_core.GetEmulatedController(Core::HID::NpadIdType::Handheld);
    Core::HID::ControllerUpdateCallback engine_callback{
        .on_change = [this](Core::HID::ControllerTriggerType type) { ControllerUpdateEvent(type); },
        .is_npad_service = false,
    };
    player1_callback_key = player1_controller->SetCallback(engine_callback);
    handheld_callback_key = handheld_controller->SetCallback(engine_callback);
    is_controller_set = true;
}

ControllerNavigation::~ControllerNavigation() {
    UnloadController();
}

void ControllerNavigation::UnloadController() {
    if (is_controller_set) {
        player1_controller->DeleteCallback(player1_callback_key);
        handheld_controller->DeleteCallback(handheld_callback_key);
        is_controller_set = false;
    }
}

void ControllerNavigation::SetConnectedOnly(bool connected_only_) {
    connected_only = connected_only_;
}

bool ControllerNavigation::ReadsPlayer1() const {
    return !connected_only || Settings::values.players.GetValue()[0].connected;
}

bool ControllerNavigation::ReadsHandheld(bool sticks) const {
    if (connected_only) {
        return Settings::values.players.GetValue()[HandheldRecord].connected;
    }
    // A disconnected handheld still reads its mapping: its sticks count only while it is
    // connected. Its buttons always counted.
    return !sticks || handheld_controller->IsConnected();
}

Settings::NativeButton::Values ControllerNavigation::EnterButton(Core::HID::NpadStyleIndex type) {
    using Core::HID::NpadStyleIndex;
    if (type == NpadStyleIndex::JoyconLeft) {
        return Settings::NativeButton::DDown;
    }
    if (type == NpadStyleIndex::JoyconRight) {
        return Settings::NativeButton::X;
    }
    if (type == NpadStyleIndex::Fullkey || type == NpadStyleIndex::JoyconDual ||
        type == NpadStyleIndex::Handheld || type == NpadStyleIndex::GameCube) {
        return Settings::NativeButton::A;
    }
    return Settings::NativeButton::NumButtons;
}

void ControllerNavigation::Send(Qt::Key key, int input, int records) {
    emit TriggerKeyboardEvent(key);
    emit TriggerKeyboardEventFrom(key, input, records);
}

void ControllerNavigation::TriggerButton(Settings::NativeButton::Values native_button,
                                         Qt::Key key) {
    if (button_values[native_button].value && !button_values[native_button].locked) {
        Send(key, native_button, button_records[native_button]);
    }
}

void ControllerNavigation::ControllerUpdateEvent(Core::HID::ControllerTriggerType type) {
    std::scoped_lock lock{mutex};
    if (!Settings::values.controller_navigation) {
        return;
    }
    if (type == Core::HID::ControllerTriggerType::Button) {
        ControllerUpdateButton();
        return;
    }

    if (type == Core::HID::ControllerTriggerType::Stick) {
        ControllerUpdateStick();
        return;
    }
}

void ControllerNavigation::ControllerUpdateButton() {
    const bool player1 = ReadsPlayer1();
    const bool handheld = ReadsHandheld(false);
    // Player 1 playing on the handheld moves as the handheld does.
    const auto controller_type = (player1 || !handheld ? player1_controller : handheld_controller)
                                     ->GetNpadStyleIndex();
    const auto& player1_buttons = player1_controller->GetButtonsValues();
    const auto& handheld_buttons = handheld_controller->GetButtonsValues();

    for (std::size_t i = 0; i < player1_buttons.size(); ++i) {
        const bool button =
            (player1 && player1_buttons[i].value) || (handheld && handheld_buttons[i].value);
        button_records[i] = (player1 && player1_buttons[i].value ? 1 : 0) |
                            (handheld && handheld_buttons[i].value ? 2 : 0);
        // Trigger only once
        button_values[i].locked = button == button_values[i].value;
        button_values[i].value = button;
    }

    switch (controller_type) {
    case Core::HID::NpadStyleIndex::Fullkey:
    case Core::HID::NpadStyleIndex::JoyconDual:
    case Core::HID::NpadStyleIndex::Handheld:
    case Core::HID::NpadStyleIndex::GameCube:
        TriggerButton(Settings::NativeButton::A, Qt::Key_Enter);
        TriggerButton(Settings::NativeButton::B, Qt::Key_Escape);
        TriggerButton(Settings::NativeButton::DDown, Qt::Key_Down);
        TriggerButton(Settings::NativeButton::DLeft, Qt::Key_Left);
        TriggerButton(Settings::NativeButton::DRight, Qt::Key_Right);
        TriggerButton(Settings::NativeButton::DUp, Qt::Key_Up);
        break;
    case Core::HID::NpadStyleIndex::JoyconLeft:
        TriggerButton(Settings::NativeButton::DDown, Qt::Key_Enter);
        TriggerButton(Settings::NativeButton::DLeft, Qt::Key_Escape);
        break;
    case Core::HID::NpadStyleIndex::JoyconRight:
        TriggerButton(Settings::NativeButton::X, Qt::Key_Enter);
        TriggerButton(Settings::NativeButton::A, Qt::Key_Escape);
        break;
    default:
        break;
    }
}

void ControllerNavigation::ControllerUpdateStick() {
    const bool player1 = ReadsPlayer1();
    const bool handheld = ReadsHandheld(true);
    const auto controller_type = (player1 || !handheld ? player1_controller : handheld_controller)
                                     ->GetNpadStyleIndex();
    const auto& player1_sticks = player1_controller->GetSticksValues();
    const auto& handheld_sticks = handheld_controller->GetSticksValues();
    // Only the stick that navigates for this controller: the other one moving or letting go
    // doesn't repeat a held direction.
    const std::size_t navigating = controller_type == Core::HID::NpadStyleIndex::JoyconRight
                                       ? Settings::NativeAnalog::RStick
                                       : Settings::NativeAnalog::LStick;
    bool update = false;

    for (std::size_t i = 0; i < player1_sticks.size(); ++i) {
        const Common::Input::StickStatus stick{
            .left = (player1 && player1_sticks[i].left) || (handheld && handheld_sticks[i].left),
            .right =
                (player1 && player1_sticks[i].right) || (handheld && handheld_sticks[i].right),
            .up = (player1 && player1_sticks[i].up) || (handheld && handheld_sticks[i].up),
            .down = (player1 && player1_sticks[i].down) || (handheld && handheld_sticks[i].down),
        };
        // Trigger only once
        if (i == navigating &&
            (stick.down != stick_values[i].down || stick.left != stick_values[i].left ||
             stick.right != stick_values[i].right || stick.up != stick_values[i].up)) {
            update = true;
        }
        stick_values[i] = stick;
    }

    if (!update) {
        return;
    }
    const auto moved = [](const Common::Input::StickStatus& stick) {
        return stick.left || stick.right || stick.up || stick.down;
    };
    const int records = (player1 && moved(player1_sticks[navigating]) ? 1 : 0) |
                        (handheld && moved(handheld_sticks[navigating]) ? 2 : 0);
    const auto send = [&](Qt::Key key) {
        Send(key, static_cast<int>(Settings::NativeButton::NumButtons + navigating), records);
    };

    switch (controller_type) {
    case Core::HID::NpadStyleIndex::Fullkey:
    case Core::HID::NpadStyleIndex::JoyconDual:
    case Core::HID::NpadStyleIndex::Handheld:
    case Core::HID::NpadStyleIndex::GameCube:
        if (stick_values[Settings::NativeAnalog::LStick].down) {
            send(Qt::Key_Down);
            return;
        }
        if (stick_values[Settings::NativeAnalog::LStick].left) {
            send(Qt::Key_Left);
            return;
        }
        if (stick_values[Settings::NativeAnalog::LStick].right) {
            send(Qt::Key_Right);
            return;
        }
        if (stick_values[Settings::NativeAnalog::LStick].up) {
            send(Qt::Key_Up);
            return;
        }
        break;
    case Core::HID::NpadStyleIndex::JoyconLeft:
        if (stick_values[Settings::NativeAnalog::LStick].left) {
            send(Qt::Key_Down);
            return;
        }
        if (stick_values[Settings::NativeAnalog::LStick].up) {
            send(Qt::Key_Left);
            return;
        }
        if (stick_values[Settings::NativeAnalog::LStick].down) {
            send(Qt::Key_Right);
            return;
        }
        if (stick_values[Settings::NativeAnalog::LStick].right) {
            send(Qt::Key_Up);
            return;
        }
        break;
    case Core::HID::NpadStyleIndex::JoyconRight:
        if (stick_values[Settings::NativeAnalog::RStick].right) {
            send(Qt::Key_Down);
            return;
        }
        if (stick_values[Settings::NativeAnalog::RStick].down) {
            send(Qt::Key_Left);
            return;
        }
        if (stick_values[Settings::NativeAnalog::RStick].up) {
            send(Qt::Key_Right);
            return;
        }
        if (stick_values[Settings::NativeAnalog::RStick].left) {
            send(Qt::Key_Up);
            return;
        }
        break;
    default:
        break;
    }
}
