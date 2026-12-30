/*
  controlstraces.qml

  This file is part of GammaRay, the Qt application inspection and manipulation tool.

  SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>

  SPDX-License-Identifier: GPL-2.0-or-later

  Contact KDAB at <info@kdab.com> for commercial licensing options.
*/

import QtQuick
import QtQuick.Controls.Basic

Item {
    width: 200
    height: 150

    Pane {
        objectName: "pane"
        x: 10
        y: 20
        width: 100
        height: 80
        padding: 5
        leftPadding: 7

        Label {
            text: "not a control"
        }

        Button {
            objectName: "button"
            width: 40
            height: 30
        }
    }

    Button {
        objectName: "hiddenButton"
        visible: false
    }
}
