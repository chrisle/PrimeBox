import QtQuick
import Planck 1.0
import UIKit.Style
import "Base"

Row {
    id: dayAndDualOsRow
    width: 256 * 2 + 24
    height: 104
    spacing: 24

    CCButtonEntry {
        text: (Math.scI18n ? Math.scI18n.t("Day Mode") : "Day Mode")
        icon.source: "qrc:/Skins/UIKit/Icons/DayMode.png"
        checked: Style.theme === Style.Theme.Light
        onClicked: Style.toggleTheme()
    }

    Rectangle {
        id: dualOsTile
        objectName: "ControlCenter_DualOSSwitch"
        width: 256
        height: 104
        radius: 16
        property bool installed: false
        property bool active: false
        property bool switching: false
        property bool menuOpen: false
        property string targetName: "Dual Boot"
        property string selectedModel: ""
        property string detailText: "Checking…"
        property var models: []

        color: switching ? "#009bb5" : (dualOsTap.pressed && installed ? "#007a94" : (installed ? "#153243" : "#222933"))
        border {
            width: 2
            color: switching ? "#7ef0ff" : (installed ? "#00c3e3" : "#4b5563")
        }

        function modelName(id) {
            for (var i = 0; i < models.length; i++) {
                if (models[i].id === id) return models[i].name || models[i].id
            }
            return id
        }

        function pollStatus() {
            var xhr = new XMLHttpRequest()
            xhr.open("GET", "http://127.0.0.1:17847/status")
            xhr.onreadystatechange = function() {
                if (xhr.readyState !== XMLHttpRequest.DONE) return
                if (xhr.status !== 200) {
                    dualOsTile.installed = false
                    dualOsTile.active = false
                    dualOsTile.menuOpen = false
                    dualOsTile.detailText = "Helper offline"
                    return
                }
                try {
                    var v = JSON.parse(xhr.responseText)
                    dualOsTile.installed = !!(v && v.installed)
                    dualOsTile.active = !!(v && v.active)
                    dualOsTile.models = (v && v.models && v.models.length) ? v.models : []
                    dualOsTile.selectedModel = (v && v.selectedModel) ? String(v.selectedModel) : ""
                    dualOsTile.targetName = (v && v.name) ? String(v.name) : "Dual Boot"
                    if (!dualOsTile.switching) {
                        if (dualOsTile.active) {
                            dualOsTile.detailText = v.selectedModel
                                ? "Active: " + dualOsTile.modelName(v.selectedModel)
                                : "Active"
                        } else if (dualOsTile.installed) {
                            dualOsTile.detailText = dualOsTile.targetName
                        } else {
                            dualOsTile.detailText = "Not installed"
                        }
                    }
                } catch (e) {
                    dualOsTile.installed = false
                    dualOsTile.detailText = "Status error"
                }
            }
            xhr.send("")
        }

        function sendAction(body) {
            dualOsTile.menuOpen = false
            dualOsTile.switching = true
            dualOsTile.detailText = "Switching…"
            resetTimer.restart()
            var xhr = new XMLHttpRequest()
            xhr.open("POST", "http://127.0.0.1:17847/action")
            xhr.setRequestHeader("Content-Type", "application/json")
            xhr.onreadystatechange = function() {
                if (xhr.readyState !== XMLHttpRequest.DONE) return
                if (xhr.status !== 200) {
                    dualOsTile.switching = false
                    dualOsTile.detailText = (body.action === "stop") ? "Return refused" : "Switch refused"
                    return
                }
                try {
                    var v = JSON.parse(xhr.responseText)
                    if (body.action === "start" && !(v && v.active)) {
                        dualOsTile.switching = false
                        dualOsTile.detailText = "Switch failed"
                    }
                } catch (e) {
                    dualOsTile.switching = false
                    dualOsTile.detailText = "Switch failed"
                }
            }
            xhr.send(JSON.stringify(body))
        }

        function confirmThen(body) {
            if (switching) return
            if (!installed) {
                pollStatus()
                return
            }
            var what = (body.action === "stop")
                ? "EngineX OS"
                : (body.model ? modelName(body.model) : targetName)
            var msg = "Switch to " + what + "? Playback will stop."
            var doStart = function() { dualOsTile.sendAction(body) }
            if (typeof PlanckGUI !== "undefined" && PlanckGUI && PlanckGUI.views && PlanckGUI.views.prompts) {
                var prompt = PlanckGUI.views.prompts.post({
                    type: Prompt.Warning,
                    message: msg,
                    options: Prompt.Cancel | Prompt.Ok
                })
                prompt.finished.connect(function(role) {
                    if (role === Prompt.AcceptRole) doStart()
                })
            } else {
                doStart()
            }
        }

        function requestSwitch() {
            if (switching) return
            if (!installed) {
                pollStatus()
                return
            }
            if (models.length === 0) {
                confirmThen(active ? { action: "stop" } : { action: "start" })
                return
            }
            menuOpen = !menuOpen
        }

        Timer {
            id: resetTimer
            interval: 25000
            onTriggered: {
                dualOsTile.switching = false
                dualOsTile.pollStatus()
            }
        }

        Component.onCompleted: pollStatus()
        onVisibleChanged: if (visible) pollStatus()

        Column {
            anchors.centerIn: parent
            spacing: 6
            width: parent.width - 20
            visible: !dualOsTile.menuOpen

            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                text: "Dual Boot"
                font: Style.fontH3
                color: "#ffffff"
            }

            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                text: dualOsTile.detailText
                font.pixelSize: 15
                font.bold: true
                color: dualOsTile.installed ? "#7ef0ff" : "#9ca3af"
            }
        }

        // In-place runtime chooser: EngineX plus every model the runtime advertises.
        Rectangle {
            objectName: "ControlCenter_DualOSSwitchMenu"
            anchors.fill: parent
            visible: dualOsTile.menuOpen
            radius: 14
            color: "#0b1118"
            border.color: "#00c3e3"
            border.width: 2

            Column {
                anchors.fill: parent
                anchors.margins: 6
                spacing: 4

                Rectangle {
                    width: parent.width
                    height: 28
                    radius: 6
                    color: engineXTap.pressed ? "#334155" : (dualOsTile.active && !dualOsTile.selectedModel ? "#153243" : "#1e293b")
                    Text {
                        anchors.centerIn: parent
                        text: "EngineX"
                        color: "#ffffff"
                        font.pixelSize: 14
                        font.bold: true
                    }
                    MouseArea {
                        id: engineXTap
                        anchors.fill: parent
                        onClicked: dualOsTile.confirmThen({ action: "stop" })
                    }
                }

                Repeater {
                    model: dualOsTile.models
                    delegate: Rectangle {
                        width: parent.width
                        height: 28
                        radius: 6
                        color: modelTap.pressed ? "#007a94" : "#00a6c7"
                        Text {
                            anchors.centerIn: parent
                            width: parent.width - 12
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: (modelData.name || modelData.id) +
                                  (dualOsTile.active && dualOsTile.selectedModel === modelData.id ? " ✓" : "")
                            color: "#0b1118"
                            font.pixelSize: 14
                            font.bold: true
                        }
                        MouseArea {
                            id: modelTap
                            anchors.fill: parent
                            onClicked: dualOsTile.confirmThen({ action: "start", model: modelData.id })
                        }
                    }
                }
            }
        }

        MouseArea {
            id: dualOsTap
            anchors.fill: parent
            visible: !dualOsTile.menuOpen
            onClicked: dualOsTile.requestSwitch()
        }
    }
}
