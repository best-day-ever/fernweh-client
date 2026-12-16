import QtQuick 2.15
import QtQuick.Controls 2.15

Button {
    id: action
    property string glyph: ""
    property bool iconOnly: false
    property bool selectedTab: false
    readonly property bool primary: highlighted && enabled

    PlankTheme { id: theme }

    hoverEnabled: true
    implicitWidth: Math.max(implicitHeight, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(36, implicitContentHeight + 14)
    leftPadding: iconOnly ? 8 : 14
    rightPadding: leftPadding
    topInset: 0
    bottomInset: 0
    font.pixelSize: highlighted ? 13 : 14
    font.weight: highlighted ? Font.Black : Font.DemiBold
    font.letterSpacing: highlighted ? 0.6 : 0
    font.capitalization: highlighted ? Font.AllUppercase : Font.MixedCase
    Accessible.name: text
    ToolTip.visible: iconOnly && (hovered || visualFocus)
    ToolTip.delay: 450
    ToolTip.text: text

    contentItem: Item {
        implicitWidth: label.implicitWidth + symbol.width + (symbol.visible && !action.iconOnly ? 8 : 0)
        implicitHeight: Math.max(symbol.height, label.implicitHeight)
        Row {
            spacing: 8
            anchors.centerIn: parent
            Image {
                id: symbol
                visible: action.glyph !== ""
                width: visible ? 17 : 0
                height: width
                anchors.verticalCenter: parent.verticalCenter
                source: visible ? "qrc:/gui/icons/" + action.glyph + ".svg" : ""
                opacity: action.enabled ? 1 : 0.45
            }
            Text {
                id: label
                visible: !action.iconOnly
                anchors.verticalCenter: parent.verticalCenter
                text: visible ? action.text : ""
                textFormat: Text.PlainText
                font: action.font
                color: !action.enabled ? theme.textDisabled :
                       action.primary ? theme.accentInk : theme.textPrimary
            }
        }
    }

    background: Rectangle {
        radius: theme.radiusSmall
        color: action.primary ? (action.down ? theme.accentPressed : action.hovered ? theme.accentHover : theme.accent) :
               action.selectedTab ? theme.night :
               action.down ? theme.surfacePressed : action.hovered ? theme.surfaceHover :
               action.flat ? "transparent" : theme.surfaceRaised
        border.width: action.visualFocus ? 2 : 1
        border.color: action.visualFocus ? (action.primary ? theme.accentInk : theme.textPrimary) :
                      action.primary || action.selectedTab || action.flat ? "transparent" : theme.borderSubtle
        Behavior on color { ColorAnimation { duration: 110 } }
    }
}
