import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Mixeer.Companion

// The computer's default output or input: volume and mute.
Frame {
    id: strip

    required property AudioEndpointController endpoint

    implicitWidth: 96
    opacity: endpoint.present ? 1.0 : 0.5

    ColumnLayout {
        anchors.fill: parent
        spacing: 6

        Label {
            Layout.alignment: Qt.AlignHCenter
            text: strip.endpoint.title
            font.bold: true
        }
        Label {
            Layout.fillWidth: true
            text: strip.endpoint.present ? strip.endpoint.description : qsTr("none")
            font.pixelSize: 11
            opacity: 0.7
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            ToolTip.visible: hover.hovered
            ToolTip.text: text
            HoverHandler { id: hover }
        }

        Slider {
            Layout.alignment: Qt.AlignHCenter
            Layout.fillHeight: true
            orientation: Qt.Vertical
            enabled: strip.endpoint.present
            from: 0
            to: 1
            value: strip.endpoint.volume
            onMoved: strip.endpoint.volume = value
        }

        Label {
            Layout.alignment: Qt.AlignHCenter
            text: Math.round(100 * strip.endpoint.volume) + " %"
            font.pixelSize: 11
        }

        Button {
            Layout.fillWidth: true
            text: qsTr("Mute")
            checkable: true
            checked: strip.endpoint.muted
            enabled: strip.endpoint.present
            onClicked: strip.endpoint.muted = checked
        }
    }
}
