import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Layouts 1.3
import QtQuick.Window 2.2
import QtQuick.Controls.Material 2.2

import ComputerManager 1.0
import DisplaySetup 1.0
import StreamingPreferences 1.0
import SystemProperties 1.0
// @fernweh-broker-begin
import FernwehUpdater 1.0
import RemoteBroker 1.0
// @fernweh-broker-end

ApplicationWindow {
    property alias pollingActive: hostPolling.pollingActive
    PlankHostPolling {
        id: hostPolling
        manager: ComputerManager
        windowVisible: window.visible
        windowActive: window.active
    }

    function openNewConnection() {
        if (!SystemProperties.openNewConnection()) newConnectionError.open()
    }

    NavigableMessageDialog {
        id: newConnectionError
        title: qsTr("New connection")
        text: qsTr("Could not open another Fernweh window. Wait for any application update to finish, then try again.")
        standardButtons: Dialog.Ok
    }

    Shortcut {
        id: newPcShortcut
        sequences: [StandardKey.New]
        onActivated: {
            if (addPcButton.visible) addPcButton.clicked()
            else window.openNewConnection()
        }
    }

// @fernweh-broker-begin
    Timer {
        interval: 6 * 60 * 60 * 1000
        running: FernwehUpdater.supported
        repeat: true
        onTriggered: FernwehUpdater.check()
    }

// @fernweh-broker-end
    id: window
    title: Qt.application.displayName
    width: 1280
    height: 1200
    minimumHeight: 900
    minimumWidth: 620
    // Resolve the installed family once. Do not change native permission
    // windows or the video surface, and never bundle licensed type here.
    font.family: {
        const families = Qt.fontFamilies()
        for (const family of ["Replica", "Helvetica Neue", "Segoe UI"])
            if (families.indexOf(family) !== -1) return family
        return Qt.application.font.family
    }

    PlankTheme {
        id: theme
    }

    Material.theme: Material.Dark
    Material.background: theme.canvas
    Material.foreground: theme.textPrimary
    Material.primary: theme.chrome
    Material.accent: theme.accent

    Component.onCompleted: {
        // The PLANK launcher is always a normal desktop window.
        window.show()
// @fernweh-broker-begin
        FernwehUpdater.check()

        // A brand-new installation starts with the first sign-in wizard on
        // top of the remote sign-in (main.cpp / OnboardingController decide).
        if (typeof showOnboarding !== "undefined" && showOnboarding) {
            stackView.push("qrc:/gui/OnboardingView.qml")
        }

// @fernweh-broker-end
        // Display any modal dialogs for configuration warnings
        if (SystemProperties.isWow64) {
            wow64Dialog.open()
        }
        else if (SystemProperties.hardwareCapabilityKnown && !SystemProperties.hasHardwareAcceleration) {
            if (SystemProperties.isRunningXWayland) {
                xWaylandDialog.open()
            }
            else {
                noHwDecoderDialog.open()
            }
        }

    }
  
    // ToolTip is an attached property and must be hosted on an Item rather
    // than directly on ApplicationWindow under Qt 6.10.
    Item {
        visible: false
        width: 0
        height: 0

        Text {
            id: tooltipTextLayoutHelper
            visible: false
            font: ToolTip.toolTip.font
            text: ToolTip.toolTip.text
        }

        ToolTip.toolTip.contentWidth: Math.min(tooltipTextLayoutHelper.width, 400)
    }

    function goBack() {
        stackView.pop()
    }

    StackView {
        id: stackView
        initialItem: initialView
        anchors.fill: parent
        focus: true

        onCurrentItemChanged: {
            // Ensure focus travels to the next view when going back
            if (currentItem) {
                currentItem.forceActiveFocus()
            }
        }

        Keys.onEscapePressed: {
            if (depth > 1) {
                goBack()
            }
            else {
                quitConfirmationDialog.open()
            }
        }

        Keys.onBackPressed: {
            if (depth > 1) {
                goBack()
            }
            else {
                quitConfirmationDialog.open()
            }
        }

        Keys.onMenuPressed: {
            settingsButton.clicked()
        }

    }

    // The display setup wizard: from the first connect with new screens, a
    // workstation's Settings…, Settings > Displays and the banner below.
    DisplaySetupDialog {
        id: screensDialog
    }

    function openDisplaySetup(hostId, hostName, reason, connectAfter, page) {
        screensDialog.openFor(hostId, hostName, reason, connectAfter, page)
    }

    // Screens changed (dock, undock, a lid opened) while no stream runs.
// @fernweh-broker-begin
    BrokerSessionBanner {
        z: 20
        message: RemoteBroker.sessionNotice
        width: Math.min(760, parent.width - 40)
        height: implicitHeight
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: 12
        onDismissed: RemoteBroker.dismissSessionNotice()
    }

// @fernweh-broker-end
    Rectangle {
        id: displayBanner
        readonly property bool streaming: qmltypeof(stackView.currentItem, "StreamSegue")
        readonly property bool onboarding: qmltypeof(stackView.currentItem, "OnboardingView")
        visible: DisplaySetup.bannerKind !== "" && !streaming && !onboarding && !screensDialog.visible
        z: 10
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 20
        width: Math.min(760, parent.width - 40)
        height: bannerRow.implicitHeight + 24
        radius: theme.radiusLarge
        color: theme.surfaceRaised
        border.width: 1
        border.color: DisplaySetup.bannerKind === "saved" ? theme.borderSubtle : theme.accent

        // A saved layout is only news for a moment.
        Timer {
            running: displayBanner.visible && DisplaySetup.bannerKind === "saved"
            interval: 8000
            onTriggered: DisplaySetup.dismissBanner()
        }

        RowLayout {
            id: bannerRow
            anchors.fill: parent
            anchors.margins: 12
            spacing: theme.spaceMedium

            Label {
                text: DisplaySetup.bannerText
                color: theme.textPrimary
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            Button {
                text: DisplaySetup.bannerKind === "saved" ? qsTr("Change…") :
                      DisplaySetup.bannerKind === "choose" ? qsTr("Choose screens…") : qsTr("Set up…")
                highlighted: DisplaySetup.bannerKind !== "saved"
                onClicked: {
                    var reason = DisplaySetup.bannerKind === "new" ? "new-screens" : ""
                    DisplaySetup.dismissBanner()
                    openDisplaySetup("", "", reason, false, 0)
                }
            }
            Button {
                text: DisplaySetup.bannerKind === "saved" ? qsTr("OK") : qsTr("Later")
                flat: true
                onClicked: DisplaySetup.dismissBanner()
            }
        }
    }

    // Workaround for lack of instanceof in Qt 5.9.
    //
    // Based on https://stackoverflow.com/questions/13923794/how-to-do-a-is-a-typeof-or-instanceof-in-qml
    function qmltypeof(obj, className) { // QtObject, string -> bool
        if (obj === null || obj === undefined) {
            return false
        }
        // className plus "(" is the class instance without modification
        // className plus "_QML" is the class instance with user-defined properties
        var str = obj.toString();
        return str.startsWith(className + "(") || str.startsWith(className + "_QML");
    }

    function navigateTo(url, objectType)
    {
        var existingItem = stackView.find(function(item, index) {
            return qmltypeof(item, objectType)
        })

        if (existingItem !== null) {
            // Pop to the existing item
            stackView.pop(existingItem)
        }
        else {
            // Create a new item
            stackView.push(url)
        }
    }

    component ToolbarAction: PlankAction {
        activeFocusOnTab: true
        Keys.onReturnPressed: if (enabled) clicked()
        Keys.onEnterPressed: if (enabled) clicked()
        Keys.onLeftPressed: nextItemInFocusChain(false).forceActiveFocus(Qt.BacktabFocusReason)
        Keys.onRightPressed: nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason)
        Keys.onDownPressed: if (stackView.currentItem) stackView.currentItem.forceActiveFocus(Qt.TabFocusReason)
    }

    header: ToolBar {
        id: toolBar
        readonly property int barHeight: 76
        height: barHeight
// @fernweh-broker-begin
                + (updateRow.visible ? updateRow.implicitHeight + theme.spaceSmall : 0)
// @fernweh-broker-end
        readonly property bool compact: width < 960
        readonly property bool local: qmltypeof(stackView.currentItem, "PcView")
// @fernweh-broker-begin
        readonly property bool remote: qmltypeof(stackView.currentItem, "RemoteView")
// @fernweh-broker-end

        background: Rectangle {
            color: theme.chrome

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: theme.borderSubtle
            }
        }

        RowLayout {
            spacing: theme.spaceSmall
            anchors.leftMargin: toolBar.compact ? 16 : 28
            anchors.rightMargin: anchors.leftMargin
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: toolBar.barHeight

            RowLayout {
                id: brandTools
                spacing: theme.spaceSmall
                Layout.fillWidth: true
                Layout.minimumWidth: implicitWidth
                Layout.preferredWidth: Math.max(implicitWidth, connectionTools.implicitWidth)

                NavigableToolButton {
                    // Only make the button visible if the user has navigated somewhere.
                    visible: stackView.depth > 1

                    iconSource: "qrc:/res/arrow_left.svg"

                    ToolTip.delay: 1000
                    ToolTip.timeout: 3000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Back")

                    onClicked: goBack()

                    Keys.onDownPressed: {
                        stackView.currentItem.forceActiveFocus(Qt.TabFocus)
                    }
                }

                Image {
                    id: brandMark
                    property bool decodeFailed: false
                    readonly property bool branded: !decodeFailed && typeof hasLauncherLogo !== "undefined" && hasLauncherLogo
                    onStatusChanged: {
                        // An optional operator mark must never leave the header blank.
                        if (status === Image.Error && branded)
                            Qt.callLater(function() { brandMark.decodeFailed = true })
                    }
                    source: branded ? "qrc:/brand/launcher.png" : "qrc:/res/plank-logo.png"
                    sourceSize.width: branded ? 174 : 114
                    Layout.preferredHeight: 38
                    Layout.preferredWidth: branded ? 58 : 38
                    Layout.rightMargin: 7
                    fillMode: Image.PreserveAspectFit
                    mipmap: true
                    Accessible.ignored: true
                }
                Rectangle {
                    visible: brandName.visible
                    implicitWidth: 1
                    implicitHeight: 30
                    color: theme.borderSubtle
                    Layout.rightMargin: 7
                }
                Label {
                    id: brandName
                    text: brandMark.branded ? qsTr("fernweh") : qsTr("BDE fernweh")
                    font.pixelSize: 22
                    font.weight: Font.Bold
                    font.letterSpacing: -0.5
                    color: theme.textPrimary
                    visible: toolBar.width >= 780
                }
                Label {
                    id: plankVersionLabel
                    text: SystemProperties.plankVersionString
                    visible: !toolBar.compact
                    color: theme.textDisabled
                    font.pixelSize: 12
                    Layout.rightMargin: theme.spaceMedium
                    Layout.topMargin: 4
                }
                Item { Layout.fillWidth: true }
            }
// @fernweh-broker-begin
            Rectangle {
                visible: toolBar.local || toolBar.remote
                radius: theme.radiusMedium
                color: theme.surface
                border.color: theme.borderSubtle
                implicitHeight: 44
                implicitWidth: switchRow.implicitWidth + 8
                Row {
                    id: switchRow
                    anchors.centerIn: parent
                    spacing: 2
                    ToolbarAction {
                        id: remoteButton
                        glyph: "remote"
                        text: qsTr("Remote")
                        Accessible.name: qsTr("Remote access")
                        Accessible.selected: toolBar.remote
                        selectedTab: toolBar.remote
                        flat: !toolBar.remote
                        onClicked: if (!toolBar.remote) navigateTo("qrc:/gui/RemoteView.qml", "RemoteView")
                    }
                    ToolbarAction {
                        id: localButton
                        glyph: "local"
                        text: qsTr("Local")
                        Accessible.name: qsTr("Local workstations")
                        Accessible.selected: toolBar.local
                        selectedTab: toolBar.local
                        flat: !toolBar.local
                        onClicked: if (!toolBar.local) navigateTo("qrc:/gui/PcView.qml", "PcView")
                    }
                }
            }
// @fernweh-broker-end
            Label {
                text: stackView.currentItem ? stackView.currentItem.objectName : ""
                visible: !toolBar.local && text.length > 0
// @fernweh-broker-begin
                         && !toolBar.remote
// @fernweh-broker-end
                font.pixelSize: 16
                font.weight: Font.DemiBold
                Layout.maximumWidth: Math.max(0, toolBar.width - 650)
                elide: Text.ElideRight
            }
            RowLayout {
                id: connectionTools
                spacing: theme.spaceSmall
                Layout.fillWidth: true
                Layout.minimumWidth: implicitWidth
                Layout.preferredWidth: Math.max(implicitWidth, brandTools.implicitWidth)

                Item { Layout.fillWidth: true }

                PlankInternetStatus {
                    id: networkStatus
                    monitor: internetConnectivity
                }

                ToolbarAction {
                    id: newConnectionButton
                    text: qsTr("New connection")
                    glyph: "new"
                    iconOnly: toolBar.compact
                    onClicked: window.openNewConnection()
                }

                NavigableToolButton {
                    id: addPcButton
                    visible: qmltypeof(stackView.currentItem, "PcView")

                    iconSource:  "qrc:/res/ic_add_to_queue_white_48px.svg"

                    ToolTip.delay: 1000
                    ToolTip.timeout: 3000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Add workstation") + (newPcShortcut.nativeText ? (" ("+newPcShortcut.nativeText+")") : "")

                    onClicked: {
                        addPcDialog.open()
                    }

                    Keys.onDownPressed: {
                        stackView.currentItem.forceActiveFocus(Qt.TabFocus)
                    }
                }

                NavigableToolButton {
                    id: settingsButton

                    iconSource:  "qrc:/res/settings.svg"

                    onClicked: navigateTo("qrc:/gui/SettingsView.qml", "SettingsView")

                    Keys.onDownPressed: {
                        stackView.currentItem.forceActiveFocus(Qt.TabFocus)
                    }

                    Shortcut {
                        id: settingsShortcut
                        sequence: StandardKey.Preferences
                        onActivated: settingsButton.clicked()
                    }

                    ToolTip.delay: 1000
                    ToolTip.timeout: 3000
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Settings") + (settingsShortcut.nativeText ? (" ("+settingsShortcut.nativeText+")") : "")
                }
            }
        }

// @fernweh-broker-begin
        RowLayout {
            id: updateRow
            visible: FernwehUpdater.available || FernwehUpdater.status !== ""
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: theme.spaceMedium
            anchors.rightMargin: theme.spaceMedium
            anchors.bottomMargin: theme.spaceSmall
            spacing: theme.spaceMedium

            Label {
                text: FernwehUpdater.status
                textFormat: Text.PlainText
                color: theme.textSecondary
                font.pixelSize: 13
                Layout.minimumWidth: 0
                Layout.fillWidth: true
                wrapMode: Text.Wrap
            }

            ToolbarAction {
                visible: FernwehUpdater.available
                enabled: !FernwehUpdater.busy
                text: qsTr("Update to %1").arg(FernwehUpdater.version)
                onClicked: FernwehUpdater.install()
            }
        }
// @fernweh-broker-end
    }

    ErrorMessageDialog {
        id: noHwDecoderDialog
        text: qsTr("No functioning hardware accelerated video decoder was detected by BDE fernweh. " +
                   "Your streaming performance may be severely degraded in this configuration.")
    }

    ErrorMessageDialog {
        id: xWaylandDialog
        text: qsTr("Hardware acceleration doesn't work on XWayland. Continuing on XWayland may result in poor streaming performance. " +
                   "Try running with QT_QPA_PLATFORM=wayland or switch to X11.")
    }

    NavigableMessageDialog {
        id: wow64Dialog
        standardButtons: Dialog.Ok
        text: qsTr("This BDE fernweh build isn't optimized for your PC. Please install the '%1' package for the best streaming performance.").arg(SystemProperties.friendlyNativeArchName)
    }

    // This dialog appears when quitting via keyboard.
    NavigableMessageDialog {
        id: quitConfirmationDialog
        standardButtons: Dialog.Yes | Dialog.No
        text: qsTr("Are you sure you want to quit?")
        // For keyboard navigation
        onAccepted: Qt.quit()
    }

    // HACK: This belongs in StreamSegue but keeping a dialog around after the parent
    // dies can trigger bugs in Qt 5.12 that cause the app to crash. For now, we will
    // host this dialog in a QML component that is never destroyed.
    //
    // To repro: Start a stream, cut the network connection to trigger the "Connection
    // terminated" dialog, wait until the app grid times out back to the PC grid, then
    // try to dismiss the dialog.
    ErrorMessageDialog {
        id: streamSegueErrorDialog

        property bool quitAfter: false

        onClosed: {
            if (quitAfter) {
                Qt.quit()
            }

            // StreamSegue assumes its dialog will be re-created each time we
            // start streaming, so fake it by wiping out the text each time.
            text = ""
        }
    }

    NavigableDialog {
        id: addPcDialog
        title: qsTr("Add workstation bookmark")
        modal: true
        closePolicy: Popup.CloseOnEscape
        property var virtualModeChoices: ComputerManager.plankVirtualModeChoices()

        // Give both connection fields enough room for real hostnames while
        // keeping the dialog inside smaller launcher windows. Modal, so a
        // stray click beside it cannot throw away what was typed.
        width: Math.min(640, parent.width - 40)
        height: Math.min(implicitHeight, parent.height - 20)

        function suggestedNickname(address) {
            var value = address.trim()
            if (value === "" || value.charAt(0) === "[" || /^\d{1,3}(\.\d{1,3}){3}(:\d+)?$/.test(value)) {
                return ""
            }
            return value.split(":")[0].split(".")[0]
        }

        function currentVideoProfile() {
            return addVideoSettings.videoProfile
        }

        function virtualModeSupported(mode) {
            return StreamingPreferences.plankVirtualModeSupportedForProfile(
                        mode, currentVideoProfile())
        }

        function ensureVirtualModesCompatible() {
            if (addVideoSettings.captureSource === 2) return
            var fallback = -1
            for (var i = 0; i < virtualModeChoices.length; ++i) {
                if (virtualModeChoices[i] === "4096\u00d72160") {
                    fallback = i
                    break
                }
            }
            if (fallback < 0) {
                return
            }
            if (!virtualModeSupported(virtualModeChoices[addVirtualMode1.currentIndex])) {
                addVirtualMode1.currentIndex = fallback
            }
            if (!virtualModeSupported(virtualModeChoices[addVirtualMode2.currentIndex])) {
                addVirtualMode2.currentIndex = fallback
            }
        }

        standardButtons: Dialog.Ok | Dialog.Cancel

        onOpened: {
            // Force keyboard focus on the textbox so keyboard navigation works
            addressText.forceActiveFocus()
            addVideoSettings.load(StreamingPreferences.PLANK_CAPTURE_NVFBC_8BIT,
                                  StreamingPreferences.PLANK_PROFILE_NVENC_HEVC_10BIT_444,
                                  StreamingPreferences.plankDefaultProfileBitratesKbps(), [])
            standardButton(Dialog.Ok).text = qsTr("Add")
            standardButton(Dialog.Ok).enabled = Qt.binding(function() {
                return addressText.text.trim() !== "" && nicknameText.text.trim() !== ""
            })
        }

        onClosed: {
            addressText.clear()
            nicknameText.clear()
            nicknameText.manuallyEdited = false
            addHostLayout.selectLayout(0)
            addVirtualMode1.currentIndex = 9
            addVirtualMode2.currentIndex = 1
            addScalingChoice.currentIndex = 0
            addClientDisplays.selection = "current"
        }

        onAccepted: {
            if (addressText.text && nicknameText.text) {
                ComputerManager.addNewHostManually(addressText.text.trim(),
                                                   nicknameText.text.trim(),
                                                   addHostLayout.layoutChoice,
                                                   addVirtualMode1.currentIndex,
                                                   addVirtualMode2.currentIndex,
                                                   addScalingChoice.currentIndex,
                                                   addVideoSettings.videoProfile,
                                                   addVideoSettings.captureSource,
                                                   addVideoSettings.officeBitratesKbps,
                                                   addClientDisplays.selection)
            }
        }

        ColumnLayout {
            width: parent.width

            Label {
                text: qsTr("Address or hostname")
                font.bold: true
            }

            PlankTextField {
                id: addressText
                Layout.fillWidth: true
                focus: true

                onTextEdited: {
                    if (!nicknameText.manuallyEdited) {
                        nicknameText.text = addPcDialog.suggestedNickname(text)
                    }
                }

                Keys.onReturnPressed: nicknameText.forceActiveFocus()
                Keys.onEnterPressed: nicknameText.forceActiveFocus()
            }

            Label {
                text: qsTr("Nickname")
                font.bold: true
            }

            PlankTextField {
                id: nicknameText
                property bool manuallyEdited: false

                Layout.fillWidth: true

                onTextEdited: manuallyEdited = true

                Keys.onReturnPressed: {
                    if (addressText.text && text) {
                        addPcDialog.accept()
                    }
                }

                Keys.onEnterPressed: {
                    if (addressText.text && text) {
                        addPcDialog.accept()
                    }
                }
            }

            PlankVideoSettings {
                id: addVideoSettings
                Layout.fillWidth: true
                hostAddress: addressText.text
                probingEnabled: addPcDialog.visible
                nvfbcDefaultProfile: StreamingPreferences.PLANK_PROFILE_NVENC_HEVC_10BIT_444
                onCaptureSourceEdited: addHostLayout.selectLayout(0)
                onProfileActivated: addPcDialog.ensureVirtualModesCompatible()
            }

            Label {
                Layout.topMargin: 10
                text: qsTr("Host display layout")
                font.bold: true
            }

            PlankHostLayoutBox {
                id: addHostLayout
                Layout.fillWidth: true
                captureSource: addVideoSettings.captureSource
                hostDisplayPolicy: addVideoSettings.hostDisplayPolicy
            }

            Label {
                Layout.fillWidth: true
                visible: addVideoSettings.captureSource !== 2 && addHostLayout.layoutChoice === 0
                text: visible ? ComputerManager.plankMatchClientSummary() : ""
                wrapMode: Text.Wrap
                opacity: 0.72
            }

            Label {
                text: addVideoSettings.captureSource === 2 ? qsTr("Mac desktop resolution") : qsTr("Virtual display 1 resolution")
                font.bold: true
                opacity: (addVideoSettings.captureSource === 2 ? addHostLayout.layoutChoice === 1 : addHostLayout.layoutChoice >= 2) ? 1.0 : 0.5
            }

            PlankComboBox {
                id: addVirtualMode1
                Layout.fillWidth: true
                enabled: (addVideoSettings.captureSource === 2 ? addHostLayout.layoutChoice === 1 : addHostLayout.layoutChoice >= 2)
                currentIndex: 9
                model: addPcDialog.virtualModeChoices
                delegate: ItemDelegate {
                    width: addVirtualMode1.width
                    text: modelData
                    enabled: addPcDialog.virtualModeSupported(modelData)
                    highlighted: addVirtualMode1.highlightedIndex === index
                }
            }

            Label {
                visible: addVideoSettings.captureSource !== 2
                text: qsTr("Virtual display 2 resolution")
                font.bold: true
                opacity: addHostLayout.layoutChoice === 3 ? 1.0 : 0.5
            }

            PlankComboBox {
                id: addVirtualMode2
                visible: addVideoSettings.captureSource !== 2
                Layout.fillWidth: true
                enabled: addHostLayout.layoutChoice === 3
                currentIndex: 1
                model: addPcDialog.virtualModeChoices
                delegate: ItemDelegate {
                    width: addVirtualMode2.width
                    text: modelData
                    enabled: addPcDialog.virtualModeSupported(modelData)
                    highlighted: addVirtualMode2.highlightedIndex === index
                }
            }

            PlankClientDisplayBox {
                id: addClientDisplays
                Layout.fillWidth: true
            }

            Label {
                Layout.topMargin: 10
                text: qsTr("Scaling")
                font.bold: true
            }

            PlankComboBox {
                id: addScalingChoice
                Layout.fillWidth: true
                currentIndex: 0
                model: [qsTr("Native (1:1 pixels)"), qsTr("Scaled-Span")]
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Native preserves one host pixel per streamed pixel. Scaled-Span fits the complete host desktop into the client resolution.")
                wrapMode: Text.Wrap
                opacity: 0.72
            }
        }
    }
}
