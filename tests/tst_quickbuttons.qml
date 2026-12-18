import QtQuick
import QtTest
import "../qml"

Item {
    id: stage
    width: 720
    height: 560

    Component {
        id: fakeStatusComp
        QtObject {
            property bool wifi: false
            property bool bluetooth: false
            property int battery: -1
            property bool charging: false
            property int volume: 30
            property bool muted: false
            property bool dnd: false
            property bool keepAwake: false
            property var calls: []

            function setWifi(on) {
                calls.push("wifi:" + on)
                wifi = on
            }
            function setBluetooth(on) {
                calls.push("bluetooth:" + on)
                bluetooth = on
            }
            function toggleMute() {}
            function changeVolume() {}
            function setDnd() {}
            function setKeepAwake() {}
            function screenshot() {}
            function lock() {}
            function clearCalls() { calls = [] }
        }
    }

    Component {
        id: fakeWifiComp
        QtObject {
            property bool enabled: true
            property bool available: true
            property bool scanning: false
            property bool busy: false
            property string busySsid: ""
            property string error: ""
            property var networks: []
            property var calls: []

            function clearError() { calls.push("clearError"); error = "" }
            function setActive(on) { calls.push("active:" + on) }
            function refresh() { calls.push("refresh") }
            function startScan() { calls.push("scan") }
            function setEnabled(on) { calls.push("enabled:" + on) }
            function connectNetwork(ssid, path, password) { calls.push("connect:" + ssid + ":" + password) }
            function disconnectNetwork() { calls.push("disconnect") }
            function clearCalls() { calls = [] }
        }
    }

    Component {
        id: fakeBtComp
        QtObject {
            property bool present: true
            property bool powered: true
            property bool discovering: false
            property bool busy: false
            property string busyPath: ""
            property string error: ""
            property var allDevices: []
            property var calls: []

            function clearError() { calls.push("clearError"); error = "" }
            function setActive(on) { calls.push("active:" + on) }
            function refresh() { calls.push("refresh") }
            function startDiscovery() { calls.push("scan") }
            function stopDiscovery() {}
            function setPowered(on) { calls.push("powered:" + on) }
            function connectDevice(path) { calls.push("connect:" + path) }
            function disconnectDevice(path) { calls.push("disconnect:" + path) }
            function clearCalls() { calls = [] }
        }
    }

    Component {
        id: quickComp
        QuickButtons { x: 300; y: 20; visible: true }
    }

    TestCase {
        name: "QuickButtons"
        when: windowShown

        function make() {
            const status = createTemporaryObject(fakeStatusComp, stage)
            const wifi = createTemporaryObject(fakeWifiComp, stage)
            const bt = createTemporaryObject(fakeBtComp, stage)
            const qb = createTemporaryObject(quickComp, stage, { status: status, wifi: wifi, bluetooth: bt, devices: [] })
            return { qb, status, wifi, bt }
        }

        function wifiButton(qb) { return findChild(qb, "qb-wifi") }
        function bluetoothButton(qb) { return findChild(qb, "qb-bluetooth") }

        function test_wifi_left_opens_list_right_toggles_radio() {
            const { qb, status, wifi } = make()
            const button = wifiButton(qb)
            mouseClick(button, 15, 15, Qt.RightButton)
            compare(status.calls, ["wifi:true"])
            const popup = findChild(qb, "wifiPopup")
            compare(popup.opened, false)

            mouseClick(button, 15, 15, Qt.LeftButton)
            tryCompare(popup, "opened", true)
            verify(wifi.calls.includes("active:true"))
            compare(status.calls, ["wifi:true"])

            mouseClick(button, 15, 15, Qt.RightButton)
            compare(status.calls, ["wifi:true", "wifi:false"])

            popup.close()
            tryCompare(popup, "opened", false)
            verify(wifi.calls.includes("active:false"))
        }

        function test_bluetooth_left_opens_list_right_toggles_radio() {
            const { qb, status, bt } = make()
            const button = bluetoothButton(qb)
            mouseClick(button, 15, 15, Qt.RightButton)
            compare(status.calls, ["bluetooth:true"])
            const popup = findChild(qb, "btPopup")
            compare(popup.opened, false)

            mouseClick(button, 15, 15, Qt.LeftButton)
            tryCompare(popup, "opened", true)
            verify(bt.calls.includes("active:true"))
            compare(status.calls, ["bluetooth:true"])
            verify(popup.width > 0)
            compare(popup.x + popup.width, button.width)

            mouseClick(button, 15, 15, Qt.RightButton)
            compare(status.calls, ["bluetooth:true", "bluetooth:false"])

            popup.close()
            tryCompare(popup, "opened", false)
            verify(bt.calls.includes("active:false"))
        }

        function test_popup_radio_toggles_go_through_status() {
            const { qb, status, wifi, bt } = make()
            status.wifi = true
            status.bluetooth = true
            mouseClick(wifiButton(qb), 15, 15, Qt.LeftButton)
            const wifiPopup = findChild(qb, "wifiPopup")
            tryCompare(wifiPopup, "opened", true)
            mouseClick(findChild(wifiPopup.contentItem, "wifiPower"))
            compare(status.calls, ["wifi:false"])
            verify(!wifi.calls.some(c => c.startsWith("enabled:")))
            wifiPopup.close()
            tryCompare(wifiPopup, "opened", false)

            mouseClick(bluetoothButton(qb), 15, 15, Qt.LeftButton)
            const btPopup = findChild(qb, "btPopup")
            tryCompare(btPopup, "opened", true)
            mouseClick(findChild(btPopup.contentItem, "btPower"))
            compare(status.calls, ["wifi:false", "bluetooth:false"])
            verify(!bt.calls.some(c => c.startsWith("powered:")))
        }

        function test_popup_size_keyboard_and_height_follow_open_popup() {
            const { qb, wifi, bt } = make()
            wifi.networks = [{ ssid: "Locked", path: "/ap/1", devicePath: "/dev/1", strength: 70,
                security: "WPA2", secured: true, needsPassword: true, enterprise: false,
                saved: false, savedPath: "", connected: false }]

            compare(qb.popupBottom, 0)
            compare(qb.wantsKeyboard, false)
            compare(qb.typing, false)

            const button = wifiButton(qb)
            mouseClick(button, 15, 15, Qt.LeftButton)
            const wifiPopup = findChild(qb, "wifiPopup")
            tryCompare(wifiPopup, "opened", true)
            verify(qb.popupBottom > 0)
            fuzzyCompare(qb.popupBottom, wifiPopup.y + wifiPopup.height, 0.5)
            compare(qb.wantsKeyboard, false)
            compare(wifiPopup.x + wifiPopup.width, button.width)

            tryVerify(() => findChild(wifiPopup.contentItem, "wifiAction0") !== null)
            wait(50)
            mouseClick(findChild(wifiPopup.contentItem, "wifiAction0"))
            tryCompare(wifiPopup, "passwordPrompt", true)
            compare(qb.wantsKeyboard, true)
            tryVerify(() => qb.typing)
            wait(50)
            mouseClick(findChild(wifiPopup.contentItem, "wifiCancel"))
            tryCompare(qb, "wantsKeyboard", false)

            wifiPopup.close()
            tryCompare(wifiPopup, "opened", false)
            compare(qb.popupBottom, 0)
            compare(qb.wantsKeyboard, false)
            compare(qb.typing, false)

            bt.allDevices = [{ path: "/d1", name: "Speaker", connected: true, paired: true, battery: 80 }]
            mouseClick(bluetoothButton(qb), 15, 15, Qt.LeftButton)
            const btPopup = findChild(qb, "btPopup")
            tryCompare(btPopup, "opened", true)
            verify(qb.popupBottom > 0)
            fuzzyCompare(qb.popupBottom, btPopup.y + btPopup.height, 0.5)
        }
    }
}
