# Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

function(modbus_target_embed_translations target_name)
    if(NOT TARGET ${target_name})
        message(FATAL_ERROR "Target '${target_name}' must exist before embedding translations")
    endif()

    cmake_parse_arguments(I18N "" "OUTPUT_DIR" "TS_FILES" ${ARGN})
    if(NOT I18N_TS_FILES)
        return()
    endif()

    if(NOT I18N_OUTPUT_DIR)
        set(I18N_OUTPUT_DIR "${CMAKE_BINARY_DIR}/translations")
    endif()
    file(MAKE_DIRECTORY "${I18N_OUTPUT_DIR}")

    set(qm_files "")
    foreach(ts_file IN LISTS I18N_TS_FILES)
        get_filename_component(ts_basename "${ts_file}" NAME_WE)
        set(qm_file "${I18N_OUTPUT_DIR}/${ts_basename}.qm")
        add_custom_command(
            OUTPUT "${qm_file}"
            COMMAND Qt6::lrelease
                    -silent
                    "${ts_file}"
                    -qm "${qm_file}"
            DEPENDS "${ts_file}"
            COMMENT "Generating translation: ${ts_basename}.qm"
            VERBATIM
        )
        list(APPEND qm_files "${qm_file}")
    endforeach()

    set(generated_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
    set(resource_file "${generated_dir}/${target_name}_i18n.qrc")
    set(qm_list_file "${generated_dir}/${target_name}_i18n_qm_files.cmake")
    file(MAKE_DIRECTORY "${generated_dir}")

    set(qm_list_content "set(QM_FILES\n")
    foreach(qm_file IN LISTS qm_files)
        file(TO_CMAKE_PATH "${qm_file}" qm_file_path)
        string(APPEND qm_list_content "    \"${qm_file_path}\"\n")
    endforeach()
    string(APPEND qm_list_content ")\n")
    file(GENERATE OUTPUT "${qm_list_file}" CONTENT "${qm_list_content}")

    add_custom_command(
        OUTPUT "${resource_file}"
        COMMAND ${CMAKE_COMMAND}
                -DOUTPUT_FILE=${resource_file}
                -DQM_FILES_CMAKE=${qm_list_file}
                -P "${CMAKE_SOURCE_DIR}/cmake/GenerateEmbeddedI18nQrc.cmake"
        DEPENDS ${qm_files} "${qm_list_file}"
        COMMENT "Generating embedded i18n resource manifest for ${target_name}"
        VERBATIM
    )

    set_source_files_properties("${resource_file}" PROPERTIES
        SKIP_AUTOMOC ON
        SKIP_AUTOUIC ON
        SKIP_LINTING ON
    )
    target_sources(${target_name} PRIVATE "${resource_file}")
endfunction()

add_library(ui STATIC)

target_sources(ui PRIVATE
    common/ByteCodec.cpp
    common/ByteCodec.h
    common/CompactMenuBarStyle.cpp
    common/CompactMenuBarStyle.h
    common/ChannelSessionViewBinding.cpp
    common/ChannelSessionViewBinding.h
    common/ModbusDataHelper.h
    common/ModbusDataHelper.cpp
    common/ConnectionAlert.h
    common/FileExporter.h
    common/FileExporter.cpp
    common/FlowLayout.h
    common/FlowLayout.cpp
    common/Theme.h
    common/ThemeController.cpp
    common/ThemeController.h
    common/ThemeUi.cpp
    common/ThemeUi.h
    common/TrafficEvent.h
    common/UpdateChecker.cpp
    common/UpdateChecker.h
    application/AppLifecycleCoordinator.cpp
    application/AppLifecycleCoordinator.h
    application/ChannelSessionController.cpp
    application/ChannelSessionController.h
    application/IMainWindowView.h
    application/LanguageCoordinator.cpp
    application/LanguageCoordinator.h
    application/UpdateCoordinator.cpp
    application/UpdateCoordinator.h
    application/modbus/RequestSubmissionService.cpp
    application/modbus/RequestSubmissionService.h
    application/modbus/ModbusExecuteSpec.h
    application/modbus/IModbusPageView.h
    application/modbus/PollingController.cpp
    application/modbus/PollingController.h
    application/modbus/TrafficLogController.cpp
    application/modbus/TrafficLogController.h
    application/modbus/ModbusSessionPresenter.cpp
    application/modbus/ModbusSessionPresenter.h
    application/modbus/ModbusPagePresenter.cpp
    application/modbus/ModbusPagePresenter.h
    application/modbus/ModbusTypes.h
    application/modbus/WorkerReleaseCoordinator.cpp
    application/modbus/WorkerReleaseCoordinator.h
    assets.qrc
    MainWindow.h
    MainWindow.cpp
    UpdateInteractionView.h
    UpdateInteractionView.cpp
    UpdateCommandDialog.h
    UpdateCommandDialog.cpp
    application/AnalyzerLinkCoordinator.cpp
    application/AnalyzerLinkCoordinator.h
    application/analyzer/FrameAnalyzerPresenter.cpp
    application/analyzer/FrameAnalyzerPresenter.h
    application/tools/FrameBuilderPresenter.cpp
    application/tools/FrameBuilderPresenter.h
    shell/NavigationController.cpp
    shell/NavigationController.h
    shell/MainWindowPageBuilder.cpp
    shell/MainWindowPageBuilder.h
    views/modbus/ModbusPage.cpp
    views/modbus/ModbusPage.h
    views/network/NetworkPage.cpp
    views/network/NetworkPage.h
    views/serial/SerialPage.cpp
    views/serial/SerialPage.h
    views/converter/Ieee754ConverterWidget.cpp
    views/converter/Ieee754ConverterWidget.h
    views/converter/ModbusFrameBuilderWidget.cpp
    views/converter/ModbusFrameBuilderWidget.h
    views/tools/UtilitiesView.cpp
    views/tools/UtilitiesView.h
    widgets/BaseConnectionWidget.cpp
    widgets/BaseConnectionWidget.h
    widgets/CompactStackedWidget.h
    widgets/NetworkConnectionWidget.h
    widgets/NetworkConnectionWidget.cpp
    widgets/TcpConnectionWidget.h
    widgets/TcpConnectionWidget.cpp
    widgets/UdpConnectionWidget.h
    widgets/UdpConnectionWidget.cpp
    widgets/SerialConnectionWidget.h
    widgets/SerialConnectionWidget.cpp
    widgets/modbus/TelemetryRowView.h
    widgets/modbus/TelemetryTableModel.h
    widgets/modbus/TelemetryTableModel.cpp
    widgets/modbus/ModbusTelemetryWidget.h
    widgets/modbus/ModbusTelemetryWidget.cpp
    widgets/modbus/ModbusWorkbenchWidget.h
    widgets/modbus/ModbusWorkbenchWidget.cpp
    widgets/LogListModel.cpp
    widgets/LogListModel.h
    widgets/ByteMonitorWidget.cpp
    widgets/ByteMonitorWidget.h
    widgets/ServerClientPanel.cpp
    widgets/ServerClientPanel.h
    widgets/GenericInputWidget.cpp
    widgets/GenericInputWidget.h
    widgets/CollapsibleSection.cpp
    widgets/CollapsibleSection.h
    widgets/DisclaimerDialog.cpp
    widgets/DisclaimerDialog.h
    widgets/UpdateSettingsDialog.cpp
    widgets/UpdateSettingsDialog.h
    widgets/ModbusSettingsDialog.cpp
    widgets/ModbusSettingsDialog.h
    widgets/AboutDialog.cpp
    widgets/AboutDialog.h
    views/analyzer/FrameAnalyzerView.cpp
    views/analyzer/FrameAnalyzerView.h
    widgets/FrameStructureTreeWidget.cpp
    widgets/FrameStructureTreeWidget.h
    widgets/FrameDecodedTableView.cpp
    widgets/FrameDecodedTableView.h
    widgets/RegisterTypeDelegate.cpp
    widgets/RegisterTypeDelegate.h
)

set(ui_translation_ts
    ${CMAKE_CURRENT_SOURCE_DIR}/i18n/Modbus-Tools_zh_CN.ts
    ${CMAKE_CURRENT_SOURCE_DIR}/i18n/Modbus-Tools_zh_TW.ts
)

    set_source_files_properties(assets.qrc PROPERTIES
        SKIP_AUTOMOC ON
        SKIP_AUTOUIC ON
        SKIP_LINTING ON
    )

    modbus_target_embed_translations(ui
        OUTPUT_DIR "${CMAKE_BINARY_DIR}/translations"
        TS_FILES
            ${ui_translation_ts}
    )

add_custom_target(update_translations
    COMMAND Qt6::lupdate
            "${CMAKE_CURRENT_SOURCE_DIR}"
            "${CMAKE_SOURCE_DIR}/core"
            "${CMAKE_SOURCE_DIR}/infra"
            -ts ${ui_translation_ts}
            -no-obsolete
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    COMMENT "Updating translations using lupdate"
    VERBATIM
)

set(modbus_tools_release_bundle_dependencies Modbus-Tools)
if(MODBUS_TOOLS_UPDATER_ENABLED)
    list(APPEND modbus_tools_release_bundle_dependencies updater)
endif()

add_custom_target(release_bundle
    DEPENDS ${modbus_tools_release_bundle_dependencies}
    COMMENT "Building release bundle artifacts"
)

target_link_libraries(ui PUBLIC
    Qt6::Widgets
    Qt6::Concurrent
    Qt6::Network
    core
)

target_include_directories(ui PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

if(MODBUS_TOOLS_ENABLE_PCH AND COMMAND target_precompile_headers)
    target_precompile_headers(ui PRIVATE
        <QtCore/QObject>
        <QtCore/QString>
        <QtCore/QTimer>
        <QtGui/QIcon>
        <QtWidgets/QWidget>
        <QtWidgets/QMainWindow>
        <QtWidgets/QLayout>
        <QtWidgets/QDialog>
        <QtWidgets/QLabel>
        <QtWidgets/QMenuBar>
        <QtWidgets/QListWidget>
        <vector>
        <memory>
    )
endif()
