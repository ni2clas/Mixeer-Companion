import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Mixeer.Companion

ApplicationWindow {
    id: window

    required property DeviceController controller
    required property AudioEndpointController output
    required property AudioEndpointController input
    readonly property bool connected:
        controller.connectionState === DeviceController.Connected
    readonly property bool idle:
        controller.connectionState === DeviceController.Disconnected

    width: 980
    height: 460
    visible: true
    title: Application.displayName

    header: ToolBar {
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            spacing: 8

            Label { text: qsTr("Port") }

            ComboBox {
                id: portBox
                Layout.preferredWidth: 220
                editable: true
                enabled: window.idle
                model: window.controller.ports
                onPressedChanged: if (pressed) window.controller.refreshPorts()
            }

            Button {
                text: window.idle ? qsTr("Connect") : qsTr("Disconnect")
                enabled: window.idle ? portBox.editText.length > 0 : true
                onClicked: window.idle ? window.controller.connectSerial(portBox.editText)
                                       : window.controller.disconnectDevice()
            }

            Item { Layout.fillWidth: true }

            Label {
                text: window.controller.board
                visible: window.connected
                font.bold: true
            }
        }
    }

    footer: ToolBar {
        Label {
            anchors.fill: parent
            anchors.leftMargin: 8
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            text: window.controller.statusText
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 8

        // the computer
        AudioStrip {
            Layout.fillHeight: true
            endpoint: window.output
        }
        AudioStrip {
            Layout.fillHeight: true
            endpoint: window.input
        }

        ToolSeparator {
            Layout.fillHeight: true
        }

        // the Mixeer
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ScrollView {
                anchors.fill: parent
                contentHeight: availableHeight

                ListView {
                    id: strips
                    orientation: ListView.Horizontal
                    spacing: 8
                    model: window.controller.channels
                    delegate: ChannelStrip {
                        height: strips.height
                    }
                }
            }

            Label {
                anchors.centerIn: parent
                visible: strips.count === 0
                text: window.idle ? qsTr("Choose the port of your Mixeer and connect.")
                                  : qsTr("Connecting …")
                opacity: 0.6
            }
        }
    }
}
