if(NOT CMAKE_LIBRARY_OUTPUT_DIRECTORY)
  set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endif()

qt_add_dbus_interface(PRESENTER_DBUS_INTERFACE_SOURCES
  "${CMAKE_SOURCE_DIR}/src/org.swiftpoint.Presenter.xml"
  presentercontrolinterface
)

plasma_add_applet(org.swiftpoint.Presenter
  QML_SOURCES
    qml/CompactRepresentation.qml
    qml/main.qml
    qml/FullRepresentation.qml
    qml/NoWheelComboBox.qml
    qml/PresentationSettings.qml
  CPP_SOURCES
    presenterapplet.cc
    presenterapplet.h
    ${PRESENTER_DBUS_INTERFACE_SOURCES}
)

target_include_directories(org.swiftpoint.Presenter
  PRIVATE "${CMAKE_CURRENT_BINARY_DIR}"
)

target_link_libraries(org.swiftpoint.Presenter
  PRIVATE
    Qt6::DBus
    KF6::CoreAddons
    Plasma::Plasma
)
