import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.3

Rectangle {
    id: card
    property var host
    property string statusText
    property bool statusCurrent: true
    property bool busy: false
    readonly property var people: statusCurrent ? (host.connectedUsers || []) : []
    // Explicit connection requests re-probe hosts the broker last saw offline.
    readonly property bool canConnect: host.connectable || (!host.online && host.reason === "offline")
    readonly property bool tryConnect: !statusCurrent || !host.connectable
    signal settingsRequested()
    signal connectRequested()
    signal benchmarkRequested()
    readonly property bool compact: width < 735
    readonly property bool occupied: statusCurrent && host.online && !host.sharedDesktop &&
                                     (host.busy || people.length > 0 || !!host.inUseBy)
    readonly property color stateColor: !statusCurrent || !host.online ? theme.textDisabled :
                                        host.sharedDesktop ? theme.shared : occupied ? theme.morning : theme.success
    implicitHeight: Math.max(90, content.implicitHeight + 32)
    height: implicitHeight
    radius: theme.radiusMedium
    color: hover.hovered ? theme.surfaceRaised : theme.surface
    border.width: 1
    border.color: hover.hovered ? theme.border : theme.borderSubtle
    HoverHandler { id: hover }

    PlankTheme { id: theme }
    RowLayout {
        id: content
        anchors.fill: parent
        anchors.margins: 16
        spacing: 16
        WorkstationScreen {
            visible: card.width >= 520
            online: card.statusCurrent && card.host.online
            shared: card.host.sharedDesktop === true
            occupied: card.occupied
        }
        ColumnLayout {
            spacing: 5
            Layout.fillWidth: true
            Label {
                text: card.host.name
                color: theme.textPrimary
                font.pixelSize: theme.nameSize
                font.weight: Font.Bold
                elide: Label.ElideRight
                Layout.fillWidth: true
                textFormat: Text.PlainText
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 7
                Rectangle {
                    implicitWidth: 8
                    implicitHeight: 8
                    radius: 4
                    color: card.stateColor
                }
                Label {
                    objectName: "workstationStatus"
                    text: card.statusCurrent ? card.statusText : qsTr("Status unavailable")
                    color: theme.textSecondary
                    font.pixelSize: theme.captionSize
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                }
            }
            Label {
                objectName: "connectedPeople"
                visible: card.people.length > 0
                text: qsTr("Connected (%1): %2").arg(card.people.length).arg(card.people.join(", "))
                color: theme.textSecondary
                font.pixelSize: theme.captionSize
                wrapMode: Text.Wrap
                Layout.fillWidth: true
                textFormat: Text.PlainText
            }
        }
        PlankAction {
            objectName: "benchmarkButton"
            glyph: "speed"
            iconOnly: card.compact
            text: qsTr("Test connection…")
            Accessible.name: qsTr("Test connection to %1").arg(card.host.name)
            flat: true
            enabled: card.statusCurrent && card.host.connectable && !card.busy
            onClicked: card.benchmarkRequested()
        }
        PlankAction {
            objectName: "workstationSettings"
            glyph: "sliders"
            iconOnly: card.compact
            text: qsTr("Settings…")
            Accessible.name: qsTr("Settings for %1").arg(card.host.name)
            flat: true
            enabled: !card.busy
            onClicked: card.settingsRequested()
        }
        PlankAction {
            objectName: "connectButton"
            Layout.minimumWidth: 140
            Layout.preferredHeight: 40
            text: card.canConnect && card.tryConnect ? qsTr("Try connecting") : qsTr("Connect")
            Accessible.name: card.canConnect && card.tryConnect ?
                             qsTr("Try connecting to %1").arg(card.host.name) :
                             qsTr("Connect to %1").arg(card.host.name)
            highlighted: card.canConnect && !card.tryConnect
            enabled: card.canConnect && !card.busy
            onClicked: card.connectRequested()
        }
    }
}
