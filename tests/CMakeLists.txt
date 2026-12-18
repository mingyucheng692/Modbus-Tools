cmake_minimum_required(VERSION 3.25)

# ---------------------------------------------------------------------------
# Coverage instrumentation — controlled by ENABLE_COVERAGE option
# ---------------------------------------------------------------------------
option(ENABLE_COVERAGE "Enable code-coverage instrumentation for tests" OFF)

function(modbus_add_coverage target_name)
    if(NOT ENABLE_COVERAGE)
        return()
    endif()

    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target_name} PRIVATE -O0 -g --coverage)
        target_link_options(${target_name} PRIVATE --coverage)
    elseif(MSVC)
        target_compile_options(${target_name} PRIVATE /Od)
        # /PROFILE enables POGO instrumentation; used here as the MSVC
        # nearest equivalent for line-based coverage tooling (OpenCppCoverage).
        target_link_options(${target_name} PRIVATE /PROFILE)
    endif()
endfunction()

include(GoogleTest)

# ui is a STATIC library whose qrc-generated resource registration objects
# (Q_CONSTRUCTOR_FUNCTION → qRegisterResourceData) export no symbols. GNU ld
# drops unneeded members during static-archive extraction, so ":/i18n/..."
# stays empty in the linked test binaries (I18nWidgetTest /
# BuilderTranslationTest translator.load failures; MSVC keeps CRT-init
# members, which is why Windows CI never showed this). Force the full
# archive at every ui link site — CMake maps this to /WHOLEARCHIVE on MSVC.
set(MODBUS_UI_WHOLE_ARCHIVE "$<LINK_LIBRARY:WHOLE_ARCHIVE,ui>")
 
if(WIN32)
    set(_qt_bin_dir "")
    if(TARGET Qt6::Core)
        get_target_property(_qt_core_dll Qt6::Core IMPORTED_LOCATION_RELEASE)
        if(NOT _qt_core_dll)
            get_target_property(_qt_core_dll Qt6::Core IMPORTED_LOCATION)
        endif()
        if(NOT _qt_core_dll)
            get_target_property(_qt_core_dll Qt6::Core LOCATION)
        endif()
        if(_qt_core_dll)
            get_filename_component(_qt_bin_dir "${_qt_core_dll}" DIRECTORY)
        endif()
    endif()
    if(NOT _qt_bin_dir AND DEFINED Qt6Core_DIR)
        get_filename_component(_qt_prefix "${Qt6Core_DIR}/../../../" ABSOLUTE)
        if(EXISTS "${_qt_prefix}/bin")
            set(_qt_bin_dir "${_qt_prefix}/bin")
        endif()
    endif()
    if(_qt_bin_dir)
        file(TO_NATIVE_PATH "${_qt_bin_dir}" _qt_bin_dir_native)
    endif()
endif()

function(modbus_add_test_target target_name main_source)
    cmake_parse_arguments(TEST "SKIP_DISCOVERY" "" "SOURCES;LIBS" ${ARGN})
    if(NOT TEST_SOURCES)
        return()
    endif()

    add_executable(${target_name}
        ${main_source}
        ${TEST_SOURCES}
    )

    if(MSVC)
        # GTest uses exceptions even though production targets intentionally do not.
        target_compile_options(${target_name} PRIVATE /utf-8 /EHsc)
    endif()

    set_property(TARGET ${target_name} PROPERTY AUTOMOC ON)

    target_include_directories(${target_name} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PROJECT_SOURCE_DIR}
        ${PROJECT_SOURCE_DIR}/infra
        ${PROJECT_SOURCE_DIR}/core
        ${PROJECT_SOURCE_DIR}/ui
    )

    target_link_libraries(${target_name} PRIVATE
        GTest::gtest
        GTest::gmock
        Qt6::Test
        ${TEST_LIBS}
    )

    if(TARGET core)
        add_dependencies(${target_name} core)
    endif()
    if(TARGET infra)
        add_dependencies(${target_name} infra)
    endif()

    set_target_properties(${target_name} PROPERTIES
        TIMEOUT 300
    )

    modbus_add_coverage(${target_name})

    if(WIN32 AND _qt_bin_dir_native)
        set_target_properties(${target_name} PROPERTIES
            VS_DEBUGGER_ENVIRONMENT "PATH=${_qt_bin_dir_native};%PATH%"
        )
    endif()

    if(NOT TEST_SKIP_DISCOVERY)
        set(_test_props LABELS ${target_name})
        if(WIN32 AND _qt_bin_dir_native)
            list(APPEND _test_props
                ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${_qt_bin_dir_native}"
            )
        endif()

        gtest_discover_tests(${target_name}
            DISCOVERY_TIMEOUT 120
            PROPERTIES ${_test_props}
        )
    endif()

    install(TARGETS ${target_name}
        RUNTIME DESTINATION tests
        COMPONENT Test
    )
