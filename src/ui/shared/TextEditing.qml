pragma Singleton
import QtQml

// What the design plugs into every TextEditMenu: the system shows its own
// edit menu (Paste, Select…) on the field being edited — the browser's, over
// its input laid on the field. Then the field has no menu of its own.
QtObject {
    property bool systemMenu: false
}
