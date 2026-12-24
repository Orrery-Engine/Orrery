#include "timing.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <dxgi1_4.h>
#include <stdexcept>
#include <vector>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;
using Clock = std::chrono::steady_clock;

// Enough for the 99th of 100 to have a dozen frames above it.
static constexpr size_t enough = 1200;
// Seconds thrown away at the start, while fonts and textures are made and the card comes up to speed.
static constexpr double warming = 1;

static ComPtr<ID3D11Device> device;
static ComPtr<ID3D11DeviceContext> context;
static ComPtr<ID3D11Query> steady, first, last;
static std::vector<double> processor, card;
static Clock::time_point started, frame;

static void check(HRESULT code) {
    if (FAILED(code)) throw std::runtime_error("The graphics card couldn't be timed.");
}

void timing::load(ID3D11Device* from) {
    device = from;
    device->GetImmediateContext(&context);
    D3D11_QUERY_DESC about{D3D11_QUERY_TIMESTAMP_DISJOINT, 0};
    check(device->CreateQuery(&about, &steady));
    about.Query = D3D11_QUERY_TIMESTAMP;
    check(device->CreateQuery(&about, &first));
    check(device->CreateQuery(&about, &last));
}

void timing::begin() {
    if (started == Clock::time_point{}) started = Clock::now();
    context->Begin(steady.Get());
    context->End(first.Get());
    frame = Clock::now();
}

// Waits for the card to answer. The frame's times have been taken by then, so the wait is in neither.
template <class Answer> static Answer answer(ID3D11Query* query) {
    Answer said{};
    HRESULT code;
    while ((code = context->GetData(query, &said, sizeof said, 0)) == S_FALSE) {}
    check(code);
    return said;
}

bool timing::end(bool counted) {
    double spent = std::chrono::duration<double, std::milli>(Clock::now() - frame).count();
    context->End(last.Get());
    context->End(steady.Get());
    auto clock = answer<D3D11_QUERY_DATA_TIMESTAMP_DISJOINT>(steady.Get());
    auto from = answer<UINT64>(first.Get()), to = answer<UINT64>(last.Get());
    // A disjoint frame is one the card's clock changed speed in, so its ticks can't be turned into time.
    if (counted && !clock.Disjoint && std::chrono::duration<double>(Clock::now() - started).count() >= warming) {
        processor.push_back(spent);
        card.push_back(1000.0 * (to - from) / clock.Frequency);
    }
    return processor.size() >= enough;
}

void timing::report() {
    if (processor.empty()) return;
    auto say = [](const char* what, std::vector<double>& times) {
        std::sort(times.begin(), times.end());
        std::printf("%s %.3f ms middle, %.3f ms 99th. ", what, times[times.size() / 2], times[(times.size() * 99 + 99) / 100 - 1]);
    };
    std::printf("%zu frames. ", processor.size());
    say("Processor", processor);
    say("Card", card);

    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIAdapter3> memory;
    check(device.As(&dxgi));
    check(dxgi->GetAdapter(&adapter));
    check(adapter.As(&memory));
    DXGI_ADAPTER_DESC about;
    DXGI_QUERY_VIDEO_MEMORY_INFO own, shared;
    check(adapter->GetDesc(&about));
    check(memory->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &own));
    check(memory->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL, &shared));
    std::printf("%ls, holding %.1f MB of its own memory and %.1f MB shared.\n", about.Description, own.CurrentUsage / 1048576.0, shared.CurrentUsage / 1048576.0);
}
