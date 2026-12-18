import QtQuick
import QtQuick.Controls as QQC
import org.kde.kirigami as Kirigami

// Bluetooth devices and their controls, shown from the Bluetooth quick button.
QQC.Popup {
    id: popup

    // BluetoothWatcher, or a stand-in in tests. Everything here goes through its Q_INVOKABLEs.
    property var backend: null
    property bool activeRequested: false

    readonly property bool wantsKeyboard: false
    readonly property bool typing: false
    // QQC.Popup lives in the window overlay, outside Island's item tree, so Island needs its own
    // hover state to keep the panel open while the pointer is over the popup.
    readonly property bool popupHovered: popupHover.hovered

    // The adapter's radio lives in SystemStatus so the quick button follows it.
    signal powerRequested(bool on)

    padding: 12
    width: 320
    modal: false
    closePolicy: QQC.Popup.CloseOnEscape | QQC.Popup.CloseOnPressOutside
    background: Rectangle {
        radius: 14
        color: palette.alternateBase
        border.color: palette.dark
    }

    onAboutToShow: {
        activeRequested = true
        if (backend !== null) {
            backend.clearError()
            backend.setActive(true)
        }
    }
    onAboutToHide: {
        activeRequested = false
        if (backend !== null)
            backend.setActive(false)
    }
    Component.onDestruction: {
        if (activeRequested && backend !== null)
            backend.setActive(false)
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
                text: "BLUETOOTH"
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
                    objectName: "btDiscovering"
                    anchors.verticalCenter: parent.verticalCenter
                    visible: popup.backend !== null && popup.backend.discovering
                    text: "Scanning…"
                    color: palette.placeholderText
                    font.pixelSize: 11
                }
                Rectangle {
                    width: 24
                    height: 24
                    radius: 12
                    color: scanArea.containsMouse ? palette.button : "transparent"
                    opacity: popup.backend !== null && popup.backend.powered ? 1 : 0.45
                    Kirigami.Icon {
                        anchors.centerIn: parent
                        width: 14
                        height: 14
                        source: "view-refresh-symbolic"
                        color: palette.windowText
                        isMask: true
                    }
                    MouseArea {
                        id: scanArea
                        objectName: "btScan"
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: popup.backend !== null && popup.backend.powered
                        onClicked: {
                            popup.backend.refresh()
                            popup.backend.startDiscovery()
                        }
                    }
                }
                PowerSwitch {
                    anchors.verticalCenter: parent.verticalCenter
                    areaName: "btPower"
                    on: popup.backend !== null && popup.backend.powered
                    interactive: popup.backend !== null && popup.backend.present
                    onToggled: popup.powerRequested(!(popup.backend !== null && popup.backend.powered))
                }
            }
        }

        Text {
            objectName: "btError"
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
            objectName: "btHint"
            visible: popup.backend !== null && (!popup.backend.present || !popup.backend.powered)
            width: parent.width
            text: popup.backend !== null && !popup.backend.present ? "No Bluetooth adapter" : "Bluetooth is turned off"
            color: palette.placeholderText
            font.pixelSize: 12
        }

        Text {
            objectName: "btNone"
            visible: popup.backend !== null && popup.backend.present && popup.backend.powered
                     && (popup.backend.allDevices || []).length === 0
            width: parent.width
            text: popup.backend !== null && popup.backend.discovering ? "Searching for devices…" : "No devices found"
            color: palette.placeholderText
            font.pixelSize: 12
        }

        ListView {
            id: list
            objectName: "btList"
            visible: popup.backend !== null && popup.backend.present
                     && (popup.backend.allDevices || []).length > 0
            width: parent.width
            height: visible ? Math.min(contentHeight, 220) : 0
            clip: true
            spacing: 2
            boundsBehavior: Flickable.StopAtBounds
            model: popup.backend !== null && popup.backend.allDevices ? popup.backend.allDevices : []
            QQC.ScrollBar.vertical: QQC.ScrollBar { policy: QQC.ScrollBar.AsNeeded }

            delegate: Item {
                id: row
                required property var modelData
                required property int index

                readonly property bool paired: !!modelData.paired || !!modelData.bonded || !!modelData.trusted
                readonly property bool powered: popup.backend !== null && popup.backend.powered
                readonly property bool busy: popup.backend !== null && popup.backend.busy
                                              && popup.backend.busyPath === modelData.path

                objectName: "btDevice" + index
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
                        source: row.modelData.icon || "bluetooth"
                        fallback: "bluetooth"
                        color: row.modelData.connected ? palette.accent : palette.windowText
                        isMask: true
                    }
                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - 18 - 10 - action.width - 10
                        spacing: 3
                        Row {
                            width: parent.width
                            spacing: 6
                            Text {
                                id: nameText
                                objectName: "btName" + row.index
                                width: parent.width - batteryText.implicitWidth - 6
                                text: row.modelData.name
                                color: palette.windowText
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                            }
                            Text {
                                id: batteryText
                                property int battery: row.modelData.battery === undefined ? -1 : row.modelData.battery
                                objectName: "btBattery" + row.index
                                anchors.verticalCenter: parent.verticalCenter
                                text: battery >= 0 ? battery + "%" : "—"
                                color: battery >= 0 && battery <= 15 ? "#ff6b6b" : palette.placeholderText
                                font.pixelSize: 11
                                font.features: { "tnum": 1 }
                            }
                        }
                        Text {
                            objectName: "btStatus" + row.index
                            width: parent.width
                            text: row.busy ? "Working…"
                                : row.modelData.connected ? "Connected"
                                : row.paired ? "Paired"
                                : "Available"
                            color: row.modelData.connected ? palette.accent : palette.placeholderText
                            font.pixelSize: 11
                            elide: Text.ElideRight
                        }
                    }
                    Rectangle {
                        id: action
                        anchors.verticalCenter: parent.verticalCenter
                        width: 84
                        height: 24
                        radius: 12
                        enabled: row.powered && !row.busy && popup.backend !== null
                        color: actionArea.containsMouse && enabled ? palette.button : palette.base
                        border.color: row.modelData.connected ? palette.button : palette.accent
                        opacity: enabled ? 1 : 0.45
                        Text {
                            anchors.centerIn: parent
                            width: parent.width - 12
                            horizontalAlignment: Text.AlignHCenter
                            text: row.busy ? "…" : row.modelData.connected ? "Disconnect" : row.paired ? "Connect" : "Pair"
                            color: row.modelData.connected ? palette.windowText : palette.accent
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        MouseArea {
                            id: actionArea
                            objectName: row.busy ? "btBusy" + row.index : "btAction" + row.index
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: action.enabled
                            onClicked: {
                                if (row.modelData.connected)
                                    popup.backend.disconnectDevice(row.modelData.path)
                                else
                                    popup.backend.connectDevice(row.modelData.path)
                            }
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
