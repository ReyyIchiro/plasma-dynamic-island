import QtQuick
import org.kde.kirigami as Kirigami
import "logic.js" as L

// What the closed pill shows for a moment: a volume or brightness level, a power profile, a notification, a device, the charger, a picked colour, or a finished job.
Item {
    id: view

    property var alert: null
    property bool shown: false
    // Hovering a notification wraps its full title and body instead of eliding them.
    property bool expanded: false
    // Most height the pill may take on its screen; 0 leaves the card uncapped.
    property real maxHeight: 0
    // Keeps the last alert on screen while the pill fades back.
    property var a: ({ kind: "" })
    onAlertChanged: if (alert) a = alert
    // A notification's action button, by its key.
    signal buttonClicked(string key)
    readonly property bool hasButtons: a.kind === "notification" && !!a.buttons && a.buttons.length > 0
    readonly property bool notificationExpanded: expanded && shown && a.kind === "notification"
    readonly property var notificationLayout: L.notificationLayout(textColumn.height, hasButtons, maxHeight)
    readonly property real notificationHeight: notificationLayout.height
    readonly property bool notificationScrollable: notificationExpanded && notificationLayout.overflow

    anchors.fill: parent
    opacity: shown ? 1 : 0
    visible: opacity > 0
    Behavior on opacity {
        SequentialAnimation {
            PauseAnimation { duration: view.shown ? 90 : 0 }
            NumberAnimation { duration: view.shown ? 180 : 90 }
        }
    }

    Row {
        visible: view.a.kind === "volume" || view.a.kind === "brightness"
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        spacing: 10
        Kirigami.Icon {
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            source: view.a.kind === "brightness" ? "brightness-high-symbolic"
                  : view.a.muted ? "audio-volume-muted-symbolic" : "audio-volume-high-symbolic"
            color: palette.windowText
            isMask: true
        }
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - 16 - levelText.width - 2 * parent.spacing
            height: 6
            radius: 3
            color: palette.button
            Rectangle {
                width: parent.width * Math.min(1, Math.max(0, (view.a.value || 0) / 100))
                height: parent.height
                radius: 3
                color: view.a.muted ? palette.mid : palette.windowText
                Behavior on width { NumberAnimation { duration: 120 } }
            }
        }
        Text {
            id: levelText
            objectName: "alertLevelText"
            width: 28
            anchors.verticalCenter: parent.verticalCenter
            horizontalAlignment: Text.AlignRight
            text: Math.round(view.a.value || 0)
            color: palette.windowText
            font.pixelSize: 13
            font.weight: Font.DemiBold
            font.features: { "tnum": 1 }
        }
    }

    Item {
        objectName: "jobAlert"
        visible: view.a.kind === "job"
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        Kirigami.Icon {
            id: jobIcon
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            source: view.a.ok ? "emblem-success" : "emblem-error"
            color: view.a.ok ? "#30d158" : "#ff6b6b"
            isMask: true
        }
        Column {
            anchors.left: jobIcon.right
            anchors.leftMargin: 12
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: 3
            Text {
                objectName: "jobAlertTitle"
                width: parent.width
                text: view.a.title || ""
                color: view.a.ok ? palette.windowText : "#ff8a8a"
                font.pixelSize: 13
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            Text {
                objectName: "jobAlertBody"
                width: parent.width
                text: view.a.body || ""
                color: palette.placeholderText
                font.pixelSize: 12
                elide: Text.ElideRight
            }
        }
    }

    Item {
        id: notificationAlert
        objectName: "notificationAlert"
        visible: view.a.kind === "notification"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        anchors.topMargin: 8
        // The icon is 38 px, the action row + divider takes 43 px, and the wrapped text ends 7 px above.
        anchors.bottomMargin: view.hasButtons ? 43 : 7
        clip: true

        readonly property bool critical: (view.a.urgency || 0) >= 2
        readonly property bool scrollable: view.notificationScrollable
        readonly property real contentHeight: notificationContent.height
        property real scrollY: 0
        onScrollableChanged: if (!scrollable) scrollY = 0
        onVisibleChanged: if (!visible) scrollY = 0

        Connections {
            target: view
            function onAChanged() { notificationAlert.scrollY = 0 }
        }

        Item {
            id: notificationContent
            width: parent.width
            height: Math.max(38, 1 + textColumn.height)
            y: -notificationAlert.scrollY

            Rectangle {
                id: appTile
                objectName: "notificationIconTile"
                x: 0
                // Centered on the short card; taller wrapped text keeps the icon near its top.
                y: view.notificationExpanded && view.notificationLayout.wanted > (view.hasButtons ? 100 : 64)
                   ? 4 : 1 + (textColumn.height - height) / 2
                width: 38
                height: 38
                radius: 11
                color: Qt.rgba(palette.windowText.r, palette.windowText.g, palette.windowText.b, 0.07)
                border.width: 1
                border.color: notificationAlert.critical
                              ? Qt.rgba(1, 0.42, 0.42, 0.55)
                              : Qt.rgba(palette.windowText.r, palette.windowText.g, palette.windowText.b, 0.12)
                Kirigami.Icon {
                    anchors.centerIn: parent
                    width: 23
                    height: 23
                    source: view.a.icon || "preferences-desktop-notification-symbolic"
                    fallback: "preferences-desktop-notification-symbolic"
                }
                Rectangle {
                    objectName: "notificationUrgencyDot"
                    visible: notificationAlert.critical
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.rightMargin: -3
                    anchors.topMargin: -3
                    width: 10
                    height: 10
                    radius: 5
                    color: "#ff6b6b"
                    border.width: 2
                    border.color: palette.window
                }
            }
            Column {
                id: textColumn
                anchors.left: appTile.right
                anchors.leftMargin: 12
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.topMargin: 1
                spacing: 1
                Item {
                    width: parent.width
                    height: 11
                    Text {
                        objectName: "notificationApp"
                        anchors.left: parent.left
                        anchors.right: nowText.left
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: view.a.app || ""
                        color: palette.placeholderText
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }
                    Text {
                        id: nowText
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        text: "now"
                        color: palette.mid
                        font.pixelSize: 10
                        font.features: { "tnum": 1 }
                    }
                }
                Text {
                    objectName: "alertTitle"
                    width: parent.width
                    text: view.a.title || ""
                    color: palette.windowText
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    wrapMode: view.notificationExpanded ? Text.Wrap : Text.NoWrap
                    elide: view.notificationExpanded ? Text.ElideNone : Text.ElideRight
                }
                Text {
                    objectName: "alertBody"
                    visible: text !== ""
                    width: parent.width
                    text: view.a.body || ""
                    color: palette.placeholderText
                    font.pixelSize: 12
                    wrapMode: view.notificationExpanded ? Text.Wrap : Text.NoWrap
                    elide: view.notificationExpanded ? Text.ElideNone : Text.ElideRight
                }
            }
        }

        WheelHandler {
            enabled: notificationAlert.scrollable
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onWheel: event => {
                const pixel = event.pixelDelta.y
                const step = pixel !== 0 ? pixel : event.angleDelta.y * 0.4
                const most = Math.max(0, notificationContent.height - notificationAlert.height)
                notificationAlert.scrollY = Math.max(0, Math.min(most, notificationAlert.scrollY - step))
                event.accepted = true
            }
        }
    }

    Rectangle {
        objectName: "notificationScrollbar"
        visible: notificationAlert.scrollable
        anchors.right: parent.right
        anchors.rightMargin: 4
        y: 8 + (notificationAlert.height - height)
           * Math.max(0, Math.min(1, notificationAlert.scrollY / Math.max(1, notificationContent.height - notificationAlert.height)))
        width: 3
        height: Math.max(24, notificationAlert.height * notificationAlert.height / Math.max(1, notificationContent.height))
        radius: 1.5
        color: Qt.rgba(palette.windowText.r, palette.windowText.g, palette.windowText.b, 0.32)
    }

    Rectangle {
        objectName: "notificationDivider"
        visible: view.hasButtons
        anchors.left: parent.left
        anchors.leftMargin: 64
        anchors.right: parent.right
        anchors.rightMargin: 14
        anchors.bottom: notificationButtons.top
        anchors.bottomMargin: 5
        height: 1
        color: Qt.rgba(palette.windowText.r, palette.windowText.g, palette.windowText.b, 0.08)
    }

    Row {
        id: notificationButtons
        objectName: "notificationButtons"
        visible: view.hasButtons
        anchors.left: parent.left
        anchors.leftMargin: 64
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 8
        spacing: 8
        Repeater {
            model: view.hasButtons ? view.a.buttons : []
            delegate: Rectangle {
                id: button
                required property var modelData
                required property int index
                objectName: "notificationButton" + index
                width: Math.min(160, Math.max(58, label.implicitWidth + 28))
                height: 28
                radius: 14
                color: buttonArea.pressed
                       ? Qt.rgba(palette.windowText.r, palette.windowText.g, palette.windowText.b, 0.2)
                       : buttonArea.containsMouse
                         ? Qt.rgba(palette.windowText.r, palette.windowText.g, palette.windowText.b, 0.16)
                         : Qt.rgba(palette.windowText.r, palette.windowText.g, palette.windowText.b, 0.1)
                border.width: 1
                border.color: Qt.rgba(palette.windowText.r, palette.windowText.g, palette.windowText.b, buttonArea.containsMouse ? 0.18 : 0.1)
                Text {
                    id: label
                    anchors.centerIn: parent
                    width: Math.min(implicitWidth, button.width - 24)
                    text: modelData.label
                    color: palette.windowText
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                MouseArea {
                    id: buttonArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: view.buttonClicked(modelData.key)
                }
            }
        }
    }

    Row {
        objectName: "colorAlert"
        visible: view.a.kind === "color"
        anchors.centerIn: parent
        spacing: 9
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            radius: 8
            color: view.a.kind === "color" ? view.a.value : "transparent"
            border.color: Qt.rgba(palette.windowText.r, palette.windowText.g, palette.windowText.b, 0.25)
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: view.a.kind === "color" ? String(view.a.value).toUpperCase() : ""
            color: palette.windowText
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "Copied"
            color: palette.placeholderText
            font.pixelSize: 12
        }
    }

    Row {
        objectName: "powerAlert"
        visible: view.a.kind === "power"
        anchors.centerIn: parent
        spacing: 8
        readonly property string level: String(Math.round((view.a.value || 0) / 20) * 20).padStart(3, "0")
        Kirigami.Icon {
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            source: "battery-" + parent.level + (view.a.plugged ? "-charging" : "")
            color: view.a.plugged ? "#4ade80" : palette.windowText
            isMask: true
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: Math.round(view.a.value || 0) + "%"
            color: palette.windowText
            font.pixelSize: 13
            font.weight: Font.DemiBold
            font.features: { "tnum": 1 }
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: !view.a.plugged ? "On battery" : view.a.value >= 100 ? "Plugged in, full" : "Charging"
            color: palette.placeholderText
            font.pixelSize: 12
        }
    }

    Row {
        objectName: "profileAlert"
        visible: view.a.kind === "profile"
        anchors.centerIn: parent
        spacing: 8
        Kirigami.Icon {
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            source: view.a.icon || "speedometer-symbolic"
            color: view.a.tint || palette.windowText
            isMask: true
        }
        Text {
            objectName: "profileAlertName"
            width: Math.min(implicitWidth, 140)
            anchors.verticalCenter: parent.verticalCenter
            text: view.a.label || ""
            color: palette.windowText
            font.pixelSize: 13
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }
        Text {
            objectName: "profileAlertHint"
            anchors.verticalCenter: parent.verticalCenter
            text: "Power profile"
            color: palette.placeholderText
            font.pixelSize: 12
        }
    }

    Row {
        objectName: "eventAlert"
        visible: view.a.kind === "event"
        anchors.centerIn: parent
        spacing: 8
        Kirigami.Icon {
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            source: "view-calendar-symbolic"
            color: "#5aa9ff"
            isMask: true
        }
        Text {
            objectName: "eventAlertTitle"
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, view.a.link ? 140 : 190)
            text: view.a.title || ""
            color: palette.windowText
            font.pixelSize: 13
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: view.a.time || ""
            color: palette.placeholderText
            font.pixelSize: 12
        }
        Rectangle {
            visible: !!view.a.link
            anchors.verticalCenter: parent.verticalCenter
            width: joinText.implicitWidth + 16
            height: 20
            radius: 10
            color: "#30d158"
            Text {
                id: joinText
                anchors.centerIn: parent
                text: "Join"
                color: "black"
                font.pixelSize: 11
                font.weight: Font.DemiBold
            }
        }
    }

    Row {
        objectName: "quakeAlert"
        visible: view.a.kind === "quake"
        anchors.centerIn: parent
        spacing: 8
        Kirigami.Icon {
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            source: "dialog-warning"
            color: "#ff453a"
            isMask: true
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "M" + Number(view.a.magnitude || 0).toFixed(1) + " earthquake"
            color: palette.windowText
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }
        Text {
            objectName: "quakeAlertWhere"
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, 120)
            text: (view.a.km || 0) + " km · " + (view.a.place || "")
            color: palette.placeholderText
            font.pixelSize: 12
            elide: Text.ElideRight
        }
    }

    Row {
        objectName: "vpnAlert"
        visible: view.a.kind === "vpn"
        anchors.centerIn: parent
        spacing: 8
        Kirigami.Icon {
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            source: "network-vpn-symbolic"
            color: view.a.on ? "#4ade80" : "#ff9f0a"
            isMask: true
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, 140)
            text: view.a.name || "VPN"
            color: palette.windowText
            font.pixelSize: 13
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: view.a.on ? "connected" : "disconnected"
            color: palette.placeholderText
            font.pixelSize: 12
        }
    }

    Row {
        objectName: "memoryAlert"
        visible: view.a.kind === "memory" || view.a.kind === "heat"
        anchors.centerIn: parent
        spacing: 8
        Kirigami.Icon {
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            source: view.a.kind === "heat" ? "temperature-warm-symbolic" : "dialog-memory-symbolic"
            fallback: "dialog-warning"
            color: "#ff9f0a"
            isMask: true
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: view.a.kind === "heat" ? "Processor " + Math.round(view.a.value || 0) + "°C" : "Memory " + Math.round(view.a.value || 0) + "% full"
            color: palette.windowText
            font.pixelSize: 13
            font.weight: Font.DemiBold
            font.features: { "tnum": 1 }
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: view.a.kind === "heat" ? "running hot" : "close some apps"
            color: palette.placeholderText
            font.pixelSize: 12
        }
    }

    Row {
        objectName: "internetAlert"
        visible: view.a.kind === "internet"
        anchors.centerIn: parent
        spacing: 8
        Kirigami.Icon {
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            source: view.a.online ? "network-connect-symbolic" : "network-offline-symbolic"
            color: view.a.online ? "#4ade80" : "#ff9f0a"
            isMask: true
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: view.a.online ? "Back online" : "No internet"
            color: palette.windowText
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }
    }

    Row {
        objectName: "diskAlert"
        visible: view.a.kind === "disk"
        anchors.centerIn: parent
        spacing: 8
        Kirigami.Icon {
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            source: "drive-harddisk-symbolic"
            color: "#ff9f0a"
            isMask: true
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "Drive " + Math.round(view.a.value || 0) + "% full"
            color: palette.windowText
            font.pixelSize: 13
            font.weight: Font.DemiBold
            font.features: { "tnum": 1 }
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "Click to see why"
            color: palette.placeholderText
            font.pixelSize: 12
        }
    }

    Row {
        objectName: "prayerAlert"
        visible: view.a.kind === "prayer" || view.a.kind === "prayerSoon"
        anchors.centerIn: parent
        spacing: 8
        Kirigami.Icon {
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            source: "qrc:/data/prayer.svg"
            color: palette.accent
            isMask: true
        }
        Text {
            objectName: "prayerAlertName"
            anchors.verticalCenter: parent.verticalCenter
            text: view.a.name || ""
            color: palette.windowText
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }
        Text {
            objectName: "prayerAlertTime"
            anchors.verticalCenter: parent.verticalCenter
            text: view.a.time || ""
            color: palette.placeholderText
            font.pixelSize: 12
            font.features: { "tnum": 1 }
        }
    }

    Row {
        objectName: "numLockAlert"
        visible: view.a.kind === "numlock"
        anchors.centerIn: parent
        spacing: 8
        Kirigami.Icon {
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            source: "input-num-on"
            fallback: "input-keyboard-symbolic"
            color: view.a.on ? "#30d158" : palette.windowText
            isMask: true
        }
        Text {
            objectName: "numLockAlertText"
            anchors.verticalCenter: parent.verticalCenter
            text: view.a.on ? "Num Lock on" : "Num Lock off"
            color: palette.windowText
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }
    }

    Row {
        objectName: "capsLockAlert"
        visible: view.a.kind === "capslock"
        anchors.centerIn: parent
        spacing: 8
        Kirigami.Icon {
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            source: view.a.on ? "caps-on" : "caps-off"
            fallback: "input-keyboard-symbolic"
            color: view.a.on ? "#ff9f0a" : palette.windowText
            isMask: true
        }
        Text {
            objectName: "capsLockAlertText"
            anchors.verticalCenter: parent.verticalCenter
            text: view.a.on ? "Caps Lock on" : "Caps Lock off"
            color: palette.windowText
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }
    }

    Row {
        id: microphoneRow
        objectName: "microphoneAlert"
        visible: view.a.kind === "microphone"
        anchors.centerIn: parent
        spacing: 8
        readonly property bool muted: !!view.a.muted

        Kirigami.Icon {
            objectName: "microphoneAlertIcon"
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            source: microphoneRow.muted ? "microphone-sensitivity-muted-symbolic" : "audio-input-microphone-symbolic"
            fallback: "audio-input-microphone-symbolic"
            color: microphoneRow.muted ? "#ff9f0a" : "#30d158"
            isMask: true
        }
        Text {
            objectName: "microphoneAlertText"
            anchors.verticalCenter: parent.verticalCenter
            text: L.microphoneText(microphoneRow.muted)
            color: palette.windowText
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }
    }

    Row {
        id: privacyRow
        objectName: "privacyAlert"
        visible: view.a.kind === "privacy"
        anchors.centerIn: parent
        spacing: 8
        // Alerts recorded before on/off existed were always "started using".
        readonly property bool on: view.a.on !== false
        readonly property bool camera: view.a.device === "camera"

        Kirigami.Icon {
            objectName: "privacyAlertIcon"
            anchors.verticalCenter: parent.verticalCenter
            width: 16
            height: 16
            source: privacyRow.camera
                    ? (privacyRow.on ? "camera-web-symbolic" : "camera-off-symbolic")
                    : (privacyRow.on ? "audio-input-microphone-symbolic" : "microphone-sensitivity-muted-symbolic")
            fallback: privacyRow.camera ? "camera-web-symbolic" : "audio-input-microphone-symbolic"
            color: privacyRow.on ? "#ff9f0a" : palette.mid
            isMask: true
        }
        Text {
            objectName: "privacyAlertApp"
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, 120)
            text: view.a.app || ""
            textFormat: Text.PlainText
            color: palette.windowText
            font.pixelSize: 13
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }
        Text {
            objectName: "privacyAlertText"
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, 170)
            text: (privacyRow.on ? "is using the " : "stopped using the ")
                  + (privacyRow.camera ? "camera" : "microphone")
            color: palette.placeholderText
            font.pixelSize: 12
            elide: Text.ElideRight
        }
    }

    Item {
        id: deviceAlert
        objectName: "deviceAlert"
        visible: view.a.kind === "device"
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        anchors.topMargin: 6
        // status is explicit for new alerts; connected keeps older ones working.
        readonly property string state: view.a.status || (view.a.connected ? "connected" : "disconnected")
        readonly property bool failed: state === "failed"
        readonly property bool on: state === "connected"
        readonly property string errorText: view.a.error || view.a.message || "Connection failed"

        Rectangle {
            id: deviceCircle
            anchors.verticalCenter: parent.verticalCenter
            width: 44
            height: 44
            radius: 22
            color: deviceAlert.failed ? Qt.rgba(1, 0.27, 0.23, 0.16) : deviceAlert.on ? "#0b2a52" : palette.base
            border.color: deviceAlert.failed ? Qt.rgba(1, 0.42, 0.42, 0.55)
                        : deviceAlert.on ? "#2a5c99" : palette.button
            Kirigami.Icon {
                anchors.centerIn: parent
                width: 20
                height: 20
                source: (view.a.icon || "preferences-system-bluetooth") + "-symbolic"
                fallback: "preferences-system-bluetooth"
                color: deviceAlert.failed ? "#ff6b6b" : deviceAlert.on ? "#5aa9ff" : palette.mid
                isMask: true
            }
        }
        Column {
            anchors.left: deviceCircle.right
            anchors.leftMargin: 12
            anchors.right: badge.left
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            spacing: deviceAlert.failed ? 3 : 6
            Text {
                objectName: "deviceName"
                width: parent.width
                text: view.a.name || "Bluetooth device"
                textFormat: Text.PlainText
                color: deviceAlert.on || deviceAlert.failed ? palette.windowText : palette.placeholderText
                font.pixelSize: 14
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            Text {
                objectName: "deviceError"
                visible: deviceAlert.failed
                width: parent.width
                text: deviceAlert.errorText
                textFormat: Text.PlainText
                color: "#ff8a8a"
                font.pixelSize: 12
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            Row {
                visible: !deviceAlert.failed
                spacing: 8
                Rectangle {
                    id: batteryChip
                    readonly property bool low: view.a.battery >= 0 && view.a.battery <= 15
                    visible: view.a.battery >= 0
                    anchors.verticalCenter: parent.verticalCenter
                    width: chipRow.implicitWidth + 16
                    height: 22
                    radius: 11
                    color: palette.base
                    Row {
                        id: chipRow
                        anchors.centerIn: parent
                        spacing: 6
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 16
                            height: 8
                            radius: 2
                            color: "transparent"
                            border.color: batteryChip.low ? "#ff6b6b" : palette.mid
                            Rectangle {
                                x: 1.5
                                y: 1.5
                                width: Math.max(1, (parent.width - 3) * Math.max(0, view.a.battery) / 100)
                                height: parent.height - 3
                                radius: 1
                                color: batteryChip.low ? "#ff6b6b" : palette.windowText
                            }
                        }
                        Text {
                            objectName: "deviceBattery"
                            anchors.verticalCenter: parent.verticalCenter
                            text: view.a.battery + "%"
                            color: batteryChip.low ? "#ff8a8a" : palette.windowText
                            font.pixelSize: 12
                            font.features: { "tnum": 1 }
                        }
                    }
                }
                Text {
                    objectName: "deviceState"
                    anchors.verticalCenter: parent.verticalCenter
                    text: deviceAlert.on ? "Connected" : "Disconnected"
                    color: deviceAlert.on ? "#30d158" : palette.placeholderText
                    font.pixelSize: 12
                }
            }
        }
        Rectangle {
            id: badge
            objectName: "deviceBadge"
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: 22
            height: 22
            radius: 11
            color: deviceAlert.failed ? "#ff453a" : deviceAlert.on ? "#30d158" : palette.button
            Kirigami.Icon {
                objectName: "deviceBadgeIcon"
                anchors.centerIn: parent
                width: 12
                height: 12
                source: deviceAlert.failed ? "error-symbolic"
                      : deviceAlert.on ? "checkmark-symbolic" : "window-close-symbolic"
                fallback: "window-close-symbolic"
                color: deviceAlert.failed ? "#ffffff"
                     : deviceAlert.on ? "#000000" : palette.placeholderText
                isMask: true
            }
        }
    }
}
