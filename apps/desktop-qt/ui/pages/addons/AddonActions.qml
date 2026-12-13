import QtQuick
import Halo.App
import Halo.Ui

// What the add-on pages ask: uninstalling one, after asking, and configuring
// one, through its settings page in the browser and the link it gives back.
// One for the window, shared by the Add-ons page and each add-on's page, so
// an answer is handled once. A failed change is said in a dialog.
Item {
    id: root

    required property SettingsModel model
    required property var dialogs
    /// While the add dialog is open it says its own failures.
    property bool quiet: false

    /// The add-on being changed and the link pasted for it, until the save
    /// answers.
    property var changing: null

    // Asked first: the address often carries the debrid key, and it is gone
    // from the account once uninstalled. `done` runs once it is asked for.
    function uninstall(entry, done) {
        root.dialogs.show({
            title: qsTr("Uninstall %1?").arg(entry.name),
            body: qsTr("Halo stops using it. To bring it back you need its address again."),
            primary: qsTr("Uninstall"),
            close: qsTr("Cancel"),
            destructive: true
        }, confirmed => {
            if (!confirmed)
                return
            if (done)
                done()
            root.model.removeAddon(entry.url, entry.global)
        })
    }

    // Opens the add-on's settings page in the browser, then asks for the link
    // it gives back. A failed save asks again with what was pasted and why.
    // The add-on's current address is never shown: it often carries a key.
    function configure(entry, pasted, error) {
        if (error.length > 0) {
            root.askForLink(entry, pasted, error)
            return
        }
        // Its page is not Halo's: said first, unless this site was trusted.
        const site = root.model.configureSite(entry.url)
        if (site.length === 0 || root.model.siteTrusted(site)) {
            root.openSettings(entry)
            return
        }
        root.dialogs.show({
            title: qsTr("You're leaving Halo"),
            body: qsTr("%1 isn't part of Halo. %2's settings page opens there, in your browser.")
                  .arg(site).arg(entry.name),
            check: { text: qsTr("Don't ask again for this site") },
            primary: qsTr("Go to %1").arg(site),
            close: qsTr("Cancel"),
            defaultButton: "primary"
        }, (confirmed, text, checked) => {
            if (!confirmed)
                return
            if (checked)
                root.model.trustSite(site)
            root.openSettings(entry)
        })
    }

    function openSettings(entry) {
        if (root.model.configureAddon(entry.url))
            root.askForLink(entry, "", "")
    }

    function askForLink(entry, pasted, error) {
        root.dialogs.show({
            title: qsTr("Configure %1").arg(entry.name),
            body: error.length > 0 ? error
                                   : qsTr("Finish on the add-on's page in your browser, then paste the link it gives you here."),
            bodyIsError: error.length > 0,
            field: { placeholder: qsTr("Paste the new link"), text: pasted },
            primary: qsTr("Save"),
            close: qsTr("Cancel"),
            defaultButton: "primary"
        }, (confirmed, text) => {
            if (!confirmed)
                return
            root.changing = { entry: entry, pasted: text }
            root.model.replaceAddon(entry.url, text)
        })
    }

    Connections {
        target: root.model

        function onActionFinished(what, error) {
            if (what === "addonChange") {
                const change = root.changing
                root.changing = null
                if (error.length === 0)
                    return
                if (change) {
                    root.askForLink(change.entry, change.pasted, error)
                    return
                }
            } else if (what !== "addons" || root.quiet) {
                return
            }
            if (error.length === 0)
                return
            root.dialogs.show({ title: qsTr("That didn't work"), body: error, close: qsTr("Close") }, () => {})
        }
    }
}
