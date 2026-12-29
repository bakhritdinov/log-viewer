import QtQuick
import QtTest
import LogViewer.App
import "../qml_desktop/Helpers.js" as H

// The Settings section: its screens, the phone's defaults, an environment form.
TestCase {
    name: "MobileSettings"
    when: windowShown

    property var window

    function root() { return H.windowRoot(window) }
    function byName(name) { return H.find(root(), it => it.Accessible && it.Accessible.name === name && H.isShown(it)) }
    function shownText(text) { return H.visibleText(root(), text) }
    function stack() { return H.find(page(), it => it.hasOwnProperty("depth")) }
    // Clicks after a screen has slid in (a click during the transition misses).
    function tap(item) { verify(item); tryVerify(() => !stack().busy); waitForRendering(window.contentItem); mouseClick(item) }
    function page() { return H.find(window.contentItem, it => it.hasOwnProperty("densityLabel")) }
    function stackDepth() { return stack().depth }

    function initTestCase() {
        const component = Qt.createComponent("LogViewer.Mobile", "Main")
        verify(component.status === Component.Ready, component.errorString())
        window = component.createObject(null)
        harness.scriptStartup(12)
        harness.start()
        tryCompare(Session.logs, "totalCount", 12, 3000)
        tryCompare(Session, "loading", false)
        window.section = 2
        waitForRendering(window.contentItem)
    }
    function cleanupTestCase() { window.destroy() }
    // DelegateModel::cancel: Qt's harmless note when a search resets the feed.
    function init() { failOnWarning(/^(?!.*(qt\.qpa\.fonts|Populating font|DelegateModel::cancel)).*$/) }
    function cleanup() {
        page().popToRoot()
        tryVerify(() => stackDepth() === 1)
        window.section = 2
    }

    function test_01_phoneDefaults() {
        compare(Session.prefs.logFontSize, 14)
        compare(Session.prefs.messageLines, 2)
        compare(Session.prefs.loadStep, 1000)
        compare(Session.prefs.liveIntervalMs, 5000)
        // The Behaviour row's value (the group separator may be a no-break space).
        verify(H.find(root(), it => it.text !== undefined && String(it.text).replace(/\s/g, "") === "1000" && H.isShown(it)))
    }

    function test_02_appearanceScreen() {
        tap(byName("Внешний вид"))
        tryVerify(() => stackDepth() === 2)
        tryVerify(() => shownText("Плотность"))
        tap(shownText("Компактно"))
        compare(Session.prefs.density, "compact")
        tap(byName("Подсвечивать ERROR и WARN"))                // the whole row toggles
        verify(Session.prefs.tintRows)
        tap(byName("Настройки"))                                // ‹ Settings
        tryVerify(() => stackDepth() === 1)
        verify(shownText("Тёмная · компактно"))
    }

    function test_03_feedFields() {
        tap(byName("Лента"))
        tryVerify(() => stackDepth() === 2)
        const field = byName("Поле для карточки")
        field.text = "trace_id"
        tap(byName("Добавить поле"))
        compare(Session.prefs.extraColumns, ["trace_id"])
        verify(byName("Фильтр: trace_id"))                      // listed as a chip
        Session.prefs.removeColumn("trace_id")
    }

    function test_04_resetAsks() {
        Session.prefs.loadStep = 20000
        tap(byName("Поведение"))
        tryVerify(() => stackDepth() === 2)
        tap(shownText("Вернуть настройки по умолчанию"))
        tryVerify(() => shownText("Сбросить настройки?"))
        tap(H.find(root(), it => it.text === "Сбросить" && it.hasOwnProperty("variant") && H.isShown(it)))
        tryCompare(Session.prefs, "loadStep", 1000)             // the phone's default again
        tryVerify(() => shownText("Настройки сброшены"))
    }

    function test_05_environmentLeaveAsks() {
        tap(H.find(window.contentItem, it => it.Accessible && it.Accessible.name === "DEV" && it.hasOwnProperty("subtitle") && H.isShown(it)))
        tryVerify(() => stackDepth() === 2)
        const url = byName("URL Grafana")
        tryCompare(url, "text", "https://dev-grafana")
        url.text = "https://other"
        url.textEdited()
        tap(byName("Настройки"))
        tryVerify(() => shownText("Сохранить изменения в DEV?"))
        tap(shownText("Не сохранять"))
        tryVerify(() => stackDepth() === 1)
        compare(Session.environments.get(0).host, "dev-grafana")   // nothing saved
    }

    function test_06_secondTapOnTheTabGoesBackToTheList() {
        tap(byName("Внешний вид"))
        tryVerify(() => stackDepth() === 2)
        tap(H.findAll(window.contentItem, it => it.Accessible && it.Accessible.name === "Настройки" && it.hasOwnProperty("checkable") && H.isShown(it)).pop())
        tryVerify(() => stackDepth() === 1)
    }

    // A device with files (the browser): export and import in "Version and data".
    function test_07_exportAndImport() {
        Session.saveCurrentQuery("Q1")
        harness.plugDevice()
        tap(byName("Версия и данные"))
        tryVerify(() => stackDepth() === 2)
        tap(H.find(root(), it => it.text === "Экспорт" && it.hasOwnProperty("variant") && H.isShown(it)))
        verify(harness.lastSaved.startsWith("logviewer-queries.json|"))
        const json = harness.lastSaved.slice(harness.lastSaved.indexOf("|") + 1)
        Session.removeSavedQuery(Session.savedQueries.get(0).id)
        tap(H.find(root(), it => it.text === "Импорт из файла" && it.hasOwnProperty("variant") && H.isShown(it)))
        compare(harness.fileRequests, 1)
        harness.deliverFile(json)
        tryCompare(Session.savedQueries, "count", 1)
        tryVerify(() => shownText("Добавлен 1 запрос"))
    }

    // Feedback: going between settings screens flickered — the screens were
    // transparent, so the one sliding away showed through the new one.
    function test_08_screensAreOpaque() {
        tryVerify(() => !stack().busy)
        verify(stack().clip)
        compare(stack().currentItem.color.a, 1)
        tap(byName("Внешний вид"))
        tryVerify(() => stackDepth() === 2 && !stack().busy)
        compare(stack().currentItem.color.a, 1)
        tap(byName("Настройки"))
        tryVerify(() => stackDepth() === 1)
    }

    // Feedback: on the phone (the browser) a field could not be selected,
    // ⌫ did not delete and pasting pasted nothing. A long press opens an edit
    // menu; the page hands ⌫ and the browser's paste to Session.device.
    function test_09_editingByTouch() {
        tap(H.find(window.contentItem, it => it.Accessible && it.Accessible.name === "DEV" && it.hasOwnProperty("subtitle") && H.isShown(it)))
        tryVerify(() => stackDepth() === 2)
        window.requestActivate()
        tryVerify(() => window.active)
        const url = byName("URL Grafana")
        tryCompare(url, "text", "https://dev-grafana")
        tap(url)                                                  // once the screen has slid in
        verify(url.activeFocus)
        const menu = H.find(url, it => it.hasOwnProperty("openAt")).menu
        const item = name => H.find(menu.contentItem, it => it.objectName === name)
        const longPress = () => {
            mousePress(url, 40, url.height / 2)
            wait(Qt.styleHints.mousePressAndHoldInterval + 300)
            mouseRelease(url, 40, url.height / 2)
            tryVerify(() => menu.opened)
            tryVerify(() => !menu.enter || !menu.enter.running)
            waitForRendering(window.contentItem)                  // the items laid out
        }

        longPress()
        verify(item("selectAllItem").visible && item("pasteItem").visible)
        verify(!item("copyItem").visible && !item("cutItem").visible)
        mouseClick(item("selectAllItem"))
        compare(url.selectedText, "https://dev-grafana")
        tryVerify(() => menu.opened)                              // again, with Cut and Copy
        waitForRendering(window.contentItem)
        verify(item("copyItem").visible && item("cutItem").visible)
        verify(url.activeFocus)                                   // the keyboard stays
        menu.close()
        tryVerify(() => !menu.visible)

        Session.device.deleteBackward()                           // ⌫ over the selection
        compare(url.text, "")
        Session.device.insertText("https://grafana.example/x")
        Session.device.deleteBackward()
        compare(url.text, "https://grafana.example/")
        Session.device.deleteBackward(true)                       // ⌫ held: a word
        verify(url.text.length < "https://grafana.example/".length)

        // The browser shows the system's own edit menu over the field: its
        // paste comes as text, the cursor it places comes back, and the field
        // has no menu of its own.
        url.selectAll()
        Session.device.insertText("https://prod-grafana\n")
        compare(url.text, "https://prod-grafana")                 // over the selection, on one line
        Session.device.select(8, 12)
        compare(url.selectedText, "prod")
        compare(url.cursorPosition, 12)
        Session.device.select(12, 8)                              // selected backwards
        compare(url.selectedText, "prod")
        compare(url.cursorPosition, 8)
        Session.device.select(3, 3)
        compare(url.selectedText, "")
        compare(url.cursorPosition, 3)
        harness.setSystemEditMenu(true)
        mousePress(url, 40, url.height / 2)
        wait(Qt.styleHints.mousePressAndHoldInterval + 300)
        mouseRelease(url, 40, url.height / 2)
        wait(200)
        verify(!menu.visible)
        harness.setSystemEditMenu(false)
        tap(byName("Настройки"))
        tryVerify(() => shownText("Сохранить изменения в DEV?")) // the form saw the edit
        tap(shownText("Не сохранять"))
        tryVerify(() => stackDepth() === 1)
    }
}
