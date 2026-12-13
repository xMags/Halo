import QtQuick
import Halo.App
import Halo.Ui

// The confirmation dialog and its queue. One per window, filling the area
// under the title bar so the window buttons keep working while it is open.
//
//   dialogs.show({ title, body, primary, close, defaultButton, destructive,
//                  bodyIsError, field, check },
//                (confirmed, text, checked) => { ... })
//
// `primary` may be left out for a message with only a close button.
// `defaultButton` is "primary" or "close": drawn in the accent and focused
// first. `destructive` draws the primary button red. `bodyIsError` draws the
// body as an error. `field` ({ placeholder, text }) adds a text field under
// the body: it takes the focus, Enter presses the primary button, and the
// primary button waits for some text. `check` ({ text }) adds a switch under
// the body, off at first, for a choice such as not asking again. The
// callback gets true for the primary button and false for the close button
// or Escape, the field's text, and whether the switch was on. A
// press outside the box does nothing. Dialogs raised while one is open wait.
FocusScope {
    id: root

    /// Whether a dialog is showing.
    readonly property bool active: current !== null

    property var queue: []
    property var current: null
    property bool closing: false
    /// What had focus before the dialog took it.
    property Item previousFocus: null
    /// Whether the primary button may answer: a dialog with a field waits
    /// for something to be entered.
    readonly property bool canConfirm: current === null || !current.options.field
                                       || field.text.trim().length > 0

    function show(options, callback) {
        queue.push({ options: options, callback: callback })
        if (current === null)
            advance()
    }

    function advance() {
        closing = false
        if (queue.length === 0) {
            current = null
            if (previousFocus)
                previousFocus.forceActiveFocus()
            previousFocus = null
            return
        }
        // What had focus before the first dialog, kept until the last one
        // closes: not a dialog's own button, nor whatever the focus fell to
        // as one closed and the next waiting one opened.
        if (previousFocus === null && Window.window)
            previousFocus = Window.window.activeFocusItem
        current = queue.shift()
        root.forceActiveFocus()
        const options = current.options
        field.text = options.field && options.field.text ? options.field.text : ""
        check.checked = false
        if (options.field) {
            field.forceActiveFocus(Qt.TabFocusReason)
            field.selectAll()
            return
        }
        const first = options.defaultButton === "close" || !options.primary ? closeButton
                                                                             : primaryButton
        first.forceActiveFocus(Qt.TabFocusReason)
    }

    function finish(confirmed) {
        if (current === null || closing)
            return
        if (confirmed && !canConfirm)
            return
        closing = true
        closeTimer.confirmed = confirmed
        closeTimer.text = field.text
        closeTimer.checked = check.checked
        closeTimer.start()
    }

    /// Drops every dialog, waiting or showing, answering each with false.
    function dismiss() {
        closeTimer.stop()
        const pending = current === null ? queue : [current].concat(queue)
        queue = []
        current = null
        advance()
        for (const entry of pending) {
            if (entry.callback)
                entry.callback(false, "", false)
        }
    }

    visible: current !== null
    enabled: visible

    // The close animation runs for this long before the dialog goes.
    Timer {
        id: closeTimer

        property bool confirmed: false
        property string text: ""
        property bool checked: false

        interval: 83
        onTriggered: {
            const done = root.current
            const entered = text
            text = ""
            root.current = null
            root.advance()
            if (done && done.callback)
                done.callback(confirmed, entered, checked)
        }
    }

    // Modal: no key reaches the page underneath, Escape dismisses, Tab
    // moves between the field, when there is one, and the dialog's buttons.
    Keys.onPressed: event => {
        event.accepted = true
        if (event.key === Qt.Key_Escape) {
            root.finish(false)
            return
        }
        const tab = event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab
        if (!tab && event.key !== Qt.Key_Left && event.key !== Qt.Key_Right)
            return
        const stops = [field, check, primaryButton, closeButton].filter(item => item.visible && item.enabled)
        if (stops.length < 2)
            return
        const at = stops.findIndex(item => item.activeFocus)
        const back = event.key === Qt.Key_Backtab || event.key === Qt.Key_Left
        const next = stops[(at + (back ? stops.length - 1 : 1)) % stops.length]
        next.forceActiveFocus(Qt.TabFocusReason)
    }

    Rectangle {
        anchors.fill: parent
        color: "#4d000000"
        opacity: root.current !== null && !root.closing ? 1 : 0

        Behavior on opacity {
            NumberAnimation {
                duration: 83
            }
        }

        // Swallows every press and scroll aimed at the page underneath.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            hoverEnabled: true
            onWheel: wheel => wheel.accepted = true
        }
    }

    Item {
        id: box

        anchors.centerIn: parent
        width: Math.min(440, root.width - 48)
        height: Math.min(root.height - 48, Math.max(184, content.implicitHeight + commands.height + 49))
        opacity: root.current !== null && !root.closing ? 1 : 0
        scale: root.current !== null && !root.closing ? 1 : 1.05

        Behavior on opacity {
            NumberAnimation {
                duration: 83
            }
        }
        Behavior on scale {
            NumberAnimation {
                duration: root.closing ? 83 : 250
                easing.type: root.closing ? Easing.Linear : Easing.OutExpo
            }
        }

        FlyoutSurface {
            anchors.fill: parent
            fill: HaloTheme.palette.flyoutSurface
            shadowOffset: 32
            shadowBlur: 1
            shadowOpacity: HaloTheme.dark ? 0.56 : 0.19
        }

        Flickable {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: rule.top
            anchors.margins: 1
            contentHeight: content.implicitHeight + 48
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Column {
                id: content

                x: 23
                y: 23
                width: parent.width - 46
                spacing: 12

                Label {
                    width: parent.width
                    wrapMode: Text.Wrap
                    text: root.current ? root.current.options.title : ""
                    font.family: HaloTheme.displayFamily
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                    lineHeight: 28
                    lineHeightMode: Text.FixedHeight
                }

                Label {
                    width: parent.width
                    wrapMode: Text.Wrap
                    text: root.current ? root.current.options.body : ""
                    color: root.current && root.current.options.bodyIsError
                           ? HaloTheme.palette.critical : HaloTheme.palette.textPrimary
                    font.pixelSize: 14
                    lineHeight: 20
                    lineHeightMode: Text.FixedHeight
                }

                TextField {
                    id: field

                    objectName: "dialogField"
                    width: parent.width
                    visible: root.current !== null && !!root.current.options.field
                    placeholderText: visible && root.current.options.field.placeholder
                                     ? root.current.options.field.placeholder : ""
                    onAccepted: root.finish(true)
                }

                Row {
                    visible: root.current !== null && !!root.current.options.check
                    spacing: 12

                    Toggle {
                        id: check

                        objectName: "dialogCheck"
                        anchors.verticalCenter: parent.verticalCenter
                        Accessible.name: checkLabel.text
                    }

                    Label {
                        id: checkLabel

                        anchors.verticalCenter: parent.verticalCenter
                        text: parent.visible ? root.current.options.check.text : ""
                        font.pixelSize: 14

                        TapHandler {
                            onTapped: check.toggle()
                        }
                    }
                }
            }
        }

        Rectangle {
            id: rule

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: commands.top
            anchors.leftMargin: 1
            anchors.rightMargin: 1
            height: PixelAlign.hairline
            PixelAlign.enabled: true
            color: HaloTheme.palette.cardStroke
        }

        // Two equal columns; a lone button takes the right one.
        Item {
            id: commands

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 80

            readonly property real columnWidth: (width - 48 - 8) / 2

            Button {
                id: primaryButton

                objectName: "dialogPrimary"
                x: 24
                y: 24
                width: commands.columnWidth
                visible: root.current !== null && !!root.current.options.primary
                // With a field, it waits for something to be entered.
                enabled: root.canConfirm
                text: visible ? root.current.options.primary : ""
                kind: {
                    if (!root.current)
                        return Button.Kind.Standard
                    if (root.current.options.destructive)
                        return Button.Kind.DangerFill
                    return root.current.options.defaultButton === "primary" ? Button.Kind.Accent
                                                                            : Button.Kind.Standard
                }
                onClicked: root.finish(true)
            }

            Button {
                id: closeButton

                objectName: "dialogClose"
                x: 24 + commands.columnWidth + 8
                y: 24
                width: commands.columnWidth
                text: root.current ? root.current.options.close : ""
                kind: root.current && root.current.options.defaultButton === "close"
                      ? Button.Kind.Accent : Button.Kind.Standard
                onClicked: root.finish(false)
            }
        }
    }
}
