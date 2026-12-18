import QtQuick
import QtTest
import "../qml"

Item {
    id: stage
    width: 420
    height: 520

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

            function clearError() {
                calls.push("clearError")
                error = ""
            }
            function clearCalls() { calls = [] }
            function setActive(on) { calls.push("active:" + on) }
            function refresh() { calls.push("refresh") }
            function startDiscovery() { calls.push("scan") }
            function stopDiscovery() { calls.push("stop") }
            function setPowered(on) { calls.push("powered:" + on) }
            function connectDevice(path) { calls.push("connect:" + path) }
            function disconnectDevice(path) { calls.push("disconnect:" + path) }
        }
    }

    Component {
        id: comp
        BluetoothDevices { x: 20; y: 20 }
    }

    TestCase {
        name: "BluetoothDevices"
        when: windowShown

        function openWith(fake, devices, extra) {
            fake.allDevices = devices || []
            if (extra) {
                for (const key in extra)
                    fake[key] = extra[key]
            }
            const p = createTemporaryObject(comp, stage, { backend: fake })
            p.open()
            tryCompare(p, "opened", true)
            return p
        }

        function test_lists_devices_and_battery() {
            const fake = createTemporaryObject(fakeBtComp, stage)
            fake.error = "Old failure"
            const p = openWith(fake, [
                { path: "/d1", name: "Noise Earbuds", address: "AA:00:00:00:00:01", icon: "audio-headset",
                  connected: true, paired: true, bonded: true, trusted: true, battery: 80, rssi: 0, hasRssi: false },
                { path: "/d2", name: "Toad One", address: "AA:00:00:00:00:02", icon: "input-mouse",
                  connected: false, paired: true, bonded: true, trusted: true, battery: 9, rssi: -52, hasRssi: true },
                { path: "/d3", name: "JBL Go 3", address: "AA:00:00:00:00:03", icon: "audio-card",
                  connected: false, paired: false, bonded: false, trusted: false, battery: -1, rssi: -70, hasRssi: true },
                { path: "/d4", name: "Unknown Battery", address: "AA:00:00:00:00:04", icon: "bluetooth",
                  connected: false, paired: true, bonded: false, trusted: false, rssi: 0, hasRssi: false }
            ])

            verify(fake.calls.includes("clearError"))
            verify(fake.calls.includes("active:true"))
            tryVerify(() => findChild(p.contentItem, "btBattery3") !== null)
            wait(50)
            compare(findChild(p.contentItem, "btBattery0").text, "80%")
            compare(findChild(p.contentItem, "btBattery1").text, "9%")
            compare(findChild(p.contentItem, "btBattery1").color, Qt.color("#ff6b6b"))
            compare(findChild(p.contentItem, "btBattery2").text, "—")
            compare(findChild(p.contentItem, "btBattery3").text, "—")
            compare(findChild(p.contentItem, "btName2").text, "JBL Go 3")
            compare(findChild(p.contentItem, "btStatus0").text, "Connected")
            compare(findChild(p.contentItem, "btStatus1").text, "Paired")
            compare(findChild(p.contentItem, "btStatus2").text, "Available")
            compare(findChild(p.contentItem, "btNone").visible, false)
            compare(findChild(p.contentItem, "btHint").visible, false)
            compare(findChild(p.contentItem, "btError").visible, false)
            verify(findChild(p.contentItem, "btList").width > 0)
            verify(p.height > 0)

            p.close()
            tryCompare(p, "opened", false)
            verify(fake.calls.includes("active:false"))
        }

        function test_device_actions() {
            const fake = createTemporaryObject(fakeBtComp, stage)
            const p = openWith(fake, [
                { path: "/d1", name: "Connected", connected: true, paired: true, battery: -1 },
                { path: "/d2", name: "Paired", connected: false, paired: true, battery: -1 },
                { path: "/d3", name: "Discovered", connected: false, paired: false, battery: -1 }
            ])
            tryVerify(() => findChild(p.contentItem, "btAction0") !== null)
            tryVerify(() => findChild(p.contentItem, "btAction2") !== null)
            wait(50)
            fake.clearCalls()

            mouseClick(findChild(p.contentItem, "btAction0"))
            compare(fake.calls[fake.calls.length - 1], "disconnect:/d1")
            mouseClick(findChild(p.contentItem, "btAction1"))
            compare(fake.calls[fake.calls.length - 1], "connect:/d2")
            mouseClick(findChild(p.contentItem, "btAction2"))
            compare(fake.calls[fake.calls.length - 1], "connect:/d3")
            // Actions never touch the radio directly; that goes through SystemStatus.
            verify(!fake.calls.some(c => c.startsWith("powered:")))
            p.close()
            tryCompare(p, "opened", false)
        }

        function test_busy_device_shows_progress_and_blocks_action() {
            const fake = createTemporaryObject(fakeBtComp, stage)
            const p = openWith(fake, [
                { path: "/d1", name: "Busy Device", connected: false, paired: true, battery: -1 }
            ], { busy: true, busyPath: "/d1" })
            tryVerify(() => findChild(p.contentItem, "btBusy0") !== null)
            wait(50)
            compare(findChild(p.contentItem, "btStatus0").text, "Working…")
            const action = findChild(p.contentItem, "btBusy0")
            compare(action.enabled, false)
            fake.clearCalls()
            mouseClick(action)
            compare(fake.calls.length, 0)
            p.close()
            tryCompare(p, "opened", false)
        }

        function test_header_controls() {
            const fake = createTemporaryObject(fakeBtComp, stage)
            const p = openWith(fake, [])
            const emitted = []
            p.powerRequested.connect(on => emitted.push(on))
            fake.clearCalls()

            mouseClick(findChild(p.contentItem, "btScan"))
            compare(fake.calls, ["refresh", "scan"])

            mouseClick(findChild(p.contentItem, "btPower"))
            compare(emitted, [false])
            fake.powered = false
            tryCompare(p.backend, "powered", false)
            mouseClick(findChild(p.contentItem, "btPower"))
            compare(emitted, [false, true])
            compare(findChild(p.contentItem, "btHint").visible, true)
            compare(findChild(p.contentItem, "btHint").text, "Bluetooth is turned off")
            compare(findChild(p.contentItem, "btScan").enabled, false)
            verify(!fake.calls.some(c => c.startsWith("powered:")))
            p.close()
            tryCompare(p, "opened", false)
        }

        function test_no_adapter() {
            const fake = createTemporaryObject(fakeBtComp, stage)
            const p = openWith(fake, [], { present: false, powered: false })
            tryCompare(p.backend, "present", false)
            compare(findChild(p.contentItem, "btHint").visible, true)
            compare(findChild(p.contentItem, "btHint").text, "No Bluetooth adapter")
            compare(findChild(p.contentItem, "btNone").visible, false)
            compare(findChild(p.contentItem, "btList").visible, false)
            compare(findChild(p.contentItem, "btPower").enabled, false)
            compare(findChild(p.contentItem, "btScan").enabled, false)
            p.close()
            tryCompare(p, "opened", false)
        }

        function test_nothing_connected() {
            const fake = createTemporaryObject(fakeBtComp, stage)
            const p = openWith(fake, [])
            compare(findChild(p.contentItem, "btNone").visible, true)
            compare(findChild(p.contentItem, "btNone").text, "No devices found")
            fake.discovering = true
            compare(findChild(p.contentItem, "btDiscovering").visible, true)
            compare(findChild(p.contentItem, "btNone").text, "Searching for devices…")
            p.close()
            tryCompare(p, "opened", false)
        }

        function test_error_shows_after_open() {
            const fake = createTemporaryObject(fakeBtComp, stage)
            const p = openWith(fake, [])
            fake.error = "Could not connect to the device"
            tryCompare(findChild(p.contentItem, "btError"), "visible", true)
            compare(findChild(p.contentItem, "btError").text, "Could not connect to the device")
            fake.clearError()
            tryCompare(findChild(p.contentItem, "btError"), "visible", false)
            p.close()
            tryCompare(p, "opened", false)
        }

        function test_closes_on_click_outside() {
            const fake = createTemporaryObject(fakeBtComp, stage)
            const p = openWith(fake, [])
            mouseClick(stage, 410, 510)
            tryCompare(p, "visible", false)
            verify(fake.calls.includes("active:false"))
        }
    }
}