endfunction()

set(TEST_CORE_LOGIC_SOURCES
    unit/NoexceptContractTest.cpp
    unit/PathResolverTest.cpp
    unit/analyzer/ValueFormatterSafetyTest.cpp
    unit/analyzer/ValueFormatterTest.cpp
    unit/analyzer/AnalyzerExporterTest.cpp
    unit/analyzer/FrameBuilderModelTest.cpp
    unit/analyzer/FrameProjectionTest.cpp
    unit/analyzer/Ieee754ConverterModelTest.cpp
    unit/io/BufferedWritingChannelTest.cpp
    unit/io/ChannelOperationWorkerTest.cpp
    unit/io/SerialChannelTest.cpp
    unit/io/TcpChannelTest.cpp
    unit/io/ServerChannelWorkerTest.cpp
    unit/logging/LoggerInitTest.cpp
    unit/logging/TraceContextTest.cpp
    unit/modbus/base/ModbusAduBuilderTest.cpp
    unit/modbus/base/ModbusAddressRangeTest.cpp
    unit/modbus/base/ModbusAddressMappingTest.cpp
    unit/modbus/base/ModbusByteOrderTest.cpp
    unit/modbus/base/ModbusCrcTest.cpp
    unit/modbus/base/ModbusDataCodecTest.cpp
    unit/modbus/base/ModbusEndianCodecTest.cpp
    unit/modbus/base/ModbusFunctionTraitsTest.cpp
    unit/modbus/base/ModbusPduTest.cpp
    unit/modbus/base/ModbusPduBuilderTest.cpp
    unit/modbus/base/ModbusRawFrameTest.cpp
    unit/modbus/base/ModbusProtocolChecksTest.cpp
    unit/modbus/base/RegisterValueDecoderTest.cpp
    unit/common/TrafficStatsTest.cpp
    unit/common/ByteCodecTest.cpp
    unit/common/HexFormatTest.cpp
    unit/modbus/dispatch/WorkerLogDemotionTest.cpp
    unit/modbus/dispatch/ModbusWorkerLifecycleTest.cpp
    unit/modbus/parser/ParserRobustnessTest.cpp
    unit/modbus/parser/ParserTest.cpp
    unit/modbus/session/ModbusResponseTest.cpp
    unit/modbus/session/ModbusStateTest.cpp
    unit/modbus/session/RequestValidatorTest.cpp
    unit/modbus/session/RetryStrategyTest.cpp
    unit/update/UpdateManagerInstallStrategyTest.cpp
    unit/update/ReleaseParserTest.cpp
    unit/update/UpdaterIntegrityTest.cpp
    unit/update/PlatformReleaseAssetStrategyTest.cpp
    unit/update/UpdateCommandTemplateTest.cpp
    unit/polling/PollingStrategyTest.cpp
)

set(TEST_QT_CORE_SOURCES
    unit/infra/AtomicFileWriterTest.cpp
    unit/io/UdpChannelTest.cpp
    unit/ui/ChannelSessionControllerTest.cpp
    unit/modbus/application/ModbusPagePresenterTest.cpp
    unit/modbus/application/ModbusSessionPresenterTest.cpp
    unit/modbus/application/PollingControllerTest.cpp
    unit/modbus/application/RequestSubmissionServiceTest.cpp
    unit/modbus/application/TrafficLogControllerTest.cpp
    unit/modbus/application/WorkerReleaseCoordinatorTest.cpp
    unit/ui/AppLifecycleCoordinatorTest.cpp
    unit/ui/LanguageCoordinatorTest.cpp
    unit/ui/ConnectionStateGuardingTest.cpp
    unit/ui/FrameAnalyzerPresenterTest.cpp
    unit/infra/SettingsServiceTest.cpp
    unit/ui/UpdateCheckerTest.cpp
    unit/ui/UpdateCoordinatorTest.cpp
    unit/platform/CrashHandlerTest.cpp
)

if(WIN32)
    list(APPEND TEST_QT_CORE_SOURCES
        unit/platform/Win32ProcessRunnerTest.cpp
    )
endif()

