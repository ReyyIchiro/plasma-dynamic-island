import QtQuick
import QtQuick.Controls as QQC
import org.kde.kirigami as Kirigami
import "logic.js" as L

Row {
    id: quick

    spacing: 6
    // SystemStatus, or a stand-in in tests.
    property var status: ({
        battery: -1, charging: false, volume: 0, muted: false,
        wifi: false, bluetooth: false, dnd: false, keepAwake: false,
        toggleMute: function() {}, changeVolume: function() {}, setWifi: function() {},
        setBluetooth: function() {}, setDnd: function() {}, setKeepAwake: function() {},
        screenshot: function() {}, lock: function() {}
    })
    // WifiNetworks and BluetoothWatcher, handed to the popups.
    property var wifi: null
    property var bluetooth: null
    // objectName suffixes ("volume", "wifi", ...) of buttons to leave out.
    property var hidden: []
    // Connected Bluetooth devices: the emptiest battery shows as a badge on the Bluetooth button.
    property var devices: []
    readonly property var btSummary: L.bluetoothSummary(devices)
    // A tab the panel should switch to (the volume button opens the mixer).
    signal tabRequested(string tab)
    // The Wi-Fi password field asks for keys while it is shown, and keeps the island open while focused.
    readonly property bool wantsKeyboard: (wifiPopup && wifiPopup.wantsKeyboard) || (btPopup && btPopup.wantsKeyboard) || false
    readonly property bool typing: (wifiPopup && wifiPopup.typing) || (btPopup && btPopup.typing) || false
    readonly property bool popupHovered: (wifiPopup && wifiPopup.popupHovered) || (btPopup && btPopup.popupHovered) || false
    // Bottom of whichever quick popup is open, relative to this row, so the panel can make room for it.
    readonly property real popupBottom: Math.max(wifiPopup.opened ? wifiPopup.y + wifiPopup.height : 0,
                                                 btPopup.opened ? btPopup.y + btPopup.height : 0)

    Rectangle {
        visible: quick.status.battery >= 0 && !quick.hidden.includes("battery")
        anchors.verticalCenter: parent.verticalCenter
        width: battRow.implicitWidth + 24
        height: 30
        radius: 15
        color: palette.base

        Row {
            id: battRow
            anchors.centerIn: parent
            spacing: 6
            Kirigami.Icon {
                anchors.verticalCenter: parent.verticalCenter
                width: 16
                height: 16
                readonly property int level: Math.round(quick.status.battery / 20) * 20
                source: "battery-" + String(level).padStart(3, "0") + (quick.status.charging ? "-charging" : "")
                color: palette.windowText
                isMask: true
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: quick.status.battery + "%"
                color: palette.windowText
                font.pixelSize: 12
            }
        }
    }

    QuickButton {
        objectName: "qb-volume"
        label: "Sound mixer · " + (quick.status.muted ? "muted" : quick.status.volume + "%") + " (scroll to change, right-click to " + (quick.status.muted ? "unmute" : "mute") + ")"
        iconName: quick.status.muted ? "audio-volume-muted" : "audio-volume-high"
        onClicked: quick.tabRequested("mixer")
        onRightClicked: quick.status.toggleMute()
        property int wheelAccum: 0
        onScrolled: delta => {
            const r = L.wheelSteps(wheelAccum, delta)
            wheelAccum = r.accum
            if (r.steps !== 0)
                quick.status.changeVolume(r.steps * 5)
            levelTimer.restart()
        }
        // While scrolling, the level shows in a bubble: a tooltip hides as soon as the wheel turns.
        showTip: !levelTimer.running
        Timer {
            id: levelTimer
            interval: 1500
        }
        Rectangle {
            objectName: "volumeBubble"
            visible: levelTimer.running
            anchors.top: parent.bottom
            anchors.topMargin: 8
            anchors.horizontalCenter: parent.horizontalCenter
            width: 96
            height: 30
            radius: 15
            z: 50
            color: palette.alternateBase
            border.color: palette.dark
            Row {
                anchors.centerIn: parent
                spacing: 8
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 44
                    height: 4
                    radius: 2
                    color: palette.button
                    Rectangle {
                        width: quick.status.muted ? 0 : parent.width * Math.min(100, quick.status.volume) / 100
                        height: parent.height
                        radius: parent.radius
                        color: palette.accent
                    }
                }
                Text {
                    objectName: "volumeBubbleText"
                    anchors.verticalCenter: parent.verticalCenter
                    text: quick.status.muted ? "Muted" : quick.status.volume + "%"
                    color: palette.windowText
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                    font.features: { "tnum": 1 }
                }
            }
        }
    }
    QuickButton {
        objectName: "qb-wifi"
        label: "Wi-Fi · " + (quick.status.wifi ? "on" : "off") + " (click for networks, right-click to turn " + (quick.status.wifi ? "off" : "on") + ")"
        on: quick.status.wifi
        iconName: quick.status.wifi ? "network-wireless" : "network-wireless-disconnected"
        onClicked: wifiPopup.open()
        onRightClicked: quick.status.setWifi(!quick.status.wifi)
        WifiPopup {
            id: wifiPopup
            objectName: "wifiPopup"
            backend: quick.wifi
            y: parent.height + 8
            x: parent.width - width
            // Popups live in the window overlay, outside Island's item tree, so they do not
            // inherit its palette; share the row's palette (from Island) explicitly.
            palette: quick.palette
            onPowerRequested: on => quick.status.setWifi(on)
        }
    }
    QuickButton {
        objectName: "qb-bluetooth"
        label: quick.btSummary.label + " (click for devices, right-click to turn " + (quick.status.bluetooth ? "off" : "on") + ")"
        badge: quick.btSummary.badge
        on: quick.status.bluetooth
        iconName: "network-bluetooth-activated"
        onClicked: btPopup.open()
        onRightClicked: quick.status.setBluetooth(!quick.status.bluetooth)
        BluetoothDevices {
            id: btPopup
            objectName: "btPopup"
            backend: quick.bluetooth
            y: parent.height + 8
            x: parent.width - width
            // See WifiPopup: overlay popups need Island's palette passed in explicitly.
            palette: quick.palette
            onPowerRequested: on => quick.status.setBluetooth(on)
        }
    }
    QuickButton {
        objectName: "qb-dnd"
        label: "Do not disturb"
        on: quick.status.dnd
        iconName: "notifications-disabled"
        onClicked: quick.status.setDnd(!quick.status.dnd)
    }
    QuickButton {
        objectName: "qb-awake"
        label: "Keep screen awake"
        on: quick.status.keepAwake
        iconName: "system-suspend-inhibited"
        onClicked: quick.status.setKeepAwake(!quick.status.keepAwake)
    }
    QuickButton {
        objectName: "qb-screenshot"
        label: "Screenshot"
        iconName: "camera-photo-symbolic"
        onClicked: quick.status.screenshot()
    }
    QuickButton {
        objectName: "qb-lock"
        label: "Lock screen"
        iconName: "system-lock-screen-symbolic"
        onClicked: quick.status.lock()
    }

    component QuickButton: Rectangle {
        id: button
        property string iconName
        property string label
        property bool on: false
        property string badge: ""
        property bool showTip: true
        signal clicked()
        signal rightClicked()
        signal scrolled(int delta)

        visible: !quick.hidden.includes(objectName.slice(3))
        anchors.verticalCenter: parent.verticalCenter
        width: 30
        height: 30
        radius: 15
        color: on ? palette.accent : palette.base

        Kirigami.Icon {
            anchors.centerIn: parent
            width: 15
            height: 15
            source: button.iconName
            color: parent.on ? "#ffffff" : palette.windowText
            isMask: true
        }
        Rectangle {
            visible: button.badge !== ""
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: -4
            anchors.bottomMargin: -3
            width: Math.max(16, badgeText.implicitWidth + 6)
            height: 13
            radius: 6.5
            color: Number(button.badge) <= 15 ? "#ff6b6b" : palette.button
            border.color: palette.window
            Text {
                id: badgeText
                anchors.centerIn: parent
                text: button.badge
                color: Number(button.badge) <= 15 ? "#ffffff" : palette.windowText
                font.pixelSize: 8
                font.weight: Font.Bold
            }
        }
        MouseArea {
            id: area
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onClicked: mouse => mouse.button === Qt.RightButton ? button.rightClicked() : button.clicked()
            onWheel: wheel => button.scrolled(L.scrollAmount(wheel.angleDelta.y, wheel.inverted))
        }
        QQC.ToolTip.visible: area.containsMouse && button.showTip
        QQC.ToolTip.text: button.label
        QQC.ToolTip.delay: 500
    }
}
