import QtQuick 2.12
import Planck 1.0
import airQuick 1.0
import EngineOS.UI.Style 1.0

Item {
    id: hwCheckRoot
    objectName: "EngineX_HardwareCheckHost"
    anchors.fill: parent
    z: 10000

    // Preserve stock HardwareCheck root properties and visual element verbatim.
    property bool wifiCheckResult: true
    property bool sdCardCheckResult: true

    Rectangle {
        anchors.fill: parent
        color: Style.base01Color
        visible: false // (!wifiCheckResult) || (!sdCardCheckResult)

        Text {
            anchors.centerIn: parent
            verticalAlignment: Text.AlignVCenter
            horizontalAlignment: Text.AlignHCenter

            property AIRFont messageFont: AIRFont {
                pointSizeF: 38
                family: root.robotoRegularFontLoader.name
            }

            font: messageFont.font
            color: Style.font02Color

            property string wifiString: hwCheckRoot.wifiCheckResult ? "" : "Wifi does not work"
            property string sdString: hwCheckRoot.sdCardCheckResult ? "" : "SD cards may not work properly"

            text: "Hardware issue detected:\n" + [sdString, wifiString].join("\n").trim() + "\nTouch to continue"
        }

        MouseArea {
            anchors.fill: parent
            onClicked: parent.visible = false
        }
    }

    // Optional Dual OS boot-time choice (only shown once per boot when bootMode === "ask"
    // and a validated runtime is installed under /data/enginex/rkb).
    property string bootTargetName: "Dual Boot"
    property var bootModels: []
    property string bootModel: ""
    property int bootRemaining: 10
    property bool bootSwitching: false

    Timer {
        id: bootCheckTimer
        interval: 1500
        repeat: false
        running: true
        onTriggered: {
            var xhr = new XMLHttpRequest()
            xhr.open("POST", "http://127.0.0.1:17847/action")
            xhr.setRequestHeader("Content-Type", "application/json")
            xhr.onreadystatechange = function() {
                if (xhr.readyState !== XMLHttpRequest.DONE || xhr.status !== 200) return
                try {
                    var v = JSON.parse(xhr.responseText)
                    if (v && v.show) {
                        hwCheckRoot.bootTargetName = v.name ? String(v.name) : "Dual Boot"
                        hwCheckRoot.bootModels = (v.models && v.models.length) ? v.models : []
                        hwCheckRoot.bootModel = v.bootModel ? String(v.bootModel) : ""
                        hwCheckRoot.bootRemaining = (v.countdownSec >= 5 && v.countdownSec <= 30) ? v.countdownSec : 10
                        bootPopup.opened = true
                        bootCountdown.start()
                    }
                } catch (e) {}
            }
            xhr.send(JSON.stringify({ action: "claim_boot_prompt" }))
        }
    }

    Timer {
        id: bootCountdown
        interval: 1000
        repeat: true
        onTriggered: {
            if (hwCheckRoot.bootSwitching) {
                stop()
                return
            }
            if (hwCheckRoot.bootRemaining <= 1) {
                stop()
                bootPopup.opened = false
                return
            }
            hwCheckRoot.bootRemaining -= 1
        }
    }

    Rectangle {
        id: bootPopup
        objectName: "DualOS_BootChoicePopup"
        property bool opened: false
        anchors.fill: parent
        visible: opened
        color: "#b0000000"
        z: 10001

        MouseArea {
            anchors.fill: parent
            enabled: !hwCheckRoot.bootSwitching
            onClicked: {
                bootCountdown.stop()
                bootPopup.opened = false
            }
        }

        Rectangle {
            anchors.centerIn: parent
            width: Math.min(560, parent.width - 48)
            height: cardCol.implicitHeight + 40
            color: "#111923"
            radius: 14
            border.color: "#00c3e3"
            border.width: 2

            MouseArea { anchors.fill: parent }

            Column {
                id: cardCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.margins: 20
                spacing: 16

                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: "Choose Operating System"
                    color: "#ffffff"
                    font.pixelSize: 24
                    font.bold: true
                }

                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: hwCheckRoot.bootSwitching
                        ? "Switching…"
                        : (hwCheckRoot.bootModels.length > 1
                            ? "Stay in EngineX OS or pick a player model."
                            : "Stay in EngineX OS or switch to " + hwCheckRoot.bootTargetName + ".")
                    color: "#b9c9df"
                    font.pixelSize: 17
                }

                Column {
                    width: parent.width
                    spacing: 10

                    readonly property int stayHeight: 54

                    Rectangle {
                        objectName: "DualOS_BootChoice_Stay"
                        width: parent.width
                        height: parent.stayHeight
                        radius: 10
                        color: stayTap.pressed ? "#334155" : "#1e293b"
                        border.color: "#64748b"
                        border.width: 1
                        Text {
                            anchors.centerIn: parent
                            text: "EngineX OS (" + hwCheckRoot.bootRemaining + "s)"
                            color: "#ffffff"
                            font.pixelSize: 17
                            font.bold: true
                        }
                        MouseArea {
                            id: stayTap
                            anchors.fill: parent
                            enabled: !hwCheckRoot.bootSwitching
                            onClicked: {
                                bootCountdown.stop()
                                bootPopup.opened = false
                            }
                        }
                    }

                    Repeater {
                        model: hwCheckRoot.bootModels.length > 0
                            ? hwCheckRoot.bootModels
                            : [{ id: "", name: hwCheckRoot.bootTargetName }]
                        delegate: Rectangle {
                            objectName: "DualOS_BootChoice_Switch"
                            width: parent.width
                            height: parent.stayHeight
                            radius: 10
                            color: swTap.pressed ? "#007a94" : "#00a6c7"
                            border.color: (modelData.id !== "" && hwCheckRoot.bootModel === modelData.id) ? "#7ef0ff" : "#00c3e3"
                            border.width: 1
                            Text {
                                anchors.centerIn: parent
                                width: parent.width - 16
                                horizontalAlignment: Text.AlignHCenter
                                elide: Text.ElideRight
                                text: (modelData.name || modelData.id) +
                                      (modelData.id !== "" && hwCheckRoot.bootModel === modelData.id ? " ✓" : "")
                                color: "#0b1118"
                                font.pixelSize: 17
                                font.bold: true
                            }
                            MouseArea {
                                id: swTap
                                anchors.fill: parent
                                enabled: !hwCheckRoot.bootSwitching
                                onClicked: {
                                    hwCheckRoot.bootSwitching = true
                                    bootCountdown.stop()
                                    var payload = { action: "start" }
                                    if (modelData.id) payload.model = modelData.id
                                    var xhr = new XMLHttpRequest()
                                    xhr.open("POST", "http://127.0.0.1:17847/action")
                                    xhr.setRequestHeader("Content-Type", "application/json")
                                    xhr.onreadystatechange = function() {
                                        if (xhr.readyState !== XMLHttpRequest.DONE) return
                                        if (xhr.status !== 200) {
                                            hwCheckRoot.bootSwitching = false
                                            bootPopup.opened = false
                                        }
                                    }
                                    xhr.send(JSON.stringify(payload))
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
