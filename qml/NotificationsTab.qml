import QtQuick
import QtQuick.Controls as QQC
import org.kde.kirigami as Kirigami
import "logic.js" as L

// Saved notifications as NotificationHistory.groups gives them, one card per app. Changes go out as signals.
Item {
    id: tab

    property var groups: []
    property real lastSeen: 0
    property var now: () => Date.now()
    readonly property int newCount: groups.reduce((n, g) => n + L.newCount(g.rows, lastSeen), 0)
    // Amber reads well on the dark island; a deeper gold keeps the same signal on light themes.
    readonly property color newColor: L.wantsDarkText(palette.window) ? "#ffb340" : "#9a5b00"

    signal openRequested(string id, string desktopEntry, string origin)
    signal removeRequested(string id)
    signal clearRequested()

    Item {
        id: head
        visible: tab.groups.length > 0
        width: parent.width
        height: 32

        Row {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            height: 28
            spacing: 10
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: "Notifications"
                color: palette.windowText
                font.pixelSize: 16
                font.weight: Font.DemiBold
            }
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: headerText.implicitWidth + 18
                height: 22
                radius: 11
                color: tab.newCount ? Qt.rgba(tab.newColor.r, tab.newColor.g, tab.newColor.b, 0.16) : palette.base
                border.width: 1
                border.color: tab.newCount ? Qt.rgba(tab.newColor.r, tab.newColor.g, tab.newColor.b, 0.32) : palette.button
                Text {
                    id: headerText
                    objectName: "notifHeader"
                    anchors.centerIn: parent
                    text: tab.newCount ? tab.newCount + " new" : "all seen"
                    color: tab.newCount ? tab.newColor : palette.placeholderText
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                    font.features: { "tnum": 1 }
                }
            }
        }
        Rectangle {
            objectName: "notifClear"
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: clearRow.implicitWidth + 24
            height: 30
            radius: 15
            color: clearArea.containsMouse ? palette.button : palette.base
            border.width: 1
            border.color: clearArea.containsMouse ? palette.dark : palette.button
            Row {
                id: clearRow
                anchors.centerIn: parent
                spacing: 6
                Kirigami.Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 13
                    height: 13
                    source: "edit-clear-all-symbolic"
                    color: clearArea.containsMouse ? palette.windowText : palette.placeholderText
                    isMask: true
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Clear all"
                    color: clearArea.containsMouse ? palette.windowText : palette.text
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }
            }
            MouseArea {
                id: clearArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: tab.clearRequested()
            }
        }
    }

    Flickable {
        id: flick
        visible: tab.groups.length > 0
        anchors.top: head.bottom
        anchors.topMargin: 12
        anchors.bottom: parent.bottom
        width: parent.width
        clip: true
        contentHeight: Math.max(leftColumn.height, rightColumn.height)
        boundsBehavior: Flickable.StopAtBounds
        QQC.ScrollBar.vertical: QQC.ScrollBar { policy: QQC.ScrollBar.AsNeeded }

        // Cards alternate between the two columns, so each column stacks without gaps.
        Column {
            id: leftColumn
            width: (flick.width - 12) / 2
            spacing: 12
            Repeater {
                model: tab.groups.filter((g, i) => i % 2 === 0)
                delegate: GroupCard {}
            }
        }
        Column {
            id: rightColumn
            x: leftColumn.width + 12
            width: leftColumn.width
            spacing: 12
            Repeater {
                model: tab.groups.filter((g, i) => i % 2 === 1)
                delegate: GroupCard {}
            }
        }
    }

    Column {
        objectName: "notifEmpty"
        visible: tab.groups.length === 0
        anchors.centerIn: parent
        spacing: 12
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 56
            height: 56
            radius: 18
            color: Qt.rgba(palette.accent.r, palette.accent.g, palette.accent.b, 0.12)
            border.width: 1
            border.color: Qt.rgba(palette.accent.r, palette.accent.g, palette.accent.b, 0.22)
            Kirigami.Icon {
                anchors.centerIn: parent
                width: 24
                height: 24
                source: "notifications-symbolic"
                color: palette.accent
                isMask: true
            }
        }
        Column {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 4
            Text {
                objectName: "notifEmptyTitle"
                anchors.horizontalCenter: parent.horizontalCenter
                text: "No notifications"
                color: palette.windowText
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "New ones will be saved here."
                color: palette.placeholderText
                font.pixelSize: 13
            }
        }
    }

    component GroupCard: Rectangle {
        id: card
        required property var modelData
        width: parent.width
        height: cardColumn.height + 24
        radius: 18
        color: palette.base
        border.width: 1
        border.color: palette.button

        Column {
            id: cardColumn
            x: 12
            y: 12
            width: parent.width - 24
            spacing: 2

            Item {
                width: parent.width
                height: 30
                Rectangle {
                    id: appTile
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    width: 28
                    height: 28
                    radius: 9
                    color: palette.alternateBase
                    Kirigami.Icon {
                        anchors.centerIn: parent
                        width: 20
                        height: 20
                        source: card.modelData.icon || "preferences-desktop-notification"
                        fallback: "preferences-desktop-notification"
                    }
                }
                Text {
                    anchors.left: appTile.right
                    anchors.leftMargin: 10
                    anchors.right: countBadge.left
                    anchors.rightMargin: countBadge.visible ? 8 : 0
                    anchors.verticalCenter: appTile.verticalCenter
                    text: card.modelData.app
                    color: palette.windowText
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                Rectangle {
                    id: countBadge
                    readonly property bool show: card.modelData.rows.length > 1
                    visible: show
                    anchors.right: parent.right
                    anchors.verticalCenter: appTile.verticalCenter
                    width: show ? countText.implicitWidth + 14 : 0
                    height: 18
                    radius: 9
                    color: palette.alternateBase
                    Text {
                        id: countText
                        anchors.centerIn: parent
                        text: card.modelData.rows.length
                        color: palette.placeholderText
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                        font.features: { "tnum": 1 }
                    }
                }
            }

            Repeater {
                model: card.modelData.rows
                delegate: Rectangle {
                    id: row
                    required property var modelData
                    readonly property bool isNew: L.isNewItem(modelData, tab.lastSeen)
                    objectName: "notifRow"
                    width: cardColumn.width
                    height: 54
                    radius: 12
                    color: hover.hovered ? palette.alternateBase : "transparent"

                    HoverHandler { id: hover }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: tab.openRequested(row.modelData.id, row.modelData.desktopEntry || "", row.modelData.origin || "")
                    }

                    Rectangle {
                        objectName: "notifDot"
                        visible: row.isNew
                        x: 9
                        anchors.verticalCenter: titleText.verticalCenter
                        width: 7
                        height: 7
                        radius: 4
                        color: tab.newColor
                    }
                    Text {
                        id: titleText
                        x: 24
                        y: 9
                        width: timeText.x - x - 8
                        text: row.modelData.title
                        color: row.isNew ? palette.windowText : palette.text
                        font.pixelSize: 13
                        font.weight: row.isNew ? Font.DemiBold : Font.Normal
                        elide: Text.ElideRight
                    }
                    Text {
                        id: timeText
                        objectName: "notifTime"
                        anchors.right: parent.right
                        anchors.rightMargin: 10
                        anchors.baseline: titleText.baseline
                        text: L.ago(row.modelData.time, tab.now())
                        color: palette.mid
                        font.pixelSize: 11
                        font.features: { "tnum": 1 }
                    }
                    Text {
                        id: bodyText
                        x: 24
                        anchors.top: titleText.bottom
                        anchors.topMargin: 2
                        width: removeButton.x - x - 8
                        text: row.modelData.body
                        color: palette.placeholderText
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                    Rectangle {
                        id: removeButton
                        objectName: "notifRemove"
                        visible: hover.hovered
                        anchors.right: parent.right
                        anchors.rightMargin: 6
                        anchors.verticalCenter: bodyText.verticalCenter
                        width: 22
                        height: 22
                        radius: 11
                        color: removeArea.containsMouse ? palette.button : palette.alternateBase
                        Kirigami.Icon {
                            anchors.centerIn: parent
                            width: 11
                            height: 11
                            source: "window-close-symbolic"
                            color: removeArea.containsMouse ? palette.windowText : palette.placeholderText
                            isMask: true
                        }
                        MouseArea {
                            id: removeArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: tab.removeRequested(row.modelData.id)
                        }
                    }
                }
            }
        }
    }
}
