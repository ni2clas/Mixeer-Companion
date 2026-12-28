import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One channel slot: value, mute and status, bound to a ChannelModel row.
Frame {
    id: strip

    required property int index
    required property string name
    required property string kind
    required property int value
    required property int maxValue
    required property bool muted
    required property string statusText
    required property bool usable
    required property var model  // for writing value and muted back

    width: 84
    opacity: usable ? 1.0 : 0.5

    ColumnLayout {
        anchors.fill: parent
        spacing: 6

        Label {
            Layout.alignment: Qt.AlignHCenter
            text: strip.name
            font.bold: true
        }
        Label {
            Layout.alignment: Qt.AlignHCenter
            text: strip.kind === "encoder" ? qsTr("encoder") : qsTr("fader")
            font.pixelSize: 11
            opacity: 0.7
        }

        Slider {
            id: slider
            Layout.alignment: Qt.AlignHCenter
            Layout.fillHeight: true
            orientation: Qt.Vertical
            enabled: strip.usable
            from: 0
            to: Math.max(1, strip.maxValue)
            stepSize: 1
            value: strip.value
            onMoved: strip.model.value = value
        }

        Label {
            Layout.alignment: Qt.AlignHCenter
            text: strip.usable ? Math.round(100 * strip.value / Math.max(1, strip.maxValue)) + " %"
                               : strip.statusText
            font.pixelSize: 11
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }

        Button {
            Layout.fillWidth: true
            text: qsTr("Mute")
            checkable: true
            checked: strip.muted
            enabled: strip.usable
            onClicked: strip.model.muted = checked
        }
    }
}
