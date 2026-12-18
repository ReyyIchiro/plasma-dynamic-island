import QtQuick
import QtQuick.Controls as QQC
import org.kde.kirigami as Kirigami

// Wi-Fi networks and their controls, shown from the Wi-Fi quick button.
QQC.Popup {
    id: popup

    // WifiNetworks, or a stand-in in tests. Everything here goes through its Q_INVOKABLEs.
    property var backend: null
    property bool activeRequested: false
    property string pendingSsid: ""
    property string pendingPath: ""

    readonly property bool passwordPrompt: pendingSsid !== ""
    // The password field needs the island's keyboard while it is shown.
    readonly property bool wantsKeyboard: passwordPrompt
    readonly property bool typing: passwordField.activeFocus
    readonly property bool powered: backend !== null && backend.enabled
    readonly property var networks: backend !== null && backend.networks ? backend.networks : []
    // QQC.Popup lives in the window overlay, outside Island's item tree, so Island needs its own
    // hover state to keep the panel open while the pointer is over the popup.
    readonly property bool popupHovered: popupHover.hovered

    // The radio itself lives in SystemStatus so the quick button and idle internet check follow it.
    signal powerRequested(bool on)

    padding: 12
    width: 320
    modal: false
    focus: passwordPrompt
    closePolicy: QQC.Popup.CloseOnEscape | QQC.Popup.CloseOnPressOutside
    background: Rectangle {
        radius: 14
        color: palette.alternateBase
        border.color: palette.dark
    }

    function signalIcon(strength) {
        if (strength >= 75)
            return "network-wireless-signal-excellent"
        if (strength >= 50)
            return "network-wireless-signal-good"
        if (strength >= 25)
            return "network-wireless-signal-ok"
        if (strength > 0)
            return "network-wireless-signal-weak"
        return "network-wireless-signal-none"
    }

    function cancelPassword() {
        pendingSsid = ""
        pendingPath = ""
        passwordField.text = ""
    }

    function askPassword(network) {
        pendingSsid = network.ssid
        pendingPath = network.path
        passwordField.text = ""
    }

    function submitPassword() {
        if (backend === null || pendingSsid === "")
            return
        const password = passwordField.text
        backend.connectNetwork(pendingSsid, pendingPath, password)
        cancelPassword()
    }

    function activate(network) {
        if (backend === null)
            return
        if (network.connected) {
            backend.disconnectNetwork()
        } else if (network.needsPassword && (!network.saved || (backend.error || "").toLowerCase().includes("password"))) {
            // A saved profile normally reuses its secret; after a password failure, offer a new one.
            askPassword(network)
        } else {
            backend.connectNetwork(network.ssid, network.path, "")
        }
    }

    onAboutToShow: {
        cancelPassword()
        activeRequested = true
        if (backend !== null) {
            backend.clearError()
            backend.setActive(true)
        }
    }
    onAboutToHide: {
        cancelPassword()
        activeRequested = false
        if (backend !== null)
            backend.setActive(false)
    }
    Component.onDestruction: {
        if (activeRequested && backend !== null)
            backend.setActive(false)
        cancelPassword()
    }

    contentItem: Column {
        id: contentItem
        spacing: 8
        HoverHandler {
            id: popupHover
            margin: popup.padding
        }

        Item {
            width: parent.width
            height: 24
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: "WI-FI"
                color: palette.placeholderText
                font.pixelSize: 11
                font.weight: Font.DemiBold
                font.letterSpacing: 0.6
            }
            Row {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: 6
                Text {
                    objectName: "wifiScanning"
                    anchors.verticalCenter: parent.verticalCenter
                    visible: popup.backend !== null && popup.backend.scanning
                    text: "Scanning…"
                    color: palette.placeholderText
                    font.pixelSize: 11
                }
                Rectangle {
                    width: 24
                    height: 24
                    radius: 12
                    color: refreshArea.containsMouse ? palette.button : "transparent"
                    opacity: popup.powered ? 1 : 0.45
                    Kirigami.Icon {
                        anchors.centerIn: parent
                        width: 14
                        height: 14
                        source: "view-refresh-symbolic"
                        color: palette.windowText
                        isMask: true
                    }
                    MouseArea {
                        id: refreshArea
                        objectName: "wifiRefresh"
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: popup.powered
                        onClicked: {
                            if (popup.backend === null)
                                return
                            popup.backend.refresh()
                            popup.backend.startScan()
                        }
                    }
                }
                PowerSwitch {
                    anchors.verticalCenter: parent.verticalCenter
                    areaName: "wifiPower"
                    on: popup.powered
                    interactive: popup.backend !== null && popup.backend.available !== false
                    onToggled: popup.powerRequested(!popup.powered)
                }
            }
        }

        Text {
            objectName: "wifiError"
            visible: popup.backend !== null && popup.backend.error !== ""
            width: parent.width
            text: popup.backend !== null ? popup.backend.error : ""
            color: "#ff6b6b"
            font.pixelSize: 11
            wrapMode: Text.Wrap
            maximumLineCount: 4
            elide: Text.ElideRight
        }

        Text {
            objectName: "wifiOff"
            visible: popup.backend !== null && !popup.backend.enabled && !popup.passwordPrompt
            width: parent.width
            text: "Wi-Fi is turned off"
            color: palette.placeholderText
            font.pixelSize: 12
        }

        Text {
            objectName: "wifiNone"
            visible: popup.backend !== null && popup.backend.enabled && !popup.passwordPrompt
                     && (popup.networks.length === 0 || !popup.backend.available)
            width: parent.width
            text: popup.backend !== null && popup.backend.available === false
                  ? "No Wi-Fi adapter"
                  : popup.backend !== null && popup.backend.scanning
                    ? "Scanning for networks…"
                    : "No networks found"
            color: palette.placeholderText
            font.pixelSize: 12
        }

        ListView {
            id: list
            objectName: "wifiList"
            visible: popup.backend !== null && popup.backend.enabled && popup.backend.available !== false
                     && !popup.passwordPrompt && popup.networks.length > 0
            width: parent.width
            height: visible ? Math.min(contentHeight, 220) : 0
            clip: true
            spacing: 2
            boundsBehavior: Flickable.StopAtBounds
            model: popup.networks
            QQC.ScrollBar.vertical: QQC.ScrollBar { policy: QQC.ScrollBar.AsNeeded }

            delegate: Item {
                id: row
                required property var modelData
                required property int index

                readonly property bool busy: popup.backend !== null && popup.backend.busy
                                              && popup.backend.busySsid === modelData.ssid
                readonly property string statusText: busy ? "Connecting…"
                    : modelData.connected ? "Connected"
                    : modelData.saved ? "Saved · " + modelData.security
                    : modelData.security

                objectName: "wifiNetwork" + index
                width: list.width
                height: 46

                Rectangle {
                    anchors.fill: parent
                    radius: 10
                    color: rowHover.hovered ? palette.base : "transparent"
                }
                HoverHandler { id: rowHover }
                Row {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 4
                    spacing: 10
                    Kirigami.Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 18
                        height: 18
                        source: popup.signalIcon(row.modelData.strength)
                        color: row.modelData.connected ? palette.accent : palette.windowText
                        isMask: true
                    }
                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - 18 - 10 - action.width - 10
                        spacing: 3
                        Text {
                            objectName: "wifiName" + row.index
                            width: parent.width
                            text: row.modelData.ssid
                            color: palette.windowText
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        Row {
                            spacing: 4
                            Kirigami.Icon {
                                visible: row.modelData.secured
                                anchors.verticalCenter: parent.verticalCenter
                                width: 10
                                height: 10
                                source: "object-locked-symbolic"
                                color: palette.placeholderText
                                isMask: true
                            }
                            Text {
                                objectName: "wifiStatus" + row.index
                                anchors.verticalCenter: parent.verticalCenter
                                text: row.statusText
                                color: row.modelData.connected ? palette.accent : palette.placeholderText
                                font.pixelSize: 11
                                elide: Text.ElideRight
                            }
                        }
                    }
                    Rectangle {
                        id: action
                        anchors.verticalCenter: parent.verticalCenter
                        width: 84
                        height: 24
                        radius: 12
                        color: actionArea.containsMouse && !row.busy ? palette.button : palette.base
                        border.color: row.modelData.connected ? palette.button : palette.accent
                        opacity: row.busy ? 0.45 : 1
                        Text {
                            anchors.centerIn: parent
                            width: parent.width - 12
                            horizontalAlignment: Text.AlignHCenter
                            text: row.busy ? "…" : row.modelData.connected ? "Disconnect" : "Connect"
                            color: row.modelData.connected ? palette.windowText : palette.accent
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        MouseArea {
                            id: actionArea
                            objectName: row.busy ? "wifiBusy" + row.index : "wifiAction" + row.index
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: !row.busy && popup.backend !== null
                            onClicked: popup.activate(row.modelData)
                        }
                    }
                }
            }
        }

        Item {
            id: passwordForm
            objectName: "wifiPasswordForm"
            visible: popup.passwordPrompt
            width: parent.width
            height: visible ? passwordColumn.implicitHeight : 0
            onVisibleChanged: if (visible) passwordField.forceActiveFocus()

            Column {
                id: passwordColumn
                width: parent.width
                spacing: 8
                Text {
                    objectName: "wifiPasswordTitle"
                    width: parent.width
                    text: "Password for " + popup.pendingSsid
                    color: palette.windowText
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                Rectangle {
                    width: parent.width
                    height: 32
                    radius: 16
                    color: palette.base
                    border.color: passwordField.activeFocus ? palette.accent : palette.button
                    TextInput {
                        id: passwordField
                        objectName: "wifiPasswordField"
                        anchors.left: parent.left
                        anchors.leftMargin: 12
                        anchors.right: parent.right
                        anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        color: palette.windowText
                        selectionColor: palette.accent
                        font.pixelSize: 13
                        clip: true
                        echoMode: TextInput.Password
                        inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase | Qt.ImhSensitiveData
                        onAccepted: popup.submitPassword()
                        Keys.onEscapePressed: {
                            popup.cancelPassword()
                            event.accepted = true
                        }
                    }
                    Text {
                        visible: !passwordField.text
                        anchors.left: passwordField.left
                        anchors.verticalCenter: parent.verticalCenter
                        text: "Enter password"
                        color: palette.placeholderText
                        font: passwordField.font
                    }
                }
                Row {
                    anchors.right: parent.right
                    spacing: 8
                    Rectangle {
                        width: cancelText.implicitWidth + 24
                        height: 26
                        radius: 13
                        color: cancelArea.containsMouse ? palette.button : palette.base
                        border.color: palette.button
                        Text {
                            id: cancelText
                            anchors.centerIn: parent
                            text: "Cancel"
                            color: palette.windowText
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                        }
                        MouseArea {
                            id: cancelArea
                            objectName: "wifiCancel"
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: popup.cancelPassword()
                        }
                    }
                    Rectangle {
                        width: connectText.implicitWidth + 24
                        height: 26
                        radius: 13
                        color: passwordField.text.length > 0 ? palette.accent : palette.button
                        opacity: passwordField.text.length > 0 ? 1 : 0.6
                        Text {
                            id: connectText
                            anchors.centerIn: parent
                            text: "Connect"
                            color: "#ffffff"
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                        }
                        MouseArea {
                            objectName: "wifiConnect"
                            anchors.fill: parent
                            enabled: passwordField.text.length > 0
                            onClicked: popup.submitPassword()
                        }
                    }
                }
            }
        }
    }

    component PowerSwitch: Rectangle {
        id: sw
        property bool on: false
        property bool interactive: true
        property string areaName: ""
        signal toggled()

        width: 36
        height: 20
        radius: 10
        color: on ? palette.accent : palette.button
        opacity: interactive ? 1 : 0.45

        Rectangle {
            width: 16
            height: 16
            radius: 8
            y: 2
            x: sw.on ? 18 : 2
            color: sw.on ? "#ffffff" : palette.windowText
            Behavior on x { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
        }
        MouseArea {
            objectName: sw.areaName
            anchors.fill: parent
            enabled: sw.interactive
            onClicked: sw.toggled()
        }
    }
}
