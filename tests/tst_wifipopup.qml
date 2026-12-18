import QtQuick
import QtTest
import "../qml"

Item {
    id: stage
    width: 420
    height: 520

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

            function clearError() {
                calls.push("clearError")
                error = ""
            }
            function clearCalls() { calls = [] }
            function setActive(on) { calls.push("active:" + on) }
            function refresh() { calls.push("refresh") }
            function startScan() { calls.push("scan") }
            function setEnabled(on) { calls.push("enabled:" + on) }
            function connectNetwork(ssid, path, password) { calls.push("connect:" + ssid + ":" + path + ":" + password) }
            function disconnectNetwork() { calls.push("disconnect") }
        }
    }

    Component {
        id: comp
        WifiPopup { x: 20; y: 20 }
    }

    function network(ssid, path, extra) {
        return Object.assign({
            ssid: ssid, path: path, devicePath: "/dev/1", strength: 60,
            security: "WPA2", secured: true, needsPassword: true, enterprise: false,
            saved: false, savedPath: "", connected: false
        }, extra || {})
    }

    TestCase {
        name: "WifiPopup"
        when: windowShown

        function openWith(fake, networks, extra) {
            fake.networks = networks || []
            if (extra) {
                for (const key in extra)
                    fake[key] = extra[key]
            }
            const p = createTemporaryObject(comp, stage, { backend: fake })
            p.open()
            tryCompare(p, "opened", true)
            return p
        }

        function test_lists_networks_and_status() {
            const fake = createTemporaryObject(fakeWifiComp, stage)
            fake.error = "Old failure"
            const p = openWith(fake, [
                network("Cafe", "/ap/1", { strength: 85, saved: true, connected: true }),
                network("Home", "/ap/2", { strength: 55, saved: true }),
                network("Open", "/ap/3", { strength: 40, security: "Open", secured: false, needsPassword: false }),
                network("OWE", "/ap/4", { strength: 20, security: "Enhanced Open", needsPassword: false })
            ])

            verify(fake.calls.includes("clearError"))
            verify(fake.calls.includes("active:true"))
            tryVerify(() => findChild(p.contentItem, "wifiStatus3") !== null)
            wait(50)
            compare(findChild(p.contentItem, "wifiName0").text, "Cafe")
            compare(findChild(p.contentItem, "wifiStatus0").text, "Connected")
            compare(findChild(p.contentItem, "wifiStatus1").text, "Saved · WPA2")
            compare(findChild(p.contentItem, "wifiStatus2").text, "Open")
            compare(findChild(p.contentItem, "wifiStatus3").text, "Enhanced Open")
            compare(findChild(p.contentItem, "wifiError").visible, false)
            compare(findChild(p.contentItem, "wifiOff").visible, false)
            compare(findChild(p.contentItem, "wifiNone").visible, false)
            verify(findChild(p.contentItem, "wifiList").width > 0)
            verify(p.height > 0)

            p.close()
            tryCompare(p, "opened", false)
            verify(fake.calls.includes("active:false"))
        }

        function test_actions_without_password() {
            const fake = createTemporaryObject(fakeWifiComp, stage)
            const p = openWith(fake, [
                network("Cafe", "/ap/1", { saved: true, connected: true }),
                network("Home", "/ap/2", { saved: true, needsPassword: true }),
                network("Open", "/ap/3", { needsPassword: false, secured: false, security: "Open" })
            ])
            tryVerify(() => findChild(p.contentItem, "wifiAction2") !== null)
            wait(50)
            fake.clearCalls()

            mouseClick(findChild(p.contentItem, "wifiAction0"))
            compare(fake.calls[fake.calls.length - 1], "disconnect")
            mouseClick(findChild(p.contentItem, "wifiAction1"))
            compare(fake.calls[fake.calls.length - 1], "connect:Home:/ap/2:")
            mouseClick(findChild(p.contentItem, "wifiAction2"))
            compare(fake.calls[fake.calls.length - 1], "connect:Open:/ap/3:")
            compare(p.passwordPrompt, false)
            verify(!fake.calls.some(c => c.startsWith("enabled:")))

            // A saved profile whose secret went stale can be given a new password from the list.
            fake.error = "Could not connect: check the password"
            wait(50)
            mouseClick(findChild(p.contentItem, "wifiAction1"))
            tryCompare(p, "passwordPrompt", true)
            wait(50)
            findChild(p.contentItem, "wifiPasswordField").text = "newsecret"
            mouseClick(findChild(p.contentItem, "wifiConnect"))
            tryCompare(p, "passwordPrompt", false)
            compare(fake.calls[fake.calls.length - 1], "connect:Home:/ap/2:newsecret")
            p.close()
            tryCompare(p, "opened", false)
        }

        function test_password_prompt_submit_and_cancel() {
            const fake = createTemporaryObject(fakeWifiComp, stage)
            const p = openWith(fake, [
                network("Locked", "/ap/9", { needsPassword: true, saved: false })
            ])
            tryVerify(() => findChild(p.contentItem, "wifiAction0") !== null)
            wait(50)
            fake.clearCalls()

            mouseClick(findChild(p.contentItem, "wifiAction0"))
            tryCompare(p, "passwordPrompt", true)
            compare(p.wantsKeyboard, true)
            const field = findChild(p.contentItem, "wifiPasswordField")
            verify(field.visible)
            tryVerify(() => field.activeFocus)
            compare(p.typing, true)
            const connectButton = findChild(p.contentItem, "wifiConnect")
            compare(connectButton.enabled, false)

            field.text = "hunter22"
            compare(connectButton.enabled, true)
            wait(50)
            mouseClick(findChild(p.contentItem, "wifiCancel"))
            compare(p.passwordPrompt, false)
            compare(p.wantsKeyboard, false)
            compare(field.text, "")
            compare(fake.calls.length, 0)
            wait(50)

            // Enter submits and clears the secret.
            mouseClick(findChild(p.contentItem, "wifiAction0"))
            tryCompare(p, "passwordPrompt", true)
            wait(50)
            findChild(p.contentItem, "wifiPasswordField").text = "hunter22"
            keyClick(Qt.Key_Return)
            tryCompare(p, "passwordPrompt", false)
            compare(fake.calls[fake.calls.length - 1], "connect:Locked:/ap/9:hunter22")
            compare(findChild(p.contentItem, "wifiPasswordField").text, "")
            wait(50)

            // The Connect button submits too.
            mouseClick(findChild(p.contentItem, "wifiAction0"))
            tryCompare(p, "passwordPrompt", true)
            wait(50)
            findChild(p.contentItem, "wifiPasswordField").text = "otherpass"
            mouseClick(findChild(p.contentItem, "wifiConnect"))
            tryCompare(p, "passwordPrompt", false)
            compare(fake.calls[fake.calls.length - 1], "connect:Locked:/ap/9:otherpass")
            p.close()
            tryCompare(p, "opened", false)
        }

        function test_header_controls_and_radio() {
            const fake = createTemporaryObject(fakeWifiComp, stage)
            const p = openWith(fake, [])
            const emitted = []
            p.powerRequested.connect(on => emitted.push(on))
            fake.clearCalls()

            mouseClick(findChild(p.contentItem, "wifiRefresh"))
            compare(fake.calls, ["refresh", "scan"])
            mouseClick(findChild(p.contentItem, "wifiPower"))
            compare(emitted, [false])
            compare(findChild(p.contentItem, "wifiRefresh").enabled, true)

            fake.enabled = false
            tryCompare(p, "powered", false)
            compare(findChild(p.contentItem, "wifiOff").visible, true)
            compare(findChild(p.contentItem, "wifiOff").text, "Wi-Fi is turned off")
            compare(findChild(p.contentItem, "wifiNone").visible, false)
            compare(findChild(p.contentItem, "wifiList").visible, false)
            compare(findChild(p.contentItem, "wifiRefresh").enabled, false)
            mouseClick(findChild(p.contentItem, "wifiPower"))
            compare(emitted, [false, true])
            verify(!fake.calls.some(c => c.startsWith("enabled:")))
            p.close()
            tryCompare(p, "opened", false)
        }

        function test_empty_and_scanning_states() {
            const fake = createTemporaryObject(fakeWifiComp, stage)
            const p = openWith(fake, [])
            compare(findChild(p.contentItem, "wifiNone").visible, true)
            compare(findChild(p.contentItem, "wifiNone").text, "No networks found")
            fake.scanning = true
            compare(findChild(p.contentItem, "wifiScanning").visible, true)
            compare(findChild(p.contentItem, "wifiNone").text, "Scanning for networks…")
            fake.available = false
            tryCompare(p, "powered", true)
            compare(findChild(p.contentItem, "wifiNone").text, "No Wi-Fi adapter")
            p.close()
            tryCompare(p, "opened", false)
        }

        function test_busy_and_error() {
            const fake = createTemporaryObject(fakeWifiComp, stage)
            const p = openWith(fake, [
                network("Locked", "/ap/9")
            ], { busy: true, busySsid: "Locked" })
            tryVerify(() => findChild(p.contentItem, "wifiBusy0") !== null)
            wait(50)
            compare(findChild(p.contentItem, "wifiStatus0").text, "Connecting…")
            const busy = findChild(p.contentItem, "wifiBusy0")
            compare(busy.enabled, false)
            fake.clearCalls()
            mouseClick(busy)
            compare(fake.calls.length, 0)

            fake.busy = false
            fake.busySsid = ""
            fake.error = "Could not connect: check the password"
            tryCompare(findChild(p.contentItem, "wifiError"), "visible", true)
            compare(findChild(p.contentItem, "wifiError").text, "Could not connect: check the password")
            p.close()
            tryCompare(p, "opened", false)
        }

        function test_closes_on_click_outside_and_drops_password() {
            const fake = createTemporaryObject(fakeWifiComp, stage)
            const p = openWith(fake, [
                network("Locked", "/ap/9")
            ])
            tryVerify(() => findChild(p.contentItem, "wifiAction0") !== null)
            wait(50)
            mouseClick(findChild(p.contentItem, "wifiAction0"))
            tryCompare(p, "passwordPrompt", true)
            mouseClick(stage, 410, 510)
            tryCompare(p, "visible", false)
            compare(p.passwordPrompt, false)
            verify(fake.calls.includes("active:false"))
        }
    }
}
