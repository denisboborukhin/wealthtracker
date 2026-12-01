cmake_minimum_required(VERSION 3.30)
project(BankViewProbe LANGUAGES CXX)
find_package(Qt6 6.12.1 REQUIRED COMPONENTS Quick QuickControls2 WebView)
qt_standard_project_setup(REQUIRES 6.12.1)
qt_add_executable(view_probe main.cpp)
get_filename_component(wealthtracker_root "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
target_sources(view_probe PRIVATE "${wealthtracker_root}/src/app/webview/BrowserJavaScript.cpp")
target_include_directories(view_probe PRIVATE "${wealthtracker_root}/include")
qt_add_qml_module(view_probe URI ViewProbe QML_FILES Main.qml)
target_link_libraries(view_probe PRIVATE Qt6::Quick Qt6::QuickControls2 Qt6::WebView)
set_target_properties(view_probe PROPERTIES
    QT_ANDROID_PACKAGE_NAME "org.wealthtracker.android.probe"
    QT_ANDROID_APP_NAME "Bank View Rendering Test"
    QT_ANDROID_MIN_SDK_VERSION 28
    QT_ANDROID_TARGET_SDK_VERSION 36
    QT_ANDROID_COMPILE_SDK_VERSION 36
    QT_ANDROID_SDK_BUILD_TOOLS_REVISION "36.0.0"
)
