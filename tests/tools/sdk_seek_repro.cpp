// SDK 13.50 seek table 越界讀取的最小重現（docs/sdk-issues.md 第 7 項）。只在 ASan 建置中執行。
//
// 用法：sdk_seek_repro <APE 檔>
//   直接呼叫 SDK（不經過 ape-core 的 check_seek_table），依序對每個音框呼叫 GetInfo(APE_INFO_SEEK_BYTE)，
//   與 CAPEDecompress::ScheduleFrameDecode 解碼時的存取相同。seek table 項目數少於音框數時，
//   ASan 會在這裡回報 heap-buffer-overflow；正常檔案則印出每個音框的位置並回傳 0。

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
    long long checksum = 0;
    for (APE::int64 frame = 0; frame < frames; ++frame)
        checksum += decoder->GetInfo(APE::IAPEInfo::APE_INFO_SEEK_BYTE, frame);
    std::printf("sum of seek offsets %lld\n", checksum);
    return 0;
}
