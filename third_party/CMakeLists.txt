# Monkey's Audio SDK 13.61（MAC_1361_SDK.zip）
#
# SDK 根目錄附的 CMakeLists.txt 是 GCC/Clang 取向（-Wall -Wextra、-municode、-Wl,...），
# 無法直接用於 MSVC，因此這裡依 SDK 內附的
# "Source/Projects/Visual Studio - 2022/MACLib/MACLib.vcxproj" 的原始檔清單與
# 前置處理器定義，自行編譯 MACLib 靜態函式庫。APL、CAF 相容性修正列於 P1 驗收報告。

set(MAC_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/MAC_SDK")
set(MAC_SRC "${MAC_SDK_DIR}/Source")

# 與 MACLib.vcxproj 的 <ClCompile> 清單一致
set(MACLIB_SOURCES
    MACLib/APECompress.cpp
    MACLib/APECompressCore.cpp
    MACLib/APECompressCreate.cpp
    MACLib/APEDecompress.cpp
    MACLib/APEDecompressCore.cpp
    MACLib/APEHeader.cpp
    MACLib/APEInfo.cpp
    MACLib/APELink.cpp
    MACLib/APETag.cpp
    MACLib/BitArray.cpp
    MACLib/FloatTransform.cpp
    MACLib/Interim.cpp
    MACLib/MACLib.cpp
    MACLib/MACProgressHelper.cpp
    MACLib/MD5.cpp
    MACLib/NewPredictor.cpp
    MACLib/NNFilter.cpp
    MACLib/NNFilterAltiVec.cpp
    MACLib/NNFilterAVX2.cpp
    MACLib/NNFilterAVX512.cpp
    MACLib/NNFilterGeneric.cpp
    MACLib/NNFilterNeon.cpp
    MACLib/NNFilterRVV.cpp
    MACLib/NNFilterSSE2.cpp
    MACLib/NNFilterSSE4.1.cpp
    MACLib/Prepare.cpp
    MACLib/UnBitArray.cpp
    MACLib/UnBitArrayBase.cpp
    MACLib/WAVInputSource.cpp
    MACLib/Old/AntiPredictorExtraHighOld.cpp
    MACLib/Old/AntiPredictorFastOld.cpp
    MACLib/Old/AntiPredictorHighOld.cpp
    MACLib/Old/AntiPredictorNormalOld.cpp
    MACLib/Old/AntiPredictorOld.cpp
    MACLib/Old/APEDecompressCoreOld.cpp
    MACLib/Old/APEDecompressOld.cpp
    MACLib/Old/NewPredictorOld.cpp
    MACLib/Old/UnBitArrayOld.cpp
    MACLib/Old/UnMACOld.cpp
    Shared/BufferIO.cpp
    Shared/CharacterHelper.cpp
    Shared/CircleBuffer.cpp
    Shared/CPUFeatures.cpp
    Shared/CRC.cpp
    Shared/GlobalFunctions.cpp
    Shared/MemoryIO.cpp
    Shared/Semaphore.cpp
    Shared/StdLibFileIO.cpp
    Shared/Thread.cpp
    Shared/WholeFileIO.cpp
    Shared/WinFileIO.cpp
)
list(TRANSFORM MACLIB_SOURCES PREPEND "${MAC_SRC}/")

# GUI 用 /MD、CLI 用 /MT（規格 2.2），因此建置兩種 runtime 變體；原始檔與定義完全相同。
function(ape_add_maclib target runtime)
    add_library(${target} STATIC ${MACLIB_SOURCES})
    # 第三方程式碼：警告等級降為 /W3 以免淹沒自有程式碼的警告
    target_include_directories(${target} SYSTEM PUBLIC
        "${MAC_SRC}/MACLib"
        "${MAC_SRC}/Shared")
    target_compile_definitions(${target} PUBLIC
        PLATFORM_WINDOWS WIN32 UNICODE _UNICODE)
    target_compile_options(${target} PRIVATE /W3 /Zc:__cplusplus /utf-8)
    target_compile_options(${target} INTERFACE /Zc:__cplusplus)
    set_target_properties(${target} PROPERTIES MSVC_RUNTIME_LIBRARY "${runtime}")
endfunction()

ape_add_maclib(MACLib "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
ape_add_maclib(MACLib-static "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_library(MAC::MACLib ALIAS MACLib)
add_library(MAC::MACLib-static ALIAS MACLib-static)

# 官方 Console（MAC.exe）原始碼，只作為 PCM 比對的參考工具，不放入發布資料夾
if(APE_STUDIO_BUILD_TESTS)
    add_executable(mac_reference "${MAC_SRC}/Console/Console.cpp")
    target_link_libraries(mac_reference PRIVATE MAC::MACLib)
    target_compile_definitions(mac_reference PRIVATE _CONSOLE)
    target_compile_options(mac_reference PRIVATE /W3 /utf-8)
    set_target_properties(mac_reference PROPERTIES
        OUTPUT_NAME MAC
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/reference")
endif()
