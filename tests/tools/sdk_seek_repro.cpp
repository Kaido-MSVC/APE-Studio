// 從 SDK 直接開啟 APE，驗證正常檔案的音框位移可讀。

#include "All.h"
#include "MACLib.h"

#include <cstdio>
#include <memory>

int wmain(int argc, wchar_t* argv[])
{
    if (argc != 2) {
        std::fwprintf(stderr, L"usage: sdk_seek_repro <file.ape>\n");
        return 2;
    }
    int error = APE_ERROR_SUCCESS;
    std::unique_ptr<APE::IAPEDecompress> decoder(CreateIAPEDecompress(argv[1], &error, true, true, false));
    if (!decoder) {
        std::fwprintf(stderr, L"SDK could not open the file (error %d)\n", error);
        return 1;
    }
    const auto frames = decoder->GetInfo(APE::IAPEInfo::APE_INFO_TOTAL_FRAMES);
    std::printf("total frames %lld\n", static_cast<long long>(frames));
    APE::int64 previous = -1;
    for (APE::int64 frame = 0; frame < frames; ++frame) {
        const auto offset = decoder->GetInfo(APE::IAPEInfo::APE_INFO_SEEK_BYTE, frame);
        if (offset <= previous)
            return 1;
        previous = offset;
    }
    return 0;
}