set(TEST_UI_WIDGETS_SOURCES
    unit/ui/AboutUpdateViewTest.cpp
    unit/ui/AnalyzerLinkCoordinatorTest.cpp
    unit/ui/AppIconsTest.cpp
    unit/ui/ByteMonitorWidgetTest.cpp
    unit/ui/ConnectionWidgetsTest.cpp
    unit/ui/FrameDecodedTableViewTest.cpp
    unit/ui/GenericInputWidgetTest.cpp
    unit/ui/I18nWidgetTest.cpp
    unit/ui/NavigationControllerTest.cpp
    unit/ui/NetworkPageTest.cpp
    unit/ui/SerialPageTest.cpp
    unit/ui/ServerClientPanelTest.cpp
    unit/ui/SettingsPageTest.cpp
    unit/ui/SettingsSectionWidgetsTest.cpp
    unit/ui/Ieee754ConverterTest.cpp
    unit/ui/ModbusFrameBuilderWidgetTest.cpp
    unit/ui/widgets/TelemetryTableModelTest.cpp
    unit/ui/widgets/ModbusTelemetryWidgetTest.cpp
    unit/ui/widgets/ModbusWorkbenchWidgetTest.cpp
)

set(TEST_INTEGRATION_SOURCES
    integration/session/ClientIntegrationTest.cpp
    integration/session/TcpFirstConnectIntegrationTest.cpp
)

set(TEST_MODBUS_FUZZ_SOURCES
    unit/modbus/fuzz/ModbusParsingFuzzTest.cpp
)

# ---------------------------------------------------------------------------
# Shared test objects — compiled once, linked into multiple test targets.
# These 4 files were previously compiled multiple times across separate
# test binaries. The OBJECT library compiles them once; targets link the
# objects via test_modbus_common_objects in LIBS.
# ---------------------------------------------------------------------------
add_library(test_modbus_common_objects OBJECT
    unit/modbus/factory/ModbusFactoryThreadingTest.cpp
    unit/modbus/session/ModbusClientBoundaryTest.cpp
    unit/modbus/session/FrameExtractorTest.cpp
    unit/modbus/transport/TransportTest.cpp
)
target_include_directories(test_modbus_common_objects PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/infra
    ${PROJECT_SOURCE_DIR}/core
)
# Qt6::Test must be PUBLIC: this OBJECT library's objects are linked into
# test_core_logic, which needs the Qt6Test symbols (QSignalSpy etc.) pulled
# in by ModbusClientBoundaryTest; a PRIVATE dependency would not propagate.
target_link_libraries(test_modbus_common_objects PUBLIC core GTest::gtest GTest::gmock Qt6::Test)
if(MSVC)
    target_compile_options(test_modbus_common_objects PRIVATE /utf-8 /EHsc)
endif()
set_property(TARGET test_modbus_common_objects PROPERTY AUTOMOC ON)
add_dependencies(test_modbus_common_objects core infra)

modbus_add_test_target(test_core_logic
    ${CMAKE_CURRENT_SOURCE_DIR}/TestMainCore.cpp
    SOURCES "${TEST_CORE_LOGIC_SOURCES}"
    LIBS core Qt6::Core test_modbus_common_objects
)
add_dependencies(test_core_logic test_modbus_common_objects)

modbus_add_test_target(test_qt_core
    ${CMAKE_CURRENT_SOURCE_DIR}/TestMainCore.cpp
    SOURCES "${TEST_QT_CORE_SOURCES}"
    LIBS core ${MODBUS_UI_WHOLE_ARCHIVE} Qt6::Core
)

modbus_add_test_target(test_ui_widgets
    ${CMAKE_CURRENT_SOURCE_DIR}/TestMainWidgets.cpp
    SOURCES "${TEST_UI_WIDGETS_SOURCES}"
    LIBS core ${MODBUS_UI_WHOLE_ARCHIVE} Qt6::Core Qt6::Widgets
)

modbus_add_test_target(test_integration
    ${CMAKE_CURRENT_SOURCE_DIR}/TestMainCore.cpp
    SOURCES "${TEST_INTEGRATION_SOURCES}"
    LIBS core Qt6::Core
)

# P2-6 evaluation: test_modbus_stability and test_modbus_concurrency targets
# were placeholders for future stability/concurrency test suites. They compiled
# only the shared common objects (same as test_core_logic) with no unique tests,
# wasting build time. Removed; re-add with actual test sources when needed.

modbus_add_test_target(test_modbus_fuzz
    ${CMAKE_CURRENT_SOURCE_DIR}/TestMainCore.cpp
    SOURCES "${TEST_MODBUS_FUZZ_SOURCES}"
    LIBS core Qt6::Core
)

# Instrument production code as well as the test drivers; otherwise the
# coverage switch measures assertions, not the codec being exercised.
if(ENABLE_COVERAGE AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    foreach(target_name IN ITEMS core ui infra infra_platform Modbus-Tools updater test_modbus_common_objects)
        if(TARGET ${target_name})
            modbus_add_coverage(${target_name})
        endif()
    endforeach()
endif()
