#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <functional>

namespace lv {

// What the device offers beyond Qt (Session.device): the system "Send…" sheet,
// saving / opening a file the user picks and the system's own edit menu on
// text fields. The platform plugs these in (the browser page through
// WebShell); without them the UI keeps to copying and its own edit menu.
class DeviceBridge : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Use Session.device")
    Q_PROPERTY(bool canShare READ canShare NOTIFY changed)
    Q_PROPERTY(bool canExchangeFiles READ canExchangeFiles NOTIFY changed)
    Q_PROPERTY(bool systemEditMenu READ systemEditMenu NOTIFY changed)

public:
    using ShareHandler = std::function<void(const QString& title, const QString& url)>;
    using SaveHandler = std::function<void(const QString& fileName, const QString& content)>;
    using OpenHandler = std::function<void()>;   // answers with fileOpened()

    explicit DeviceBridge(QObject* parent = nullptr) : QObject(parent) {}

    bool canShare() const { return bool(m_share); }
    bool canExchangeFiles() const { return m_save && m_open; }
    // The system shows its own edit menu (Paste, Select…) on the field being
    // edited (the browser: its input lies over the field).
    bool systemEditMenu() const { return m_systemEditMenu; }

    // The platform side.
    void setShareHandler(ShareHandler handler);
    void setFileHandlers(SaveHandler save, OpenHandler open);
    void setSystemEditMenu(bool on);
    // The text of the file the user picked after openFile().
    void deliverFile(const QString& content) { emit fileOpened(content); }

    Q_INVOKABLE void share(const QString& title, const QString& url);
    Q_INVOKABLE void saveFile(const QString& fileName, const QString& content);
    Q_INVOKABLE void openFile();
    // Editing the focused text field for the platform, which on phones gets
    // what Qt misses (the browser's paste, the keyboard's ⌫, where its own
    // edit menu put the cursor). Text replaces the selection; a single-line
    // field gets it on one line.
    Q_INVOKABLE void insertText(const QString& text) const;
    // ⌫: the selection or the character before the cursor; `word`: the word.
    Q_INVOKABLE void deleteBackward(bool word = false) const;
    // The selection from `anchor` to `cursor` (equal: only the cursor), where
    // the platform's own editing put it.
    Q_INVOKABLE void select(int anchor, int cursor) const;

signals:
    void changed();
    void fileOpened(const QString& content);

private:
    ShareHandler m_share;
    SaveHandler m_save;
    OpenHandler m_open;
    bool m_systemEditMenu = false;
};

}   // namespace lv
