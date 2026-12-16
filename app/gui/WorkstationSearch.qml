import QtQuick 2.15

PlankTextField {
    id: search
    objectName: "workstationSearch"
    readonly property string query: text.trim().toLowerCase()
    property var hosts: []
    readonly property var matches: !query ? hosts :
        hosts.filter(host => host.name.toLowerCase().includes(query))
    visible: hosts.length > 1 || text !== ""
    leftPadding: 40
    rightPadding: 42
    placeholderText: qsTr("Find a workstation")
    Accessible.name: placeholderText
    Keys.onEscapePressed: event => {
        if (text.length > 0) clear()
        else event.accepted = false
    }
    Image {
        anchors.left: parent.left
        anchors.leftMargin: 14
        anchors.verticalCenter: parent.verticalCenter
        source: "qrc:/gui/icons/search.svg"
        width: 17
        height: 17
    }
    PlankAction {
        visible: search.text.length > 0
        anchors.right: parent.right
        anchors.rightMargin: 2
        anchors.verticalCenter: parent.verticalCenter
        glyph: "close"
        iconOnly: true
        flat: true
        text: qsTr("Clear search")
        onClicked: { search.clear(); search.forceActiveFocus() }
    }
}
