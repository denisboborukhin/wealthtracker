import QtQuick
import QtQuick.Window
import QtTest
import WealthTracker

TestCase {
    id: test
    name: "ConnectionDialog"
    width: 1100
    height: 850
    visible: true
    when: windowShown
    property var openedDialog: null

    QtObject {
        id: mock
        signal retailConnectionChanged(string connectorId)
        property var states: ({})
        property var calls: []
        property var bankConnections: []
        property var connectionStates: ({})
        property string connectionMessage: "Selected connection"
        property string syncStatus: "Global status"
        property string zenPluginId: ""
        property string zenPluginBundlePath: ""
        property string zenPluginInstitution: ""
        property var zenPluginFields: []
        property bool zenPluginRunning: false
        property string zenPluginPrompt: ""
        property bool zenPluginPromptSecret: true
        property bool zenPluginAutoUpdate: false
        property string zenPluginLastSync: ""
        property string zenPluginNextSync: ""
        function retailConnectionState(id) { return states[id] ? Object.assign({}, states[id]) : ({}) }
        function describeBankConnection(id) { calls.push(["describe", id]) }
        function prepareRetailConnection(id) { calls.push(["prepare", id]) }
        function beginRetailLogin(id) {
            calls.push(["begin", id])
            states[id].syncRunning = false
            states[id].loginActive = true
            retailConnectionChanged(id)
        }
        function cancelRetailLogin(id) {
            calls.push(["cancel", id])
            states[id].loginActive = false
            retailConnectionChanged(id)
        }
        function disconnectRetailConnection(id) {
            calls.push(["disconnect", id])
            states[id].connected = false
            states[id].cleanupPending = true
            states[id].cleanupRunning = true
            states[id].loginStatus = "Удаляем данные банка…"
            retailConnectionChanged(id)
        }
        function openRetailCertificateInstructions(id) { calls.push(["certificates", id]); return true }
    }
    Component { id: pageComponent; ConnectionsPage {} }

    function createPage(w) {
        width = w
        test.Window.window.width = w
        mock.states = ({})
        mock.calls = []
        mock.syncStatus = "Global status"
        for (const id of ["tbank-retail", "alfa-retail", "vtb-retail", "ozon-retail"])
            mock.states[id] = {supported: true, connected: true, loginActive: false,
                syncRunning: false, autoUpdate: false, lastSync: "last", nextSync: "next",
                loginStatus: id + " selected status", webView: null, certificateHelpRequired: false}
        const page = createTemporaryObject(pageComponent, test, {width: width, height: height, app: mock})
        verify(page !== null)
        return page
    }
    function open(page, id) {
        page.openConnection(id, "Synthetic bank", "Synthetic method", "Saved", true, true)
        openedDialog = findChild(page, "connectionDialog")
        verify(openedDialog !== null)
        tryCompare(openedDialog, "opened", true)
        return openedDialog
    }
    function cleanup() {
        if (openedDialog) {
            openedDialog.close()
            tryCompare(openedDialog, "opened", false)
            openedDialog = null
        }
    }
    function test_selectedBankStatus_data() {
        return [{tag: "phone", w: 320}, {tag: "desktop", w: 1100}]
    }
    function test_selectedBankStatus(data) {
        const page = createPage(data.w)
        const dialog = open(page, "vtb-retail")
        const status = findChild(dialog, "connectedRetailStatus")
        verify(status !== null && status.visible)
        compare(status.text, "vtb-retail selected status")
        compare(mock.calls, [["describe", "vtb-retail"], ["prepare", "vtb-retail"]])
        mock.syncStatus = "Another bank is updating"
        mock.states["alfa-retail"].loginStatus = "Other bank failure"
        mock.retailConnectionChanged("alfa-retail")
        compare(status.text, "vtb-retail selected status")
        mock.states["vtb-retail"].loginStatus = "Selected bank refreshed"
        mock.retailConnectionChanged("vtb-retail")
        compare(status.text, "Selected bank refreshed")
        verify(waitForRendering(dialog.contentItem))
        verify(dialog.x >= 0 && dialog.y >= 0)
        verify(dialog.x + dialog.width <= width)
        verify(dialog.y + dialog.height <= height)
        mouseClick(findChild(dialog, "closeConnectionDialog"))
        tryCompare(dialog, "opened", false)
    }
    function test_certificateActionAndCancel_data() {
        return [{tag: "phone", w: 320}, {tag: "desktop", w: 1100}]
    }
    function test_certificateActionAndCancel(data) {
        const page = createPage(data.w)
        mock.states["alfa-retail"].loginActive = true
        mock.states["alfa-retail"].certificateHelpRequired = true
        const dialog = open(page, "alfa-retail")
        const help = findChild(dialog, "certificateInstructions")
        verify(help !== null && help.visible && help.enabled)
        verify(waitForRendering(help))
        const left = help.mapToItem(dialog.contentItem, 0, 0).x
        verify(left >= 0 && left + help.width <= dialog.width)
        mouseClick(help)
        compare(mock.calls[mock.calls.length - 1], ["certificates", "alfa-retail"])
        mouseClick(findChild(dialog, "closeConnectionDialog"))
        tryCompare(dialog, "opened", false)
        compare(mock.calls[mock.calls.length - 1], ["cancel", "alfa-retail"])
        verify(!mock.states["alfa-retail"].loginActive)
    }
    function test_openBank_data() {
        const rows = []
        for (const id of ["tbank-retail", "alfa-retail", "vtb-retail", "ozon-retail"])
            for (const w of [320, 1100]) rows.push({tag: id + "-" + w, id, w})
        return rows
    }
    function test_openBank(data) {
        const page = createPage(data.w)
        const state = mock.states[data.id]
        state.loginStatus = "Не удалось подтвердить доступ к счетам."
        const dialog = open(page, data.id)
        const action = findChild(dialog, "openRetailBank")
        verify(action !== null && action.visible && action.enabled)
        compare(action.text, "Открыть банк")
        verify(waitForRendering(dialog.contentItem))
        const rows = new Set()
        for (const name of ["closeConnectionDialog", "openRetailBank", "refreshRetailBank", "disconnectRetailBank"]) {
            const button = findChild(dialog, name)
            verify(button !== null && button.visible)
            const position = button.mapToItem(dialog.contentItem, 0, 0)
            verify(position.x >= 0 && position.x + button.width <= dialog.width)
            rows.add(position.y)
        }
        compare(rows.size, data.w === 320 ? 2 : 1)
        state.connected = false
        mock.retailConnectionChanged(data.id)
        verify(action.visible && action.enabled)
        compare(action.text, "Открыть банк")
        state.syncRunning = true
        mock.retailConnectionChanged(data.id)
        verify(action.visible && action.enabled)
        verify(waitForRendering(action))
        mouseClick(action)
        compare(mock.calls[mock.calls.length - 1], ["begin", data.id])
        verify(!action.visible)
        mock.cancelRetailLogin(data.id)
        verify(action.visible && action.enabled)
    }
    function test_institutionNameIsLiteral() {
        const page = createPage(1100)
        const markup = '<b>Bank</b><img src="http://127.0.0.1:9/not-loaded">'
        page.openConnection("vtb-retail", markup, "Synthetic method", "Saved", true, true)
        openedDialog = findChild(page, "connectionDialog")
        tryCompare(openedDialog, "opened", true)
        const institution = findChild(openedDialog, "connectionInstitution")
        compare(institution.textFormat, Text.PlainText)
        compare(institution.text, markup)
    }

    function test_androidCleanupRetryFromDisconnectedDialog() {
        const page = createPage(320)
        const id = "vtb-retail"
        const dialog = open(page, id)
        const openBank = findChild(dialog, "openRetailBank")
        const disconnect = findChild(dialog, "disconnectRetailBank")
        verify(disconnect.visible && disconnect.enabled)
        verify(waitForRendering(disconnect))
        mouseClick(disconnect)
        verify(dialog.opened)
        verify(!openBank.visible)
        verify(disconnect.visible && !disconnect.enabled)
        compare(disconnect.text, "Удалить данные банка")

        mock.states[id].cleanupRunning = false
        mock.states[id].loginStatus = "Не удалось удалить данные банка. Повторите удаление."
        mock.retailConnectionChanged(id)
        verify(disconnect.enabled && !openBank.visible)
        verify(waitForRendering(dialog.contentItem))
        const x = disconnect.mapToItem(dialog.contentItem, 0, 0).x
        verify(x >= 0 && x + disconnect.width <= dialog.contentItem.width)
        mouseClick(disconnect)
        compare(mock.calls.slice(-2), [["disconnect", id], ["disconnect", id]])
        verify(!disconnect.enabled)

        mock.states[id].cleanupPending = false
        mock.states[id].cleanupRunning = false
        mock.retailConnectionChanged(id)
        verify(openBank.visible && openBank.enabled)
        verify(!disconnect.visible)
    }

}
