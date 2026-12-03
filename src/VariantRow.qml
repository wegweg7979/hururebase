import QtQuick
import QtQuick.Controls.Material

// A target image: what its desktop is, which display manager it brings, and
// whether it is the flagship. Click to select AND preflight it, because the plan
// is the only thing worth looking at before committing.
Item {
    id: row
    property string title: ""
    property string desktop: ""
    property string dm: ""
    property string apply: ""
    property string ref: ""
    property bool flagship: false
    property bool selected: false
    signal clicked()

    implicitHeight: 52

    Rectangle {
        anchors.fill: parent
        radius: Math.min(6, theme.radius)
        color: row.selected ? theme.lighterBackground
               : hover.hovered ? Qt.rgba(1, 1, 1, 0.04) : "transparent"
        border.width: row.selected ? 1 : 0
        border.color: theme.accent
    }

    HoverHandler { id: hover }
    TapHandler { onTapped: row.clicked() }

    Column {
        anchors.left: parent.left
        anchors.leftMargin: 10
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        spacing: 3

        Row {
            spacing: 8
            Text {
                text: row.title
                font.family: theme.fontFamily
                font.pixelSize: 13
                font.bold: row.selected
                color: row.selected ? theme.accent : theme.brightForeground
            }
            Text {
                visible: row.flagship
                text: qsTr("flagship")
                font.family: theme.pixelFontFamily
                font.pixelSize: 10
                color: theme.yellow
            }
        }
        Text {
            width: parent.width
            text: row.desktop + "  ·  " + row.dm + "  ·  " + row.apply
            elide: Text.ElideRight
            font.family: theme.fontFamily
            font.pixelSize: 11
            color: theme.muted
        }
    }
}
