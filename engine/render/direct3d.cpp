// Every call the renderer makes to Direct3D and DXGI.
#include "render/direct3d.h"

#include "core/platform.h"
#include "render/device.h"

#include <nvrhi/d3d12.h>
#include <nvrhi/validation.h>

#include <d3dkmthk.h>
#include <directx/d3d12sdklayers.h>
#include <dxgi1_4.h>
#include <dxgidebug.h>

#include <algorithm>
#include <atomic>
#include <mutex>
#include <utility>

namespace orrery::render {
namespace {

using nvrhi::RefCountPtr;


// The vendor and device numbers of Microsoft's own renderer, which draws in software. DXGI's
// software flag isn't enough to tell it by, as a machine with no working display driver can list
// it without the flag.
constexpr UINT microsoft = 0x1414;
constexpr UINT basicRender = 0x8c;


// The waitable object is how a Direct3D 12 program says how many frames may queue, and hears when
// there's room for another. Every ResizeBuffers has to be given the same flags.
constexpr UINT swapFlags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;

// Milliseconds present waits for the screen before it goes on without it, so that a screen that
// has stopped refreshing can't stop the program.
constexpr DWORD longestWait = 1000;

// Refreshes a second for a screen that won't say.
constexpr DWORD usualRate = 60;


// How many swap chains there are.
std::atomic<int> chainCount = 0;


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


// A card, with what it takes to open it. device stays empty until the card is asked whether it
// traces rays, and after that when Direct3D 12 can't use it.
struct Card {
    Gpu gpu;
    RefCountPtr<IDXGIAdapter1> adapter;
    RefCountPtr<ID3D12Device> device;
};


// Whether the entry is a display with no renderer of its own, such as a remote desktop's virtual
// screen. Windows lists one under the name and numbers of the card that draws for it, and that
// card has its own entry too. Two real cards of one model are two entries without this.
bool displayOnly(LUID luid) {
    D3DKMT_OPENADAPTERFROMLUID opened{};
    opened.AdapterLuid = luid;
    if (D3DKMTOpenAdapterFromLuid(&opened) < 0) {
        return false;
    }

    D3DKMT_ADAPTERTYPE type{};
    D3DKMT_QUERYADAPTERINFO query{};
    query.hAdapter = opened.hAdapter;
    query.Type = KMTQAITYPE_ADAPTERTYPE;
    query.pPrivateDriverData = &type;
    query.PrivateDriverDataSize = sizeof(type);
    bool answered = D3DKMTQueryAdapterInfo(&query) >= 0;

    D3DKMT_CLOSEADAPTER done{opened.hAdapter};
    D3DKMTCloseAdapter(&done);

    return answered && type.IndirectDisplayDevice && !type.RenderSupported;
}


// Seconds a show takes up on the screen the window is on, or on most of. It's asked at every show,
// at under a tenth of a millisecond, as a window can be moved and a screen's rate changed.
double period(HWND window) {
    MONITORINFOEXW screen{};
    screen.cbSize = sizeof(screen);
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &screen);

    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    EnumDisplaySettingsW(screen.szDevice, ENUM_CURRENT_SETTINGS, &mode);

    // It's still 0 when the call failed, and 1 means that the driver hasn't said.
    DWORD rate = mode.dmDisplayFrequency > 1 ? mode.dmDisplayFrequency : usualRate;

    // One more than the rate, as Windows gives 59.94 as 59. Held to a rate below the screen's own,
    // a loop would miss a refresh every second.
    return 1.0 / (rate + 1);
}


// Every card Windows lists, once each, with none of them asked about rays yet.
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
        if (displayOnly(description.AdapterLuid)) {
            continue;
        }

        Card card;
        card.gpu.name = platform::spell(description.Description);
        card.gpu.memory = description.DedicatedVideoMemory;
        bool flagged = description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE;
        bool basic = description.VendorId == microsoft && description.DeviceId == basicRender;
        card.gpu.software = flagged || basic;
        card.adapter = adapter;
        found.push_back(std::move(card));
    }

    return found;
}


// Makes a device on the card and asks it whether it traces rays.
void ask(Card& card) {
    auto level = D3D_FEATURE_LEVEL_11_0;
    if (FAILED(D3D12CreateDevice(card.adapter, level, IID_PPV_ARGS(&card.device)))) {
        return;
    }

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

// The one place that says what a card that has gone is told as.
Error gone() {
    const char* advice = "The graphics card was reset or taken away. Start this again.";
    return {"notFound", "gpu", advice, "", ""};
}

} // namespace


// The swap chains. DXGI may send the window's thread a message from these calls and wait for the
// answer. SDL's thread gives it, as that thread never waits on ours.

