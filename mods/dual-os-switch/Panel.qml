import QtQuick 2.12
import QtQuick.Controls 2.5
import QtQuick.Layouts 1.12

Rectangle {
    id: root
    width: 760
    height: 600
    color: "#111923"
    property var state: ({})
    property var models: []
    property string message: "Checking /data/enginex/rkb…"
    property bool busy: false

    function request(body) {
        if (body) root.busy = true
        var xhr = new XMLHttpRequest()
        xhr.open(body ? "POST" : "GET", "http://127.0.0.1:17847/" + (body ? "action" : "status"))
        if (body) xhr.setRequestHeader("Content-Type", "application/json")
        xhr.onreadystatechange = function() {
            if (xhr.readyState !== XMLHttpRequest.DONE) return
            root.busy = false
            if (xhr.status !== 200) {
                root.message = xhr.responseText || "Helper unavailable"
                return
            }
            try {
                root.state = JSON.parse(xhr.responseText)
                root.models = (root.state.models && root.state.models.length) ? root.state.models : []
                if (root.state.active) {
                    var activeLabel = root.state.name || "Alternate OS"
                    if (root.state.selectedModel) {
                        for (var i = 0; i < root.models.length; i++) {
                            if (root.models[i].id === root.state.selectedModel) {
                                activeLabel = root.models[i].name
                                break
                            }
                        }
                    }
                    root.message = "ACTIVE · " + activeLabel
                } else if (root.state.installed) {
                    root.message = "READY · " + (root.state.name || "Alternate OS")
                } else {
                    root.message = "NOT INSTALLED · " + (root.state.validationError || "Place validated launch.sh in /data/enginex/rkb")
                }
            } catch (e) {
                root.message = "Invalid status response"
            }
        }
        xhr.send(body ? JSON.stringify(body) : "")
    }

    Component.onCompleted: request(null)
    Timer {
        interval: 5000
        running: root.visible
        repeat: true
        onTriggered: root.request(null)
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 24
        spacing: 12

        Label {
            text: "DUAL BOOT SWITCH"
            color: "white"
            font.pixelSize: 26
        }
        Label {
            text: root.message
            color: root.state.installed ? "#5ce7b0" : "#f6ad55"
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        Label {
            text: "Runtime directory: " + (root.state.runtimeDir || "/data/enginex/rkb") +
                  "  ·  Boot choice: " + (root.state.bootMode || "enginex") +
                  (root.state.bootModel ? " (" + root.state.bootModel + ")" : "") +
                  "  ·  Stop hook: " + (root.state.hasStopHook ? "present" : "none")
            color: "#b9c9df"
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }

        Label { text: "Switch runtime"; color: "#b9c9df" }

        Flow {
            Layout.fillWidth: true
            spacing: 10

            Button {
                text: "EngineX"
                enabled: !root.busy && !!root.state.active
                onClicked: root.request({ action: "stop" })
            }

            Repeater {
                model: root.models
                delegate: Button {
                    text: {
                        var label = modelData.name || modelData.id
                        if (root.state.active && root.state.selectedModel === modelData.id) {
                            return "Active: " + label
                        }
                        return "Switch to " + label
                    }
                    enabled: !root.busy && !!root.state.installed &&
                             !(root.state.active && root.state.selectedModel === modelData.id)
                    onClicked: root.request({ action: "start", model: modelData.id })
                }
            }

            Button {
                text: "Switch to " + (root.state.name || "Alternate OS")
                visible: root.models.length === 0
                enabled: !root.busy && !!root.state.installed && !root.state.active
                onClicked: root.request({ action: "start" })
            }
        }

        Label { text: "On boot"; color: "#b9c9df" }

        RowLayout {
            spacing: 8
            Button {
                text: "EngineX (default)"
                enabled: !root.busy && (root.state.bootMode || "enginex") !== "enginex"
                onClicked: root.request({ action: "set_boot_mode", bootMode: "enginex" })
            }
            Button {
                text: "Ask at boot (10s)"
                enabled: !root.busy && (root.state.bootMode || "enginex") !== "ask"
                onClicked: root.request({ action: "set_boot_mode", bootMode: "ask" })
            }
            Button {
                text: "Boot alternate"
                enabled: !root.busy && (root.state.bootMode || "enginex") !== "runtime"
                onClicked: root.request({ action: "set_boot_mode", bootMode: "runtime", model: root.state.bootModel })
            }
        }

        Label {
            text: "Boot model"
            visible: root.models.length > 0
            color: "#b9c9df"
        }

        Flow {
            Layout.fillWidth: true
            visible: root.models.length > 0
            spacing: 10

            Repeater {
                model: root.models
                delegate: Button {
                    text: {
                        var suffix = (root.state.bootModel === modelData.id) ? " ✓" : ""
                        return (modelData.name || modelData.id) + suffix
                    }
                    enabled: !root.busy && (root.state.bootModel !== modelData.id || root.state.bootMode !== "runtime")
                    onClicked: root.request({ action: "set_boot_mode", bootMode: "runtime", model: modelData.id })
                }
            }
        }

        Label {
            visible: !!(root.state.lastError && root.state.lastError.length > 0)
            text: "Last error: " + (root.state.lastError || "")
            color: "#fc8181"
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        Label {
            text: "Launches only a root-owned, non-symlink executable /data/enginex/rkb/launch.sh that you installed yourself. The selected player model is passed as /run/enginex/rkb-model. Never alters bootloader, kernel, or SSH. Any crash or clean exit restores EngineX automatically."
            color: "#a2b2c8"
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }
        Item { Layout.fillHeight: true }
    }
}
