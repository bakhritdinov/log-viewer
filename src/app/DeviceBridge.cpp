#include "app/DeviceBridge.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QKeySequence>

namespace lv {

void DeviceBridge::setShareHandler(ShareHandler handler)
{
    m_share = std::move(handler);
    emit changed();
}

void DeviceBridge::setFileHandlers(SaveHandler save, OpenHandler open)
{
    m_save = std::move(save);
    m_open = std::move(open);
    emit changed();
}

void DeviceBridge::share(const QString& title, const QString& url)
{
    if (m_share) m_share(title, url);
}

void DeviceBridge::saveFile(const QString& fileName, const QString& content)
{
    if (m_save) m_save(fileName, content);
}

void DeviceBridge::openFile()
{
    if (m_open) m_open();
}

void DeviceBridge::setSystemEditMenu(bool on)
{
    if (m_systemEditMenu == on) return;
    m_systemEditMenu = on;
    emit changed();
}

namespace {

// The focused object, if it takes text.
QObject* textTarget()
{
    QObject* focus = QGuiApplication::focusObject();
    if (!focus) return nullptr;
    QInputMethodQueryEvent query(Qt::ImEnabled | Qt::ImHints);
    QCoreApplication::sendEvent(focus, &query);
    return query.value(Qt::ImEnabled).toBool() ? focus : nullptr;
}

}   // namespace

void DeviceBridge::insertText(const QString& text) const
{
    QObject* target = textTarget();
    if (!target || text.isEmpty()) return;
    QInputMethodQueryEvent query(Qt::ImHints);
    QCoreApplication::sendEvent(target, &query);
    QString line = text;
    if (!Qt::InputMethodHints(query.value(Qt::ImHints).toInt()).testFlag(Qt::ImhMultiLine))
        line = text.trimmed().replace(QStringLiteral("\r\n"), QStringLiteral(" ")).replace(u'\n', u' ');
    QInputMethodEvent event;
    event.setCommitString(line);
    QCoreApplication::sendEvent(target, &event);
}

void DeviceBridge::deleteBackward(bool word) const
{
    QObject* target = textTarget();
    if (!target) return;
    const QList<QKeySequence> wordKeys = QKeySequence::keyBindings(QKeySequence::DeleteStartOfWord);
    const QKeyCombination key = word && !wordKeys.isEmpty() ? wordKeys.first()[0] : QKeyCombination(Qt::Key_Backspace);
    QKeyEvent press(QEvent::KeyPress, key.key(), key.keyboardModifiers());
    QKeyEvent release(QEvent::KeyRelease, key.key(), key.keyboardModifiers());
    QCoreApplication::sendEvent(target, &press);
    QCoreApplication::sendEvent(target, &release);
}

void DeviceBridge::select(int anchor, int cursor) const
{
    QObject* target = textTarget();
    if (!target) return;
    QInputMethodEvent event({},
                            { QInputMethodEvent::Attribute(QInputMethodEvent::Selection, anchor, cursor - anchor) });
    QCoreApplication::sendEvent(target, &event);
}

}   // namespace lv