struct direct3d::Chain {
    RefCountPtr<IDXGISwapChain3> swap;
    RefCountPtr<ID3D12CommandQueue> queue;
    RefCountPtr<ID3D12Fence> passed; // signalled after whatever the queue holds
    HANDLE reached = nullptr;        // the event passed sets
    UINT64 count = 0;
    HANDLE room = nullptr;  // signalled when the chain can take another frame
    HANDLE timer = nullptr; // signalled when the last show's time is up
    double slot = 0;        // the last show's, in platform::now's seconds

    Chain() { chainCount++; }

    ~Chain() {
        if (timer) {
            CloseHandle(timer);
        }
        if (room) {
            CloseHandle(room);
        }
        if (reached) {
            CloseHandle(reached);
        }
        chainCount--;
    }
};


// Makes a flip model swap chain on NVRHI's queue, with room for one frame in line.
Result<std::shared_ptr<direct3d::Chain>> direct3d::chain(nvrhi::IDevice& device, // for its queue
                                                         void* window, int width, int height) {
    Error refused{"notFound", "window",
                  "The graphics card couldn't draw into this window. Restart the program, or "
                  "update its driver.",
                  "", ""};

    UINT flags = debug().on ? DXGI_CREATE_FACTORY_DEBUG : 0;
    RefCountPtr<IDXGIFactory2> factory;
    if (FAILED(CreateDXGIFactory2(flags, IID_PPV_ARGS(&factory)))) {
        return refused;
    }

    // A buffer is in the format of an eye's picture, so that putting one in the other is a copy.
    // Nothing is scaled: while a window and its buffers differ in size, the picture stays as it is
    // at the top left.
    DXGI_SWAP_CHAIN_DESC1 description{};
    description.Width = UINT(width);
    description.Height = UINT(height);
    description.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    description.SampleDesc.Count = 1;
    description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    description.BufferCount = UINT(swapBuffers);
    description.Scaling = DXGI_SCALING_NONE;
    description.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    description.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    description.Flags = swapFlags;

    ID3D12CommandQueue* queue = device.getNativeObject(nvrhi::ObjectTypes::D3D12_CommandQueue);
    ID3D12Device* card = device.getNativeObject(nvrhi::ObjectTypes::D3D12_Device);
    auto handle = static_cast<HWND>(window);
    RefCountPtr<IDXGISwapChain1> first;
    auto made = std::make_shared<Chain>();
    made->queue = queue;
    made->reached = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    // An ordinary timer is late by up to 15 ms, which is several refreshes of a fast screen.
    DWORD precise = CREATE_WAITABLE_TIMER_HIGH_RESOLUTION;
    DWORD access = TIMER_MODIFY_STATE | SYNCHRONIZE;
    made->timer = CreateWaitableTimerExW(nullptr, nullptr, precise, access);
    if (FAILED(card->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&made->passed)))) {
        return refused;
    }
    if (FAILED(factory->CreateSwapChainForHwnd(queue, handle, &description, // windowed
                                               nullptr, nullptr, &first)) ||
        FAILED(first->QueryInterface(IID_PPV_ARGS(&made->swap)))) {
        return refused;
    }

    // Or DXGI takes the window full screen on Alt+Enter, behind the program's back.
    factory->MakeWindowAssociation(handle, DXGI_MWA_NO_ALT_ENTER);

    // One frame in line, not DXGI's three, so that what somebody drags is seen a refresh later.
    // The object starts signalled, and that's taken here so that the first present waits like the
    // rest.
    made->swap->SetMaximumFrameLatency(1);
    made->room = made->swap->GetFrameLatencyWaitableObject();
    WaitForSingleObject(made->room, longestWait);

    return made;
}


// A present is work on the queue that comes after NVRHI's last fence, so waitForIdle returns with
// a buffer still in use. This signals behind it. An event that's already due is set at once.
void direct3d::finish(Chain& chain) {
    chain.queue->Signal(chain.passed, ++chain.count);
    if (SUCCEEDED(chain.passed->SetEventOnCompletion(chain.count, chain.reached))) {
        WaitForSingleObject(chain.reached, INFINITE);
    }
}


// The swap chain keeps its own reference, so none is handed over.
void* direct3d::buffer(Chain& chain, int index) {
    RefCountPtr<ID3D12Resource> found;
    chain.swap->GetBuffer(UINT(index), IID_PPV_ARGS(&found));
    return found.Get();
}


int direct3d::current(const Chain& chain) { return int(chain.swap->GetCurrentBackBufferIndex()); }


bool direct3d::resize(Chain& chain, int width, int height) {
    UINT buffers = UINT(swapBuffers);

    return SUCCEEDED(chain.swap->ResizeBuffers(buffers, UINT(width), UINT(height), // pixels
                                               DXGI_FORMAT_UNKNOWN, swapFlags));
}


double direct3d::slot(double last, double period, double now) {
    double next = last + period;
    double earliest = now - period;

    return std::max(next, earliest);
}


