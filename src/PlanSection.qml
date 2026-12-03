import QtQuick

// One section of hurubase's own plan: its heading, then its bullet lines with
// the tool's own severity (info / ok / warning / error) as colour.
Column {
    id: section
    property string title: ""
    property var lines: []
    spacing: 5

    Text {
        width: section.width
        visible: section.title !== ""
        text: section.title
        font.family: theme.pixelFontFamily
        font.pixelSize: 13
        color: theme.brightForeground
    }

    Repeater {
        model: section.lines
        delegate: Row {
            width: section.width
            spacing: 8

            Text {
                width: 96
                visible: modelData.label !== ""
                text: modelData.label
                elide: Text.ElideRight
                font.family: theme.fontFamily
                font.pixelSize: 11
                color: theme.muted
            }

            Text {
                width: section.width - (modelData.label !== "" ? 104 : 0)
                text: modelData.text
                wrapMode: Text.WordWrap
                lineHeight: 1.2
                font.family: theme.fontFamily
                font.pixelSize: 11
                color: modelData.kind === "error" ? theme.red
                     : modelData.kind === "warning" ? theme.yellow
                     : modelData.kind === "ok" ? theme.green
                     : modelData.kind === "note" ? theme.muted
                     : theme.foreground
            }
        }
    }
}
