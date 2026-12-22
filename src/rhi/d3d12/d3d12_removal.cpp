// rhi/d3d12/d3d12_removal.cpp -- the report of a lost device (DRED: breadcrumbs and page-fault data) and the allocation test hook (see d3d12_removal.h).
#include "rhi/d3d12/d3d12_removal.h"

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace kamata::rhi::d3d12 {
namespace {

std::mutex g_deviceLock;
std::vector<ID3D12Device *> g_devices; // the live devices, the oldest (the frames') first: the texture encoder makes and frees one of its own at every load; raw: a device owns itself, and untrackDevice runs in its destructor before it is released
ID3D12Device *g_reportedFor = nullptr;
std::atomic<bool> g_breadcrumbs{false}; // the auto breadcrumbs were asked for (enableRemovalData); stays on: a later device made without them must not switch them off
std::shared_ptr<const std::string> g_report; // the loss of the device tracked (or of the last one, after it is gone); a new device starts with none
std::atomic<long> g_failAfter{-1};

const char *reasonName(HRESULT hr)
{
    switch (hr)
    {
    case DXGI_ERROR_DEVICE_REMOVED: return "DXGI_ERROR_DEVICE_REMOVED";
    case DXGI_ERROR_DEVICE_HUNG: return "DXGI_ERROR_DEVICE_HUNG (the GPU stopped answering: a timeout)";
    case DXGI_ERROR_DEVICE_RESET: return "DXGI_ERROR_DEVICE_RESET";
    case DXGI_ERROR_DRIVER_INTERNAL_ERROR: return "DXGI_ERROR_DRIVER_INTERNAL_ERROR (the driver failed)";
    case DXGI_ERROR_INVALID_CALL: return "DXGI_ERROR_INVALID_CALL (an invalid call made the device be removed)";
    case E_OUTOFMEMORY: return "E_OUTOFMEMORY (the memory ran out)";
    default: return "an unknown reason";
    }
}

const char *opName(D3D12_AUTO_BREADCRUMB_OP op)
{
    switch (op)
    {
    case D3D12_AUTO_BREADCRUMB_OP_SETMARKER: return "SetMarker";
    case D3D12_AUTO_BREADCRUMB_OP_BEGINEVENT: return "BeginEvent";
    case D3D12_AUTO_BREADCRUMB_OP_ENDEVENT: return "EndEvent";
    case D3D12_AUTO_BREADCRUMB_OP_DRAWINSTANCED: return "DrawInstanced";
    case D3D12_AUTO_BREADCRUMB_OP_DRAWINDEXEDINSTANCED: return "DrawIndexedInstanced";
    case D3D12_AUTO_BREADCRUMB_OP_EXECUTEINDIRECT: return "ExecuteIndirect";
    case D3D12_AUTO_BREADCRUMB_OP_DISPATCH: return "Dispatch";
    case D3D12_AUTO_BREADCRUMB_OP_COPYBUFFERREGION: return "CopyBufferRegion";
    case D3D12_AUTO_BREADCRUMB_OP_COPYTEXTUREREGION: return "CopyTextureRegion";
    case D3D12_AUTO_BREADCRUMB_OP_COPYRESOURCE: return "CopyResource";
    case D3D12_AUTO_BREADCRUMB_OP_COPYTILES: return "CopyTiles";
    case D3D12_AUTO_BREADCRUMB_OP_RESOLVESUBRESOURCE: return "ResolveSubresource";
    case D3D12_AUTO_BREADCRUMB_OP_CLEARRENDERTARGETVIEW: return "ClearRenderTargetView";
    case D3D12_AUTO_BREADCRUMB_OP_CLEARUNORDEREDACCESSVIEW: return "ClearUnorderedAccessView";
    case D3D12_AUTO_BREADCRUMB_OP_CLEARDEPTHSTENCILVIEW: return "ClearDepthStencilView";
    case D3D12_AUTO_BREADCRUMB_OP_RESOURCEBARRIER: return "ResourceBarrier";
    case D3D12_AUTO_BREADCRUMB_OP_EXECUTEBUNDLE: return "ExecuteBundle";
    case D3D12_AUTO_BREADCRUMB_OP_PRESENT: return "Present";
    case D3D12_AUTO_BREADCRUMB_OP_RESOLVEQUERYDATA: return "ResolveQueryData";
    case D3D12_AUTO_BREADCRUMB_OP_BUILDRAYTRACINGACCELERATIONSTRUCTURE: return "BuildRaytracingAccelerationStructure";
    case D3D12_AUTO_BREADCRUMB_OP_COPYRAYTRACINGACCELERATIONSTRUCTURE: return "CopyRaytracingAccelerationStructure";
    case D3D12_AUTO_BREADCRUMB_OP_EMITRAYTRACINGACCELERATIONSTRUCTUREPOSTBUILDINFO: return "EmitRaytracingAccelerationStructurePostbuildInfo";
    case D3D12_AUTO_BREADCRUMB_OP_DISPATCHRAYS: return "DispatchRays";
    default: return nullptr;
    }
}

const char *allocationTypeName(D3D12_DRED_ALLOCATION_TYPE type)
{
    switch (type)
    {
    case D3D12_DRED_ALLOCATION_TYPE_COMMAND_QUEUE: return "command queue";
    case D3D12_DRED_ALLOCATION_TYPE_COMMAND_ALLOCATOR: return "command allocator";
    case D3D12_DRED_ALLOCATION_TYPE_PIPELINE_STATE: return "pipeline state";
    case D3D12_DRED_ALLOCATION_TYPE_COMMAND_LIST: return "command list";
    case D3D12_DRED_ALLOCATION_TYPE_FENCE: return "fence";
    case D3D12_DRED_ALLOCATION_TYPE_DESCRIPTOR_HEAP: return "descriptor heap";
    case D3D12_DRED_ALLOCATION_TYPE_HEAP: return "heap";
    case D3D12_DRED_ALLOCATION_TYPE_RESOURCE: return "resource";
    default: return "object";
    }
}

void add(std::string &out, const char *format, ...)
{
    char line[400];
    va_list args;
    va_start(args, format);
    std::vsnprintf(line, sizeof line, format, args);
    va_end(args);
    out += line;
    out += '\n';
}

// The device a loss is told of: the oldest that says it is lost, else the oldest; null when none is alive.
ID3D12Device *lostDevice()
{
    for (ID3D12Device *device : g_devices)
        if (FAILED(device->GetDeviceRemovedReason()))
            return device;
    return g_devices.empty() ? nullptr : g_devices.front();
}

// What a list that stopped was doing: the scopes (frame passes) open at the operation it stopped at, by their number in the list and, where the system kept it, their name, and the operations up to that one.
void describeHistory(const D3D12_AUTO_BREADCRUMB_NODE1 &node, UINT done, std::string &out)
{
    if (!node.pCommandHistory)
        return;
    const UINT end = std::min(done + 1, node.BreadcrumbCount);
    std::vector<UINT> open; // the operations that opened the scopes still open
    std::vector<UINT> number;
    UINT scopes = 0;
    for (UINT i = 0; i < end; ++i)
    {
        if (node.pCommandHistory[i] == D3D12_AUTO_BREADCRUMB_OP_BEGINEVENT)
        {
            open.push_back(i);
            number.push_back(scopes++);
        }
        else if (node.pCommandHistory[i] == D3D12_AUTO_BREADCRUMB_OP_ENDEVENT && i + 1 < end && !open.empty())
        {
            open.pop_back();
            number.pop_back();
        }
    }
    for (size_t k = 0; k < open.size(); ++k)
    {
        const wchar_t *name = nullptr;
        for (UINT c = 0; node.pBreadcrumbContexts && c < node.BreadcrumbContextsCount; ++c)
            if (node.pBreadcrumbContexts[c].BreadcrumbIndex == open[k])
                name = node.pBreadcrumbContexts[c].pContextString;
        char text[96] = "(no name)";
        if (name)
        {
            size_t n = 0;
            for (; name[n] && n + 1 < sizeof text; ++n)
                text[n] = name[n] < 128 ? static_cast<char>(name[n]) : '?';
            text[n] = 0;
        }
        add(out, "  in scope %u of the list: %s, %u operations into it", number[k], text, done - open[k]);
    }
    constexpr UINT kShownOps = 12;
    for (UINT i = end > kShownOps ? end - kShownOps : 0; i < end; ++i)
    {
        const char *op = opName(node.pCommandHistory[i]);
        add(out, "  operation %u: %s%s", i, op ? op : "(another)", i == done ? "   <- not finished" : "");
    }
}

// The command lists that did not finish (their last breadcrumb is short of their count) and the objects at the address the GPU faulted at.
void describeDred(ID3D12Device *device, std::string &out)
{
    ComPtr<ID3D12DeviceRemovedExtendedData1> dred;
    if (FAILED(device->QueryInterface(IID_PPV_ARGS(&dred))))
    {
        add(out, "DRED: not available on this system");
        return;
    }
    D3D12_DRED_AUTO_BREADCRUMBS_OUTPUT1 breadcrumbs{};
    if (SUCCEEDED(dred->GetAutoBreadcrumbsOutput1(&breadcrumbs)) && breadcrumbs.pHeadAutoBreadcrumbNode)
    {
        int shown = 0;
        for (const D3D12_AUTO_BREADCRUMB_NODE1 *node = breadcrumbs.pHeadAutoBreadcrumbNode; node && shown < 8; node = node->pNext)
        {
            const UINT done = node->pLastBreadcrumbValue ? *node->pLastBreadcrumbValue : 0;
            if (done >= node->BreadcrumbCount)
                continue; // this list ran to its end
            ++shown;
            const char *name = node->pCommandListDebugNameA ? node->pCommandListDebugNameA : "(unnamed)";
            const char *op = node->pCommandHistory && done < node->BreadcrumbCount ? opName(node->pCommandHistory[done]) : nullptr;
            if (op)
                add(out, "DRED breadcrumbs: command list %s stopped at operation %u of %u (%s)", name, done, node->BreadcrumbCount, op);
            else
                add(out, "DRED breadcrumbs: command list %s stopped at operation %u of %u", name, done, node->BreadcrumbCount);
            describeHistory(*node, done, out);
        }
        if (shown == 0)
            add(out, "DRED breadcrumbs: every recorded command list had finished");
    }
    else if (!g_breadcrumbs)
        add(out, "DRED breadcrumbs: off (start with --gpu-crash-report to record the command lists' last operations)");
    else
        add(out, "DRED breadcrumbs: no command list was recorded");
    D3D12_DRED_PAGE_FAULT_OUTPUT fault{};
    if (SUCCEEDED(dred->GetPageFaultAllocationOutput(&fault)) && fault.PageFaultVA)
    {
        add(out, "DRED page fault at GPU address 0x%llX", static_cast<unsigned long long>(fault.PageFaultVA));
        int shown = 0;
        for (const D3D12_DRED_ALLOCATION_NODE *node = fault.pHeadExistingAllocationNode; node && shown < 4; node = node->pNext, ++shown)
            add(out, "  live at that address: %s %s", allocationTypeName(node->AllocationType), node->ObjectNameA ? node->ObjectNameA : "(unnamed)");
        shown = 0;
        for (const D3D12_DRED_ALLOCATION_NODE *node = fault.pHeadRecentFreedAllocationNode; node && shown < 4; node = node->pNext, ++shown)
            add(out, "  freed recently at that address: %s %s", allocationTypeName(node->AllocationType), node->ObjectNameA ? node->ObjectNameA : "(unnamed)");
    }
}

} // namespace

void enableRemovalData(bool breadcrumbs)
{
    if (breadcrumbs)
        g_breadcrumbs = true;
    breadcrumbs = g_breadcrumbs;
    ComPtr<ID3D12DeviceRemovedExtendedDataSettings> settings;
    if (FAILED(D3D12GetDebugInterface(IID_PPV_ARGS(&settings))))
        return;
    settings->SetAutoBreadcrumbsEnablement(breadcrumbs ? D3D12_DRED_ENABLEMENT_FORCED_ON : D3D12_DRED_ENABLEMENT_FORCED_OFF);
    settings->SetPageFaultEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
    ComPtr<ID3D12DeviceRemovedExtendedDataSettings1> contexts; // the scopes' names (an older system has none: the report then gives their numbers alone)
    if (SUCCEEDED(settings.As(&contexts)))
        contexts->SetBreadcrumbContextEnablement(breadcrumbs ? D3D12_DRED_ENABLEMENT_FORCED_ON : D3D12_DRED_ENABLEMENT_FORCED_OFF);
}

bool removalBreadcrumbs() { return g_breadcrumbs.load(std::memory_order_relaxed); }

void trackDevice(ID3D12Device *device)
{
    const std::lock_guard<std::mutex> lock(g_deviceLock);
    g_devices.push_back(device);
    if (!g_reportedFor)
        g_report.reset();
}

void untrackDevice(ID3D12Device *device)
{
    const std::lock_guard<std::mutex> lock(g_deviceLock);
    std::erase(g_devices, device);
    if (g_reportedFor == device)
        g_reportedFor = nullptr;
}

std::shared_ptr<const std::string> noteDeviceLost(HRESULT hr)
{
    const std::lock_guard<std::mutex> lock(g_deviceLock);
    ID3D12Device *const device = lostDevice();
    if (g_report && ((g_reportedFor != nullptr && g_reportedFor == device) || !device))
        return g_report; // this device's loss is in the report already, or there is no device to ask: a weaker report must not replace the one made while the device still existed
    std::string report;
    HRESULT reason = hr;
    if (device)
    {
        const HRESULT asked = device->GetDeviceRemovedReason();
        if (FAILED(asked))
            reason = asked;
    }
    add(report, "the device was lost: %s (0x%08lX)", reasonName(reason), static_cast<unsigned long>(reason));
    if (hr != reason)
        add(report, "the failing call returned %s (0x%08lX)", reasonName(hr), static_cast<unsigned long>(hr));
    if (device)
    {
        describeDred(device, report);
        g_reportedFor = device;
    }
    g_report = std::make_shared<const std::string>(std::move(report));
    return g_report;
}

void checkAllocationHook(const char *what, uint64_t bytes, const char *file, int line)
{
    long left = g_failAfter.load(std::memory_order_relaxed);
    while (left >= 0)
    {
        const long next = left == 0 ? -1 : left - 1; // the hook fires once
        if (g_failAfter.compare_exchange_weak(left, next))
        {
            if (left == 0)
                failAllocation(kOutOfMemory, what, bytes, file, line);
            return;
        }
    }
}

void setAllocationFailure(long afterAllocations) { g_failAfter.store(afterAllocations < 0 ? -1 : afterAllocations); }

namespace {
std::atomic<bool> g_copyLayoutRefused{false};
}
void setCopyLayoutRefusal(bool on) { g_copyLayoutRefused.store(on, std::memory_order_relaxed); }
bool copyLayoutRefused() { return g_copyLayoutRefused.load(std::memory_order_relaxed); }

} // namespace kamata::rhi::d3d12
