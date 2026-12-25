// Every call the renderer makes to Direct3D and DXGI.
#include "render/direct3d.h"

#include "core/platform.h"

#include <nvrhi/d3d12.h>
#include <nvrhi/validation.h>

#include <directx/d3d12sdklayers.h>
#include <dxgi1_4.h>
#include <dxgidebug.h>

#include <mutex>
#include <utility>

namespace orrery::render {
namespace {

using nvrhi::RefCountPtr;


// Messages arrive on whichever thread made the call that caused them, so the list has a lock.
std::mutex messagesLock;
std::vector<std::string> messages;


// Adds one message to the list.
void hear(std::string message) {
    std::scoped_lock lock(messagesLock);
    messages.push_back(std::move(message));
}


// Where NVRHI and its validation layer report. A device keeps a pointer to it, so it outlives all.
struct Callback : nvrhi::IMessageCallback {
    void message(nvrhi::MessageSeverity severity, const char* text) override {
        if (severity >= nvrhi::MessageSeverity::Warning) {
            hear(text);
        }
    }
} callback;


// Where Direct3D's debug layer reports.
using Category = D3D12_MESSAGE_CATEGORY;
using Severity = D3D12_MESSAGE_SEVERITY;
void __stdcall heard(Category, Severity severity, D3D12_MESSAGE_ID, LPCSTR text, void*) {
    // The lower the number, the worse.
    if (severity <= D3D12_MESSAGE_SEVERITY_WARNING) {
        hear(text);
    }
}


// Whether an environment variable is set to 1.
bool set(const char* name) {
    char value[2];
    return GetEnvironmentVariableA(name, value, 2) == 1 && value[0] == '1';
}


// Whether the debug layer was asked for, and whether it could be turned on.
struct Debug {
    bool asked = false, on = false;
};


// Turns the debug layer on when it's asked for, once. Everything that makes a device comes through
// here first, as turning it on afterwards takes away the devices there already are.
const Debug& debug() {
    static const Debug debug = [] {
        Debug found{set("ORRERY_GRAPHICS_DEBUG")};

        RefCountPtr<ID3D12Debug> layer;
        if (found.asked && SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&layer)))) {
            layer->EnableDebugLayer();
            found.on = true;
        }

        return found;
    }();

    return debug;
}


// A card, with what it takes to open it. device is empty when Direct3D 12 can't use the card.
struct Card {
    Gpu gpu;
    RefCountPtr<ID3D12Device> device;
};


// Every card Windows lists, each with a device made on it to ask whether it traces rays.
std::vector<Card> cards() {
    UINT flags = debug().on ? DXGI_CREATE_FACTORY_DEBUG : 0;

    std::vector<Card> found;
    RefCountPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory2(flags, IID_PPV_ARGS(&factory)))) {
        return found;
    }

    RefCountPtr<IDXGIAdapter1> adapter;
    for (UINT index = 0; SUCCEEDED(factory->EnumAdapters1(index, &adapter)); index++) {
        DXGI_ADAPTER_DESC1 description{};
        adapter->GetDesc1(&description);

        Card card;
        card.gpu.name = platform::spell(description.Description);
        card.gpu.memory = description.DedicatedVideoMemory;
        card.gpu.software = description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE;

        auto level = D3D_FEATURE_LEVEL_11_0;
        if (SUCCEEDED(D3D12CreateDevice(adapter, level, IID_PPV_ARGS(&card.device)))) {
            // Only the debug layer has this queue to report through.
            RefCountPtr<ID3D12InfoQueue1> reports;
            if (SUCCEEDED(card.device->QueryInterface(IID_PPV_ARGS(&reports)))) {
                DWORD cookie = 0;
                auto every = D3D12_MESSAGE_CALLBACK_FLAG_NONE;
                reports->RegisterMessageCallback(heard, every, nullptr, &cookie);
            }

            // The renderer's rays are ray queries in ordinary shaders, which is tier 1.1.
            D3D12_FEATURE_DATA_D3D12_OPTIONS5 options{};
            auto feature = D3D12_FEATURE_D3D12_OPTIONS5;
            HRESULT answered = card.device->CheckFeatureSupport(feature, &options, sizeof(options));
            auto wanted = D3D12_RAYTRACING_TIER_1_1;
            card.gpu.traces = SUCCEEDED(answered) && options.RaytracingTier >= wanted;
        }

        found.push_back(std::move(card));
    }

    return found;
}


