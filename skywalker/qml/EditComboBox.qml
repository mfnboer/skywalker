import QtQuick
import QtQuick.Controls

ComboBox {
    property int radius: guiSettings.radius
    required property int editableIndex
    property string initialEditValue
    property string placeHolderText
    property string borderColor: guiSettings.buttonColor
    property string textColor: guiSettings.textColor
    property bool indexChangeEnabled: true
    property bool valid: true
    property int enterKeyType: Qt.EnterKeyDefault
    property bool restoreIndexAfterEdit: true
    readonly property string textInputText: textInput.text

    signal inputTextChanged(var textInput)
    signal editingFinished(string text)

    id: comboBox
    implicitHeight: textInput.implicitHeight + 10
    editable: currentIndex === editableIndex

    onCurrentIndexChanged: {
        if (currentIndex === editableIndex) {
            textInput.text = initialEditValue

            if (indexChangeEnabled) {
                textInput.forceActiveFocus()
                Qt.inputMethod.show()
            }
        }
        else {
            textInput.text = textAt(currentIndex)
        }
    }

    contentItem: WordsInput {
        id: textInput
        leftPadding: 10
        verticalAlignment: Text.AlignVCenter
        color: comboBox.textColor
        enabled: comboBox.editable
        font.pointSize: guiSettings.scaledFont(9/8)
        inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
        EnterKey.type: comboBox.enterKeyType
        text: comboBox.displayText
        clip: true

        onDisplayTextChanged: {
            if (comboBox.currentIndex === comboBox.editableIndex)
                comboBox.inputTextChanged(textInput)
        }

        onEditingFinished: {
            if (comboBox.currentIndex === comboBox.editableIndex)
                comboBox.editingFinished(text)
        }

        onAccepted: {
            if (comboBox.currentIndex === comboBox.editableIndex) {
                comboBox.editingFinished(text)

                // When the user pressed the ENTER KEY on Android, then the currentIndex
                // gets set to -1 after onAccepted is done. I don't now why. With
                // this timer we set it back to the editable entry.
                acceptedTimer.go(text)
            }
        }

        AccessibleText {
            id: placeHolder
            width: textInput.width
            height: textInput.height
            padding: textInput.padding
            leftPadding: textInput.leftPadding
            rightPadding: textInput.rightPadding
            verticalAlignment: textInput.verticalAlignment
            font.pointSize: textInput.font.pointSize
            color: guiSettings.placeholderTextColor
            text: placeHolderText
            visible: textInput.displayText.length === 0 && placeHolderText

            Accessible.ignored: true
        }
    }

    // For some reason the background item gets positioned too low??
    // background: Item {}
    background: Rectangle {
        implicitWidth: 140
        implicitHeight: 34
        radius: comboBox.radius
        border.color: comboBox.borderColor
        border.width: comboBox.activeFocus ? 1 : 0
        color: comboBox.valid ? guiSettings.textInputBackgroundColor : guiSettings.textInputInvalidColor
    }

    Timer {
        property string editText

        id: acceptedTimer
        interval: 100
        onTriggered: {
            // HACK
            // The index went to -1. For the combo box on WebTilePage that is
            // fine, but we need to sestore the input text...
            // If we restore the index, then the keyboard pops up??
            if (restoreIndexAfterEdit)
                currentIndex = editableIndex
            else
                textInput.text = editText
        }

        function go(text) {
            editText = text
            start()
        }
    }

    function setEditText(text) {
        textInput.text = text
        editingFinished(text)
    }

    function setSelection(value) {
        indexChangeEnabled = false
        const index = comboBox.indexOfValue(value)

        if (index >= 0)
            currentIndex = index
        else
            currentIndex = editableIndex

        indexChangeEnabled = true
    }
}
