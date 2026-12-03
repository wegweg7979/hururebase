import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The window. Layout and keys live here; every process and every parsed answer
// lives in Rebase (src/hurubase.cpp). Nothing in this file decides whether a
// rebase is safe -- that is hurubase's own preflight, shown verbatim.
ApplicationWindow {
    id: window

    width: 1100
    height: 820
    minimumWidth: 780
    minimumHeight: 560
    visible: true
    title: qsTr("huru rebase")
    color: theme.background

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius > 0 ? Material.Medium : Material.NotRounded

    property string address: backend.selectedRef
    property bool showConsole: true
    property bool confirmRollback: false

    Component.onCompleted: {
        backend.refresh()
        const start = initialTarget !== "" ? initialTarget : backend.selectedRef
        if (start !== "") {
            window.address = start
            addressField.text = start
            backend.selectedRef = start
            backend.preflight(start)
        }
    }

    Shortcut { sequence: "P"; context: Qt.ApplicationShortcut; onActivated: window.runPreflight() }
    Shortcut { sequence: "A"; context: Qt.ApplicationShortcut; onActivated: window.applySelected() }
    Shortcut { sequence: "C"; context: Qt.ApplicationShortcut; onActivated: window.continueRebase() }
    Shortcut { sequence: "L"; context: Qt.ApplicationShortcut; onActivated: window.showConsole = !window.showConsole }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; onActivated: Qt.quit() }
    Shortcut { sequence: "Escape"; context: Qt.ApplicationShortcut; onActivated: Qt.quit() }

    // The plan answers for the address that was preflighted, so the apply button
    // can only light up for a plan the user has actually seen.
    readonly property bool planIsCurrent: backend.planRef !== "" && backend.planRef === backend.selectedRef
    readonly property bool canApply: backend.hurubaseFound && !backend.running && !backend.preflighting
                                     && window.planIsCurrent && backend.refusals === 0
                                     && !backend.alreadyRunning && !backend.staged
    readonly property bool privileged: backend.sudoReady

    function runPreflight() {
        if (backend.running || backend.preflighting)
            return
        const target = window.address.trim()
        if (target === "")
            return
        backend.selectedRef = target
        backend.preflight(target)
    }

    function applySelected() {
        if (!window.canApply)
            return
        if (window.privileged)
            backend.applyRebase(backend.selectedRef)
        else
            backend.openInTerminal("apply")
        window.showConsole = true
    }

    function continueRebase() {
        if (backend.running || backend.stateRef === "")
            return
        if (window.privileged)
            backend.continueRebase()
        else
            backend.openInTerminal("continue")
        window.showConsole = true
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 18
        spacing: 12

        // ---------------------------------------------------------------- header
        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Text {
                text: qsTr("huru rebase")
                font.family: theme.pixelFontFamily
                font.pixelSize: 26
                color: theme.brightForeground
            }
            Text {
                text: qsTr("hurubase, in a window")
                font.family: theme.fontFamily
                font.pixelSize: 12
                color: theme.muted
                Layout.alignment: Qt.AlignBottom
                Layout.bottomMargin: 5
            }

            Item { Layout.fillWidth: true }

            Rectangle {
                radius: Math.min(4, theme.radius)
                color: theme.darkBackground
                border.width: 1
                border.color: theme.lighterBackground
                implicitWidth: bootedLabel.implicitWidth + 20
                implicitHeight: 24

                Text {
                    id: bootedLabel
                    anchors.centerIn: parent
                    text: backend.bootedRef !== "" ? backend.bootedRef
                                                   : qsTr("reading deployment…")
                    font.family: theme.fontFamily
                    font.pixelSize: 11
                    color: theme.foreground
                }

                ToolTip.visible: hover.hovered
                ToolTip.text: backend.bootedVersion + "  ·  " + backend.bootedDigest
                HoverHandler { id: hover }
            }

            ActionButton {
                label: backend.preflighting ? qsTr("Planning…") : qsTr("Rescan")
                enabledFlag: !backend.preflighting && !backend.running
                onClicked: backend.refresh()
            }
        }

        // ---------------------------------------------------------------- banner
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: banner.implicitHeight + 30
            radius: Math.min(8, theme.radius)
            color: theme.darkBackground
            border.width: 1
            border.color: backend.stateStep !== "" ? Qt.rgba(0.48, 0.64, 0.97, 0.5)
                        : backend.staged ? Qt.rgba(1, 0.55, 0, 0.5)
                        : theme.lighterBackground

            RowLayout {
                id: banner
                anchors.fill: parent
                anchors.margins: 15
                spacing: 16

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Text {
                        Layout.fillWidth: true
                        text: backend.headline
                        wrapMode: Text.WordWrap
                        font.family: theme.fontFamily
                        font.pixelSize: 19
                        font.bold: true
                        color: !backend.hurubaseFound ? theme.red
                             : backend.stateStep !== "" ? theme.accent
                             : backend.staged ? theme.yellow
                             : theme.green
                    }
                    Text {
                        Layout.fillWidth: true
                        text: backend.detail
                        wrapMode: Text.WordWrap
                        font.family: theme.fontFamily
                        font.pixelSize: 12
                        lineHeight: 1.25
                        color: theme.foreground
                    }
                }

                ColumnLayout {
                    spacing: 8

                    ActionButton {
                        visible: backend.stateRef !== ""
                        label: qsTr("Continue  (C)")
                        primary: true
                        enabledFlag: !backend.running
                        onClicked: window.continueRebase()
                    }

                    ActionButton {
                        visible: backend.stateRef !== "" || backend.deployments > 1
                        label: window.confirmRollback ? qsTr("Roll back — sure?") : qsTr("Roll back")
                        enabledFlag: !backend.running
                        onClicked: {
                            if (!window.confirmRollback) {
                                window.confirmRollback = true
                                return
                            }
                            window.confirmRollback = false
                            if (window.privileged)
                                backend.rollback()
                            else
                                backend.openInTerminal("rollback")
                            window.showConsole = true
                        }
                    }
                }
            }
        }

        // ---------------------------------------------------------------- targets
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 12

            Rectangle {
                Layout.fillHeight: true
                Layout.preferredWidth: 400
                Layout.minimumWidth: 320
                radius: Math.min(8, theme.radius)
                color: theme.darkBackground
                border.width: 1
                border.color: theme.lighterBackground

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 8

                    Text {
                        text: qsTr("targets")
                        font.family: theme.pixelFontFamily
                        font.pixelSize: 14
                        color: theme.brightForeground
                    }

                    ListView {
                        id: targets
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 2
                        model: backend.variants
                        ScrollBar.vertical: ScrollBar { }

                        delegate: VariantRow {
                            width: targets.width
                            title: modelData.name
                            desktop: modelData.desktop
                            dm: modelData.dm
                            apply: modelData.apply
                            ref: modelData.ref
                            flagship: modelData.flagship
                            selected: modelData.ref === backend.selectedRef
                            onClicked: {
                                window.address = modelData.ref
                                addressField.text = modelData.ref
                                backend.preflight(modelData.ref)
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        height: 1
                        color: theme.lighterBackground
                    }

                    Text {
                        text: qsTr("or any address")
                        font.family: theme.fontFamily
                        font.pixelSize: 11
                        color: theme.muted
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        TextField {
                            id: addressField
                            Layout.fillWidth: true
                            // No `text:` binding: it would break the moment the user types,
                            // and then a picked target would stop showing here.
                            placeholderText: qsTr("registry/owner/name:tag")
                            selectByMouse: true
                            font.family: theme.fontFamily
                            font.pixelSize: 12
                            onTextEdited: window.address = text
                            onAccepted: window.runPreflight()
                        }

                        ActionButton {
                            label: backend.preflighting ? qsTr("…") : qsTr("Plan  (P)")
                            enabledFlag: window.address.trim() !== "" && !backend.preflighting
                                         && !backend.running
                            onClicked: window.runPreflight()
                        }
                    }
                }
            }

            // ------------------------------------------------------------- plan
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 380
                radius: Math.min(8, theme.radius)
                color: theme.darkBackground
                border.width: 1
                border.color: backend.refusals > 0 ? Qt.rgba(1, 0.35, 0.35, 0.5)
                             : theme.lighterBackground

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            text: qsTr("plan")
                            font.family: theme.pixelFontFamily
                            font.pixelSize: 14
                            color: theme.brightForeground
                        }
                        Item { Layout.fillWidth: true }
                        Text {
                            visible: backend.planRef !== ""
                            text: backend.refusals > 0
                                  ? (backend.refusals === 1
                                     ? qsTr("1 refusal") : qsTr("%1 refusals").arg(backend.refusals))
                                  : backend.warnings > 0
                                    ? (backend.warnings === 1
                                       ? qsTr("1 warning") : qsTr("%1 warnings").arg(backend.warnings))
                                    : qsTr("no refusals")
                            font.family: theme.fontFamily
                            font.pixelSize: 11
                            color: backend.refusals > 0 ? theme.red
                                 : backend.warnings > 0 ? theme.yellow
                                 : theme.green
                        }
                    }

                    Flickable {
                        id: planScroll
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        contentWidth: width
                        contentHeight: planColumn.implicitHeight
                        flickableDirection: Flickable.VerticalFlick
                        ScrollBar.vertical: ScrollBar { }

                        ColumnLayout {
                            id: planColumn
                            width: planScroll.width - 10
                            spacing: 14

                            Text {
                                Layout.fillWidth: true
                                visible: backend.planRef === ""
                                text: backend.preflighting
                                      ? qsTr("asking hurubase…")
                                      : qsTr("Pick a target on the left. The plan here IS "
                                             + "`hurubase --check <address>` — refusals, warnings "
                                             + "and the apply path come from the tool that would "
                                             + "do the rebase.")
                                wrapMode: Text.WordWrap
                                font.family: theme.fontFamily
                                font.pixelSize: 12
                                lineHeight: 1.3
                                color: theme.muted
                            }

                            Repeater {
                                model: backend.planSections
                                delegate: PlanSection {
                                    Layout.fillWidth: true
                                    title: modelData.title
                                    lines: modelData.lines
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Text {
                            Layout.fillWidth: true
                            text: backend.staged
                                  ? qsTr("Refused while a deployment is staged.")
                                  : !backend.privileged
                                    ? qsTr("sudo needs a password — the run opens in foot.")
                                    : qsTr("sudo is passwordless here, so the run stays in this window.")
                            wrapMode: Text.WordWrap
                            font.family: theme.fontFamily
                            font.pixelSize: 10
                            color: theme.muted
                        }

                        ActionButton {
                            label: window.confirmRollback ? qsTr("…") : qsTr("Apply rebase  (A)")
                            primary: true
                            enabledFlag: window.canApply
                            onClicked: window.applySelected()
                        }
                    }
                }
            }
        }

        // -------------------------------------------------------------- console
        Rectangle {
            Layout.fillWidth: true
            visible: window.showConsole && (backend.output !== "" || backend.running
                                            || backend.awaitingPrompt)
            Layout.preferredHeight: backend.awaitingPrompt ? 250 : 210
            Layout.minimumHeight: 140
            radius: Math.min(8, theme.radius)
            color: theme.darkerBackground
            border.width: 1
            border.color: backend.awaitingPrompt ? theme.accent
                         : backend.outputIsError ? theme.red
                         : theme.lighterBackground

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        text: backend.actionLabel !== "" ? backend.actionLabel : qsTr("output")
                        font.family: theme.pixelFontFamily
                        font.pixelSize: 13
                        color: backend.outputIsError ? theme.red : theme.brightForeground
                    }
                    Item { Layout.fillWidth: true }
                    Text {
                        visible: backend.lastExit !== 0 && !backend.running
                        text: qsTr("exit %1").arg(backend.lastExit)
                        font.family: theme.fontFamily
                        font.pixelSize: 10
                        color: theme.red
                    }
                    ActionButton {
                        visible: backend.running
                        label: qsTr("Stop")
                        onClicked: backend.cancelRun()
                    }
                }

                Flickable {
                    id: consoleScroll
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentHeight: consoleText.implicitHeight
                    flickableDirection: Flickable.VerticalFlick
                    ScrollBar.vertical: ScrollBar { }

                    onContentHeightChanged: contentY = Math.max(0, contentHeight - height)

                    TextEdit {
                        id: consoleText
                        width: consoleScroll.width
                        text: backend.output
                        readOnly: true
                        selectByMouse: true
                        wrapMode: TextEdit.WrapAtWordBoundaryOrAnywhere
                        font.family: "monospace"
                        font.pixelSize: 11
                        color: backend.outputIsError ? theme.red : theme.foreground
                    }
                }

                // hurubase's own question, with the answer going back over the
                // pty exactly as a typed y/n would.
                Rectangle {
                    Layout.fillWidth: true
                    visible: backend.awaitingPrompt
                    implicitHeight: promptRow.implicitHeight + 16
                    radius: Math.min(6, theme.radius)
                    color: theme.darkBackground
                    border.width: 1
                    border.color: theme.accent

                    RowLayout {
                        id: promptRow
                        anchors.fill: parent
                        anchors.margins: 8
                        spacing: 10

                        Text {
                            Layout.fillWidth: true
                            text: backend.promptText
                            wrapMode: Text.WordWrap
                            font.family: theme.fontFamily
                            font.pixelSize: 12
                            color: theme.brightForeground
                        }

                        ActionButton {
                            label: qsTr("No  (n)")
                            onClicked: backend.answerPrompt(false)
                        }
                        ActionButton {
                            label: qsTr("Yes  (y)")
                            primary: true
                            onClicked: backend.answerPrompt(true)
                        }
                    }
                }
            }
        }

        // ---------------------------------------------------------------- footer
        RowLayout {
            Layout.fillWidth: true
            Text {
                text: qsTr("P plan  ·  A apply  ·  C continue  ·  L console  ·  Q quit")
                font.family: theme.fontFamily
                font.pixelSize: 10
                color: theme.muted
            }
            Item { Layout.fillWidth: true }
            Text {
                text: backend.hurubaseFound ? backend.hurubasePath : qsTr("hurubase not found")
                font.family: theme.fontFamily
                font.pixelSize: 10
                color: backend.hurubaseFound ? theme.muted : theme.red
            }
        }
    }
}
