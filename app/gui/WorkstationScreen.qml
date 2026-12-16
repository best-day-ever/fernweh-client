import QtQuick 2.15

Item {
    id: screen
    property bool online: true
    property bool locked: false
    property bool shared: false
    property bool occupied: false
    implicitWidth: 54
    implicitHeight: 54

    PlankTheme { id: theme }

    Image {
        anchors.fill: parent
        source: !screen.online ? "qrc:/gui/icons/offline.svg" :
                screen.shared ? "qrc:/gui/icons/night.svg" :
                screen.occupied ? "qrc:/gui/icons/morning.svg" : "qrc:/gui/icons/midday.svg"
        opacity: screen.online ? 1 : 0.65
        sourceSize: Qt.size(162, 162)
        mipmap: true
        Accessible.ignored: true
    }
    Rectangle {
        visible: screen.locked
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        width: 24
        height: 24
        radius: 12
        color: theme.surfaceRaised
        Image {
            anchors.centerIn: parent
            width: 16
            height: 16
            source: screen.locked ? "qrc:/res/baseline-lock-24px.svg" : ""
        }
    }
}
