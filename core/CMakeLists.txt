add_library(core STATIC)

target_sources(core PRIVATE
    Config.h
    # modbus base
    modbus/base/ModbusTypes.h
    modbus/base/ModbusFunctionTraits.h
    modbus/base/ModbusFrame.h
    modbus/base/ModbusConfig.h
    modbus/base/ModbusEndianCodec.h
    modbus/base/ModbusByteOrder.h
    modbus/base/ModbusProtocolChecks.h
    modbus/base/ModbusProtocolChecks.cpp
    modbus/base/ModbusCrc.h
    modbus/base/ModbusLrc.h
    modbus/base/ModbusPduBuilder.h
    modbus/base/ModbusPduBuilder.cpp
    modbus/base/ModbusRawFrame.h
    modbus/base/ModbusRawFrame.cpp
    modbus/base/ModbusAduBuilder.h
    modbus/base/ModbusAduBuilder.cpp
    modbus/base/ModbusDataCodec.h
    modbus/base/ModbusDataCodec.cpp
    modbus/base/ModbusAddressRange.h
    modbus/base/ModbusAddressMapping.h
    modbus/base/ModbusAddressMapping.cpp
    modbus/base/RegisterValueDecoder.h
    modbus/base/RegisterValueDecoder.cpp
    modbus/base/RegisterDataType.h
    # modbus transport
    modbus/transport/ITransport.h
    modbus/transport/ModbusSerialTransport.h
    modbus/transport/ModbusSerialTransport.cpp
    modbus/transport/ModbusTcpTransport.h
    modbus/transport/ModbusTcpTransport.cpp
    # modbus session
    modbus/session/SessionTypes.h
    modbus/session/ModbusClient.h
    modbus/session/ModbusClient.cpp
    modbus/session/RequestValidator.h
    modbus/session/RequestValidator.cpp
    modbus/session/FrameExtractor.h
    modbus/session/FrameExtractor.cpp
    modbus/session/RetryStrategy.h
    modbus/session/RetryStrategy.cpp
    modbus/session/StateMachineBase.h
    modbus/session/ConnectionStateMachine.h
    modbus/session/RequestStateMachine.h
    modbus/session/ConnectionManager.h
    modbus/session/ConnectionManager.cpp
    modbus/session/RequestExecutor.h
    modbus/session/RequestExecutor.cpp
    # modbus dispatch
    modbus/dispatch/ModbusWorker.h
    modbus/dispatch/ModbusWorker.cpp
    # modbus factory
    modbus/factory/ModbusFactory.h
    modbus/factory/ModbusFactory.cpp
    # modbus parser
    modbus/parser/ModbusFrameParser.h
    modbus/parser/ModbusFrameParser.cpp
    modbus/parser/FrameParseWorker.h
    modbus/parser/FrameParseWorker.cpp
    # analyzer common & exporter
    analyzer/AnalyzerCommon.h
    analyzer/AnalyzerExporter.h
    analyzer/AnalyzerExporter.cpp
    analyzer/FrameBuilderModel.h
    analyzer/FrameBuilderModel.cpp
    analyzer/FrameProjection.h
    analyzer/FrameProjection.cpp
    analyzer/Ieee754ConverterModel.h
    analyzer/Ieee754ConverterModel.cpp
    analyzer/ValueFormatter.h
    analyzer/ValueFormatter.cpp
    update/PlatformReleaseAssetStrategy.h
    update/PlatformReleaseAssetStrategy.cpp
    update/PlatformUpdateInstallStrategy.h
    update/PlatformUpdateInstallStrategy.cpp
    update/UpdaterIntegrity.h
    update/UpdaterIntegrity.cpp
    update/UpdateChecker.h
    update/UpdateChecker.cpp
    update/UpdateCommandTemplate.h
    update/UpdateCommandTemplate.cpp
    update/UpdateManager.h
    update/UpdateManager.cpp
    update/ReleaseParser.h
    update/ReleaseParser.cpp
    polling/PollingStrategy.h
    polling/PollingStrategy.cpp
    common/Result.h
    common/AtomicFileWriter.h
    common/ByteCodec.h
    common/ByteCodec.cpp
    common/HexFormat.h
    common/HexFormat.cpp
    common/TrContext.h
    common/LogDedupe.h
    common/ThreadGuard.h
    common/SettingsKeys.h
    common/SettingsController.h
    common/SettingsController.cpp
    common/TrafficStats.h
)

target_link_libraries(core PUBLIC
    Qt6::Core
    Qt6::Concurrent
    Qt6::Network
    Qt6::SerialPort
    infra
    spdlog::spdlog
)

target_include_directories(core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

if(MODBUS_TOOLS_ENABLE_PCH AND COMMAND target_precompile_headers)
    target_precompile_headers(core PRIVATE
        <QtCore/QObject>
        <QtCore/QByteArray>
        <QtCore/QString>
        <QtCore/QDateTime>
        <QtCore/QVector>
        <QtCore/QMutex>
        <QtCore/QSharedPointer>
        <QtNetwork/QTcpSocket>
        <QtNetwork/QHostAddress>
        <QtNetwork/QUdpSocket>
        <QtNetwork/QTcpServer>
        <QtSerialPort/QSerialPort>
        <spdlog/spdlog.h>
        <vector>
        <string>
        <memory>
    )
endif()

set_property(TARGET core PROPERTY AUTOMOC ON)
