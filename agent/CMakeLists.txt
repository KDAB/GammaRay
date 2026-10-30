# This file is part of GammaRay, the Qt application inspection and manipulation tool.
#
# SPDX-FileCopyrightText: 2026 Klarälvdalens Datakonsult AB, a KDAB Group company <info@kdab.com>
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Contact KDAB at <info@kdab.com> for commercial licensing options.
#

# headless front end for AI agents (MCP on stdio) and scripts (JSON command line)
set(gammaray_agent_srcs
    agentserver.cpp
    agentserver.h
    agentsession.cpp
    agentsession.h
    agenttools.cpp
    agenttools.h
    main.cpp
    modelfetcher.cpp
    modelfetcher.h
)

add_executable(
    gammaray-agent
    ${gammaray_agent_srcs}
)

target_link_libraries(
    gammaray-agent
    gammaray_client
    gammaray_launcher
    gammaray_common
    gammaray_common_internal # the tool interfaces aren't exported
    Qt::Gui
    Qt::Widgets
    Qt::Network
)

gammaray_set_rpath(gammaray-agent ${BIN_INSTALL_DIR})

install(
    TARGETS gammaray-agent ${INSTALL_TARGETS_DEFAULT_ARGS}
)