// Present and the wait for room keep time with the screen on most machines. A driver told to leave
// vertical sync off lets both through at once, so each show is held to a slot as well. The slot is
// kept by a timer, as WaitForVBlank has no limit and two windows would each wait a refresh.
bool direct3d::present(Chain& chain) {
    if (FAILED(chain.swap->Present(1, 0))) {
        return false;
    }

    WaitForSingleObject(chain.room, longestWait);

    HWND window = nullptr;
    chain.swap->GetHwnd(&window);
    chain.slot = slot(chain.slot, period(window), platform::now());

    // Below zero is a time from now, in units of 100 nanoseconds.
    LARGE_INTEGER due{};
    due.QuadPart = LONGLONG((platform::now() - chain.slot) * 1e7);
    if (due.QuadPart < 0 && SetWaitableTimer(chain.timer, &due, 0, nullptr, nullptr, FALSE)) {
        WaitForSingleObject(chain.timer, longestWait);
    }

    return true;
}


std::optional<Error> direct3d::removed(nvrhi::IDevice& device) {
    ID3D12Device* card = device.getNativeObject(nvrhi::ObjectTypes::D3D12_Device);
    if (SUCCEEDED(card->GetDeviceRemovedReason())) {
        return std::nullopt;
    }

    return gone();
}


void direct3d::lose(Renderer& renderer) {
    // The software card is threads in this program. Direct3D calls a removed card's work finished
    // while they're still at it, and they go on writing into whatever is freed next. A real card
    // has stopped by then, so it's taken in the middle of its work, which is worth testing.
    if (renderer.gpu().software) {
        device(renderer).waitForIdle();
    }

    ID3D12Device* card = device(renderer).getNativeObject(nvrhi::ObjectTypes::D3D12_Device);

    // Every card that traces rays has this interface.
    RefCountPtr<ID3D12Device5> testable;
    if (SUCCEEDED(card->QueryInterface(IID_PPV_ARGS(&testable)))) {
        testable->RemoveDevice();
    }
}


bool direct3d::alive(void* window) { return IsWindow(static_cast<HWND>(window)); }


int direct3d::chains() { return chainCount; }


// Every card here, the software one included.
std::vector<Gpu> gpus() {
    std::vector<Gpu> listed;
    for (auto& card : cards()) {
        ask(card);
        listed.push_back(std::move(card.gpu));
    }

    return listed;
}


// Goes down the cards from the best, asking each whether it traces rays, and stops at the first
// that does. A real card comes ahead of the software one, and then more memory ahead of less.
Result<size_t> direct3d::choose(std::span<const Gpu> cards, bool software, Traces traces) {
    software = software || set("ORRERY_SOFTWARE");

    std::vector<size_t> order;
    for (size_t index = 0; index < cards.size(); index++) {
        if (software || !cards[index].software) {
            order.push_back(index);
        }
    }

    auto rank = [](const Gpu& card) { return std::pair(!card.software, card.memory); };
    auto better = [&](size_t one, size_t other) { return rank(cards[one]) > rank(cards[other]); };
    std::ranges::stable_sort(order, better);

    for (size_t index : order) {
        if (traces(index)) {
            return index;
        }
    }

    return Error{"notFound", "gpu",
                 "No graphics card here traces rays. Orrery needs an RTX 20-series, RX 6000, "
                 "Arc or newer.",
                 "", ""};
}


// ORRERY_SHADERS is asked for, and the program's own path, in wide letters, as a folder's name can
// hold ones that the narrow calls lose.
std::filesystem::path direct3d::shaders() {
    // Asked for its length first, which is nothing when it isn't set.
    std::wstring named(GetEnvironmentVariableW(L"ORRERY_SHADERS", nullptr, 0), L'\0');
    if (!named.empty()) {
        auto size = DWORD(named.size());
        named.resize(GetEnvironmentVariableW(L"ORRERY_SHADERS", named.data(), size));
        return named;
    }

    // A path that fills the buffer was cut short, and can be far longer than MAX_PATH.
    std::wstring program(MAX_PATH, L'\0');
    DWORD length = GetModuleFileNameW(nullptr, program.data(), DWORD(program.size()));
    while (length == program.size()) {
        program.resize(program.size() * 2);
        length = GetModuleFileNameW(nullptr, program.data(), DWORD(program.size()));
    }
    program.resize(length);

    return std::filesystem::path(program).parent_path() / "shaders";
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

    // Only the cards it gets to have a device made on them, which is what takes the time.
    auto chosen = choose(listed, software, [&](size_t index) {
        ask(found[index]);
        return found[index].gpu.traces;
    });
    if (!chosen.ok()) {
        return chosen.error();
    }
    const Card& card = found[chosen.value()];

    // It can go between being asked about rays and being opened.
    if (FAILED(card.device->GetDeviceRemovedReason())) {
        return gone();
    }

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
