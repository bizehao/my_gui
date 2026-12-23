cmake_minimum_required(VERSION 4.2.3)

project(my_gui VERSION 0.1.0 LANGUAGES CXX RC)

if(NOT MSVC)
    message(FATAL_ERROR "my_gui 依赖 C++/WinRT，仅支持 MSVC 工具链")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

find_path(WTL_INCLUDE_DIR
    NAMES atlapp.h
    DOC "WTL include directory, contains atlapp.h"
)

find_package(yoga CONFIG REQUIRED)

if(NOT WTL_INCLUDE_DIR)
    message(FATAL_ERROR "Can NOT find atlapp.h, please set WTL root path manually!")
endif()

#========================== C++/WinRT 头文件（Windows SDK 自带）
if(CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION)
    set(GUI_WINDOWS_SDK_VERSION "${CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION}")
else()
    set(GUI_WINDOWS_SDK_VERSION "" CACHE STRING "Windows SDK 版本")
endif()

if(NOT GUI_WINDOWS_SDK_VERSION)
    file(GLOB _sdk_versions LIST_DIRECTORIES true
        "C:/Program Files (x86)/Windows Kits/10/Include/10.*")
    list(SORT _sdk_versions COMPARE NATURAL ORDER DESCENDING)
    list(GET _sdk_versions 0 _sdk_latest)
    get_filename_component(GUI_WINDOWS_SDK_VERSION "${_sdk_latest}" NAME)
endif()

set(GUI_SDK_INCLUDE
    "C:/Program Files (x86)/Windows Kits/10/Include/${GUI_WINDOWS_SDK_VERSION}")
set(GUI_CPPWINRT_INCLUDE "${GUI_SDK_INCLUDE}/cppwinrt")
if(NOT EXISTS "${GUI_CPPWINRT_INCLUDE}")
    message(FATAL_ERROR "未找到 Windows SDK ${GUI_WINDOWS_SDK_VERSION} 的 C++/WinRT 头文件")
endif()

#================================ 库
# .rct 不是 CMake 认识的资源扩展名，显式标记为 RC 源文件
set_source_files_properties(res/Resource.rct PROPERTIES LANGUAGE RC)


# rttr：反射注册（类 / 属性 / 枚举名字表）与按名查找的底座，见 src/Core/Reflection.cpp。
# 只保留核心库，示例 / 单测 / 基准 / 安装包一律关掉。
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_UNIT_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(BUILD_INSTALLER OFF CACHE BOOL "" FORCE)
add_subdirectory(dep/rttr)

add_library(gui STATIC
    # Core：无依赖的基础类型与控件基类
    src/Core/DependencyObject.cpp
    src/Core/Control.cpp
    src/Core/ContentControl.cpp
    # Window / Dialog 共享的 Composition 渲染宿主（管线 + 帧循环 + 指针分发）
    src/Core/CompositionHost.cpp
    # Rendering：渲染设备
    src/Rendering/D2D.cpp
    src/Rendering/Glass.cpp
    # Animation：附加属性（HoverAnimation 等）
    src/Animation/HoverAnimation.cpp
    # Animation：属性动画（Interpolator / ValueAnimator / ObjectAnimator / AnimatorSet）
    src/Animation/AnimationClock.cpp
    src/Animation/Animator.cpp
    src/Animation/ValueAnimator.cpp
    src/Animation/ObjectAnimator.cpp
    src/Animation/AnimatorSet.cpp
    # Controls：具体控件与容器
    src/Controls/Button.cpp
    src/Controls/GlassControls.cpp
    src/Controls/Card.cpp
    src/Controls/Slider.cpp
    src/Controls/Switch.cpp
    src/Controls/Stepper.cpp
    src/Controls/ColorPicker.cpp
    src/Controls/CalendarView.cpp
    src/Controls/DatePicker.cpp
    src/Controls/TimePicker.cpp
    src/Controls/TabView.cpp
    src/Controls/ScrollView.cpp
    src/Controls/SplitContainer.cpp
    src/Controls/VirtualListView.cpp
    src/Controls/TreeView.cpp
    "src/Core/Panel.cpp"
    src/Controls/TextBlock.cpp
    src/Controls/TextBox.cpp
    src/Controls/ToolTip.cpp
    src/Controls/Popup.cpp
    src/Controls/SelectableControl.cpp
    src/Controls/CheckBox.cpp
    src/Controls/RadioButton.cpp
    src/Controls/Clock.cpp
    src/Controls/D3DView.cpp
    # Shell：应用、窗口、对话框
    "src/Core/App.cpp"
    "src/Core/DebugWindow.cpp"
    "src/Core/Dialog.cpp"
    "src/Core/Window.cpp"
    # Reflection：rttr 注册（标记语言按名实例化控件）
    "src/Core/Reflection.cpp"
    # Markup：运行时标记加载器（WinUI3 XAML 子集）
    "src/Markup/Markup.cpp"
    "src/Markup/XmlParser.cpp"
    # Util：工具
    src/Util/Util.cpp)