// Reports whatever of Direct3D's and DXGI's is still alive, and takes DXGI's messages.
void reportLiveObjects() {
    RefCountPtr<IDXGIDebug1> dxgi;
    RefCountPtr<IDXGIInfoQueue> reports;
    HRESULT debugger = DXGIGetDebugInterface1(0, IID_PPV_ARGS(&dxgi));
    HRESULT queued = DXGIGetDebugInterface1(0, IID_PPV_ARGS(&reports));
    if (FAILED(debugger) || FAILED(queued)) {
        hear("DXGI's debug interface isn't here, so nothing left alive can be reported.");
        return;
    }

    auto detail = DXGI_DEBUG_RLO_FLAGS(DXGI_DEBUG_RLO_DETAIL | DXGI_DEBUG_RLO_IGNORE_INTERNAL);
    dxgi->ReportLiveObjects(DXGI_DEBUG_ALL, detail);

    UINT64 count = reports->GetNumStoredMessagesAllowedByRetrievalFilters(DXGI_DEBUG_ALL);
    for (UINT64 index = 0; index < count; index++) {
        // A message is a struct with its text behind it, so it's asked for its length first.
        SIZE_T length = 0;
        reports->GetMessage(DXGI_DEBUG_ALL, index, nullptr, &length);

        std::vector<char> bytes(length);
        auto message = reinterpret_cast<DXGI_INFO_QUEUE_MESSAGE*>(bytes.data());
        if (SUCCEEDED(reports->GetMessage(DXGI_DEBUG_ALL, index, message, &length)) &&
            message->Severity <= DXGI_INFO_QUEUE_MESSAGE_SEVERITY_WARNING) {
            hear(message->pDescription);
        }
    }

    reports->ClearStoredMessages(DXGI_DEBUG_ALL);
}

} // namespace


// Every card here, the software one included.
std::vector<Gpu> gpus() {
    std::vector<Gpu> listed;
    for (auto& card : cards()) {
        listed.push_back(std::move(card.gpu));
    }

    return listed;
}


// A real card comes ahead of the software one, and then the one with more memory wins.
std::optional<size_t> direct3d::choose(std::span<const Gpu> cards, bool software) {
    software = software || set("ORRERY_SOFTWARE");
    auto rank = [](const Gpu& card) { return std::pair(!card.software, card.memory); };

    std::optional<size_t> best;
    for (size_t index = 0; index < cards.size(); index++) {
        const Gpu& card = cards[index];
        if (!card.traces || (card.software && !software)) {
            continue;
        }

        if (!best || rank(card) > rank(cards[*best])) {
            best = index;
        }
    }

    return best;
}


// Opens the chosen card and puts NVRHI's device on it.
Result<direct3d::Device> direct3d::open(bool software) {
    if (debug().asked && !debug().on) {
        return Error{"notFound", "debug",
                     "ORRERY_GRAPHICS_DEBUG=1 needs Direct3D's debug layer. Add Graphics Tools "
                     "under Windows' optional features.",
                     "", ""};
    }

    auto found = cards();
    std::vector<Gpu> listed;
    for (const auto& card : found) {
        listed.push_back(card.gpu);
    }

    auto chosen = choose(listed, software);
    if (!chosen) {
        return Error{"notFound", "gpu",
                     "No graphics card here traces rays. Orrery needs an RTX 20-series, RX 6000, "
                     "Arc or newer.",
                     "", ""};
    }
    const Card& card = found[*chosen];

    D3D12_COMMAND_QUEUE_DESC direct{};
    RefCountPtr<ID3D12CommandQueue> queue;
    if (FAILED(card.device->CreateCommandQueue(&direct, IID_PPV_ARGS(&queue)))) {
        auto advice = card.gpu.name + " wouldn't open. Restart the program, or update its driver.";
        return Error{"notFound", "gpu", advice, "", ""};
    }

    nvrhi::d3d12::DeviceDesc description;
    description.errorCB = &callback;
    description.pDevice = card.device;
    description.pGraphicsCommandQueue = queue;

    // NVRHI holds its own references to the device and the queue.
    nvrhi::DeviceHandle device = nvrhi::d3d12::createDevice(description);
    if (debug().on) {
        device = nvrhi::validation::createValidationLayer(device);
    }

    auto release = [](nvrhi::IDevice* held) { held->Release(); };
    return Device{card.gpu, {device.Detach(), release}};
}


bool direct3d::listening() { return debug().asked; }


std::vector<std::string> direct3d::said() {
    if (debug().on) {
        reportLiveObjects();
    }

    std::scoped_lock lock(messagesLock);
    return std::exchange(messages, {});
}

} // namespace orrery::render