# Kit 的两个着色器在构建时编译，控件首次显示时无需动态编译。
find_program(GUI_FXC fxc HINTS "C:/Program Files (x86)/Windows Kits/10/bin/${GUI_WINDOWS_SDK_VERSION}/x64" REQUIRED)
foreach(stage IN ITEMS vs ps)
    string(TOUPPER "${stage}" entry)
    set(header "${CMAKE_CURRENT_BINARY_DIR}/Kit${entry}.h")
    add_custom_command(OUTPUT "${header}"
        COMMAND "${GUI_FXC}" /nologo /T ${stage}_4_0 /E ${entry} /Vn Kit${entry} /Fh "${header}"
                "${CMAKE_CURRENT_SOURCE_DIR}/src/Rendering/Kit.hlsl"
        DEPENDS src/Rendering/Kit.hlsl VERBATIM)
    target_sources(gui PRIVATE "${header}")
endforeach()
target_include_directories(gui PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")

target_include_directories(gui
    PUBLIC  "${CMAKE_CURRENT_SOURCE_DIR}/include"
    SYSTEM  "${GUI_CPPWINRT_INCLUDE}")

target_include_directories(gui PUBLIC ${WTL_INCLUDE_DIRS})

target_compile_options(gui PRIVATE
    /utf-8
    /Zc:__cplusplus
    /bigobj)

target_compile_definitions(gui PUBLIC
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _WIN32_WINNT=0x0A00
    WINVER=0x0A00
    UNICODE
    _UNICODE)

target_link_libraries(gui PUBLIC
    windowsapp user32 version dwmapi yoga::yogacore Imm32 RTTR::Core_Lib
    PRIVATE d3dcompiler)

#================================ 测试程序

function(add_custom_test test_name)
    add_executable(${test_name} ${ARGN})
    target_link_libraries(${test_name} PRIVATE gui)
    target_compile_options(${test_name} PRIVATE /utf-8 /bigobj)
    # DPI 感知：res/app.manifest 通过 Resource.rct 的 RT_MANIFEST 资源嵌入。
    # 关掉链接器自动生成清单，否则会出现两份 RT_MANIFEST（CVT1100 资源重复）。
    target_link_options(${test_name} PRIVATE "/MANIFEST:NO")
endfunction()

# 资源必须编进 exe：静态库中的资源 obj 没有符号被引用时会被链接器丢弃，
# 导致运行时 FindResource 找不到。
add_custom_test("TestApp" WIN32 test/TestApp.cpp res/Resource.rct)
add_custom_test("TestLayout" WIN32 test/TestLayout.cpp res/Resource.rct)
add_custom_test("TestDsl" WIN32 test/TestDsl.cpp res/Resource.rct)
add_custom_test("TestControl" WIN32 test/TestControl.cpp res/Resource.rct)
add_custom_test("TestSlider" WIN32 test/TestSlider.cpp res/Resource.rct)
add_custom_test("TestStepper" WIN32 test/TestStepper.cpp res/Resource.rct)
add_custom_test("TestTextBox" WIN32 test/TestTextBox.cpp res/Resource.rct)
add_custom_test("TestColorPicker" WIN32 test/TestColorPicker.cpp res/Resource.rct)
add_custom_test("TestDateTime" WIN32 test/TestDateTime.cpp res/Resource.rct)
add_custom_test("TestTabView" WIN32 test/TestTabView.cpp res/Resource.rct)
add_custom_test("TestAnimation" WIN32 test/TestAnimation.cpp res/Resource.rct)
add_custom_test("TestList" WIN32 test/TestList.cpp res/Resource.rct)
add_custom_test("TestDirty" WIN32 test/TestDirty.cpp res/Resource.rct)
enable_testing()
add_test(NAME RenderLayoutDirty COMMAND TestDirty --verify)
add_custom_test("TestTreeView" WIN32 test/TestTreeView.cpp res/Resource.rct)
add_custom_test("TestScrollView" WIN32 test/TestScrollView.cpp res/Resource.rct)
add_custom_test("TestSplitContainer" WIN32 test/TestSplitContainer.cpp res/Resource.rct)
add_custom_test("TestGlass" WIN32 test/TestGlass.cpp res/Resource.rct)
add_test(NAME KitGallery COMMAND TestGlass --verify)
add_custom_test("TestKit" test/TestKit.cpp test/KitPixels.cpp res/Resource.rct)
target_include_directories(TestKit PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" src/Rendering)
add_dependencies(TestKit gui)
add_test(NAME KitGlass COMMAND TestKit)
add_custom_test("TestFont" WIN32 test/TestFont.cpp res/Resource.rct)
add_custom_test("TestVisual" WIN32 test/TestVisual.cpp res/Resource.rct)
add_custom_test("TestPerf" WIN32 test/TestPerf.cpp res/Resource.rct)
add_custom_test("TestYogaPlayground" WIN32 test/TestYogaPlayground.cpp res/Resource.rct)
add_custom_test("TestYoga" WIN32 test/TestYoga.cpp res/Resource.rct)
# 标记语言：控制台断言程序（inflate 不需要宿主窗口）
add_custom_test("TestMarkup" test/TestMarkup.cpp)
target_link_options(TestMarkup PRIVATE "/MAP:TestMarkup.map")
add_test(NAME Markup COMMAND TestMarkup)
# 界面描述文件：拷到 exe 旁边，测试里用 LoadFile 从磁盘加载。
# 用独立 target 而不是 POST_BUILD：改 .xml 不触发重链接，POST_BUILD 不会跑。
add_custom_target(TestMarkupAssets ALL
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/res/MarkupSample.xml"
            "$<TARGET_FILE_DIR:TestMarkup>/MarkupSample.xml"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/res/MarkupSample.xml"
    VERBATIM)
add_dependencies(TestMarkup TestMarkupAssets)

# rttr 按名访问的回归程序（真实 gui 静态库 + 真实控件类型）
add_custom_test("TestRttr" test/TestRttr.cpp)

# 依赖属性 / 依赖对象的控制台演示。
# 独立编译运行：只引入 DP/DO 头文件，不链接 gui 库，
# 这样在 gui 其它部分处于迁移中间态时也能直接验证依赖属性系统。
add_executable(TestDependencyProperty
    test/TestDependencyProperty.cpp
    src/Core/DependencyObject.cpp)
target_include_directories(TestDependencyProperty PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_include_directories(TestDependencyProperty SYSTEM PRIVATE "${GUI_CPPWINRT_INCLUDE}")
target_compile_definitions(TestDependencyProperty PRIVATE
    NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00 WINVER=0x0A00 UNICODE _UNICODE)
target_compile_options(TestDependencyProperty PRIVATE /utf-8 /bigobj /Zc:__cplusplus)
# winrt::event 的异常上报路径需要 Windows Runtime 导入库
target_link_libraries(TestDependencyProperty PRIVATE WindowsApp.lib)

add_subdirectory(example)





