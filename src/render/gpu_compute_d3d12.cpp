// SPDX-License-Identifier: GPL-3.0-only
#include "gpu_compute.h"
#include "gpu_device.h"
#include <algorithm>
#include <cstring>
#include <iostream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

#if defined(_WIN32) && !defined(OPENKAI2_NO_D3D12)
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include "openkai2_gpu_dxil.h"
#endif

namespace openkai2::gpu {
#if !defined(_WIN32) || defined(OPENKAI2_NO_D3D12)
std::unique_ptr<Compute> make_d3d12_compute(std::string &error) {
    error = "this build has no Direct3D 12 support";
    return nullptr;
}
bool d3d12_available() noexcept { return false; }
#else
namespace {
constexpr UINT bindingCount = 9;
constexpr UINT constantsParameter = bindingCount;

template <typename T> struct Com {
    T *pointer = nullptr;
    Com() = default;
    Com(const Com &) = delete;
    Com &operator=(const Com &) = delete;
    ~Com() { reset(); }
    void reset() {
        if (pointer)
            pointer->Release();
        pointer = nullptr;
    }
    T *operator->() const { return pointer; }
    T **put() {
        reset();
        return &pointer;
    }
    explicit operator bool() const { return pointer != nullptr; }
};

void check(HRESULT result, const char *operation) {
    if (FAILED(result)) {
        char code[16];
        std::snprintf(code, sizeof code, "0x%08lx", static_cast<unsigned long>(result));
        throw std::runtime_error(std::string("Direct3D 12 ") + operation + " failed (" + code + ")");
    }
}

using CreateFactory = HRESULT(WINAPI *)(REFIID, void **);

struct Libraries {
    HMODULE d3d12 = nullptr, dxgi = nullptr;
    PFN_D3D12_CREATE_DEVICE createDevice = nullptr;
    PFN_D3D12_SERIALIZE_ROOT_SIGNATURE serializeRootSignature = nullptr;
    CreateFactory createFactory = nullptr;
    bool load() {
        if (createDevice && createFactory)
            return true;
        if (!d3d12)
            d3d12 = LoadLibraryW(L"d3d12.dll");
        if (!dxgi)
            dxgi = LoadLibraryW(L"dxgi.dll");
        if (!d3d12 || !dxgi)
            return false;
        createDevice = reinterpret_cast<PFN_D3D12_CREATE_DEVICE>(reinterpret_cast<void *>(GetProcAddress(d3d12, "D3D12CreateDevice")));
        serializeRootSignature = reinterpret_cast<PFN_D3D12_SERIALIZE_ROOT_SIGNATURE>(
            reinterpret_cast<void *>(GetProcAddress(d3d12, "D3D12SerializeRootSignature")));
        createFactory = reinterpret_cast<CreateFactory>(reinterpret_cast<void *>(GetProcAddress(dxgi, "CreateDXGIFactory1")));
        return createDevice && serializeRootSignature && createFactory;
    }
};
Libraries &libraries() {
    static Libraries value;
    return value;
}

std::string narrow(const wchar_t *text) {
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (bytes <= 1)
        return {};
    std::string out(size_t(bytes - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), bytes, nullptr, nullptr);
    return out;
}

struct Shared {
    Com<IDXGIFactory1> factory;
    Com<ID3D12Device> device;
    Com<ID3D12CommandQueue> queue;
    Com<ID3D12RootSignature> rootSignature;
    Com<ID3D12PipelineState> raster, transfer, hires, seed, resolve;
    std::string description;
    size_t storageWords = 0;

    Shared() {
        if (!libraries().load())
            throw std::runtime_error("Direct3D 12 is not available on this PC");
        check(libraries().createFactory(__uuidof(IDXGIFactory1), reinterpret_cast<void **>(factory.put())), "factory creation");
        choose_device();
        D3D12_COMMAND_QUEUE_DESC queueDesc{};
        queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        check(device->CreateCommandQueue(&queueDesc, __uuidof(ID3D12CommandQueue), reinterpret_cast<void **>(queue.put())),
              "queue creation");
        create_layout();
    }

    void choose_device() {
        Com<IDXGIAdapter1> best;
        DXGI_ADAPTER_DESC1 bestDesc{};
        int bestScore = -1;
        for (UINT index = 0;; ++index) {
            Com<IDXGIAdapter1> adapter;
            if (factory->EnumAdapters1(index, adapter.put()) == DXGI_ERROR_NOT_FOUND)
                break;
            DXGI_ADAPTER_DESC1 desc{};
            if (FAILED(adapter->GetDesc1(&desc)))
                continue;
            Com<ID3D12Device> probe;
            if (FAILED(libraries().createDevice(adapter.pointer, D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device),
                                                reinterpret_cast<void **>(probe.put()))))
                continue;
            D3D12_FEATURE_DATA_SHADER_MODEL model{D3D_SHADER_MODEL_6_0};
            if (FAILED(probe->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &model, sizeof model)) ||
                model.HighestShaderModel < D3D_SHADER_MODEL_6_0)
                continue;
            const bool software = (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0;
            const int score = software ? 0 : desc.DedicatedVideoMemory > (512ull << 20) ? 3 : 2;
            if (score > bestScore || (score == bestScore && desc.DedicatedVideoMemory > bestDesc.DedicatedVideoMemory)) {
                bestScore = score;
                bestDesc = desc;
                best.reset();
                best.pointer = adapter.pointer;
                adapter.pointer = nullptr;
            }
        }
        if (bestScore < 0)
            throw std::runtime_error("no GPU supports Direct3D 12");
        check(libraries().createDevice(best.pointer, D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device),
                                       reinterpret_cast<void **>(device.put())),
              "device creation");
        description = narrow(bestDesc.Description) + " (Direct3D 12)";
        const uint64_t local = bestDesc.DedicatedVideoMemory;
        openkai2::gpu::note_device_memory(local, bestScore == 2);
        const uint64_t limit = std::clamp<uint64_t>(local / 4u, 128ull << 20, 2047ull << 20);
        storageWords = size_t(limit / 4u);
    }

    void make_pipeline(Com<ID3D12PipelineState> &pipeline, const unsigned char *code, size_t size, const char *name) {
        D3D12_COMPUTE_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature = rootSignature.pointer;
        desc.CS.pShaderBytecode = code;
        desc.CS.BytecodeLength = size;
        check(device->CreateComputePipelineState(&desc, __uuidof(ID3D12PipelineState), reinterpret_cast<void **>(pipeline.put())),
              (std::string(name) + " pipeline creation").c_str());
    }

    void create_layout() {
        D3D12_ROOT_PARAMETER parameters[bindingCount + 1]{};
        for (UINT i = 0; i < bindingCount; ++i) {
            parameters[i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
            parameters[i].Descriptor.ShaderRegister = i;
            parameters[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
        }
        parameters[constantsParameter].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        parameters[constantsParameter].Constants.ShaderRegister = 0;
        parameters[constantsParameter].Constants.Num32BitValues = 4;
        parameters[constantsParameter].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
        D3D12_ROOT_SIGNATURE_DESC desc{};
        desc.NumParameters = bindingCount + 1;
        desc.pParameters = parameters;
        Com<ID3DBlob> blob, errors;
        check(libraries().serializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, blob.put(), errors.put()),
              "root signature serialization");
        check(device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), __uuidof(ID3D12RootSignature),
                                          reinterpret_cast<void **>(rootSignature.put())),
              "root signature creation");
        make_pipeline(raster, openkai2_raster_dxil, sizeof openkai2_raster_dxil, "raster");
        make_pipeline(transfer, openkai2_transfer_dxil, sizeof openkai2_transfer_dxil, "transfer");
        make_pipeline(hires, openkai2_hires_dxil, sizeof openkai2_hires_dxil, "hires");
        make_pipeline(seed, openkai2_seed_dxil, sizeof openkai2_seed_dxil, "seed");
        make_pipeline(resolve, openkai2_resolve_dxil, sizeof openkai2_resolve_dxil, "resolve");
    }
};

std::shared_ptr<Shared> acquire_shared() {
    static std::mutex mutex;
    static std::weak_ptr<Shared> cached;
    std::lock_guard lock(mutex);
    if (auto existing = cached.lock())
        return existing;
    auto created = std::make_shared<Shared>();
    cached = created;
    return created;
}

enum class Heap { device, upload, readback };

struct Buffer {
    ID3D12Resource *resource = nullptr;
    uint64_t size = 0;
    void *mapped = nullptr;
    D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_COMMON;
    Heap heap = Heap::device;
};

class D3d12Compute final : public Compute {
  public:
    D3d12Compute() : shared_(acquire_shared()) {
        device_ = shared_->device.pointer;
        queue_ = shared_->queue.pointer;
        try {
            check(device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence), reinterpret_cast<void **>(fence_.put())),
                  "fence creation");
            event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            if (!event_)
                throw std::runtime_error("Direct3D 12 event creation failed");
            for (auto *frame : all_frames()) {
                check(device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, __uuidof(ID3D12CommandAllocator),
                                                      reinterpret_cast<void **>(frame->allocator.put())),
                      "command allocator creation");
                check(device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, frame->allocator.pointer, nullptr,
                                                 __uuidof(ID3D12GraphicsCommandList), reinterpret_cast<void **>(frame->list.put())),
                      "command list creation");
                check(frame->list->Close(), "command list close");
            }
        } catch (...) {
            release();
            throw;
        }
    }
    ~D3d12Compute() override { release(); }

    const std::string &description() const override { return shared_->description; }

    void create(const std::vector<uint32_t> &tables) override {
        vram_ = make_buffer(4u * 1024u * 1024u, Heap::device);
        tables_ = make_buffer(std::max<uint64_t>(tables.size() * 4u, 256u), Heap::device);
        commands_ = make_buffer(2u << 20u, Heap::device);
        bins_ = make_buffer(1u << 20u, Heap::device);
        references_ = make_buffer(4u << 20u, Heap::device);
        palette_ = make_buffer(1u << 20u, Heap::device);
        job_ = make_buffer(1u << 20u, Heap::device);
        for (auto &frame : frames_)
            frame.staging = make_buffer(16u << 20u, Heap::upload);
        readback_ = make_buffer(4u * 1024u * 1024u, Heap::readback);
        hiColor_ = make_buffer(256u, Heap::device);
        hiDepth_ = make_buffer(256u, Heap::device);
        hiParams_ = make_buffer(256u, Heap::device);
        begin();
        copy_in(tables_, 0, tables.data(), tables.size() * 4u);
        flush();
    }

    void upload(uint32_t offset, const void *data, size_t size) override {
        if (!size)
            return;
        copy_in(vram_, offset, data, size);
    }

    void raster(const std::vector<uint32_t> &commands, const std::vector<uint32_t> &bins,
                const std::vector<uint32_t> &references, const std::vector<uint32_t> &palette) override {
        if (bins.size() < 4u)
            return;
        stage_raster_inputs(commands, bins, references, palette);
        bind(false, shared_->raster.pointer);
        list()->Dispatch(UINT(bins.size() / 4u), 1, 1);
        uav_barrier();
        if (++dispatches_ >= 4u || frames_[current_].head >= (8u << 20u))
            submit();
    }

    void transfer(const std::vector<uint32_t> &job, unsigned pixels) override {
        if (!pixels)
            return;
        ensure(job_, job.size() * 4u);
        copy_in(job_, 0, job.data(), job.size() * 4u);
        const unsigned groups = pixels / 64u + unsigned(pixels % 64u != 0u);
        const unsigned rows = (groups + 65534u) / 65535u;
        const UINT counts[4] = {(groups + rows - 1u) / rows, rows, 1u, 0u};
        bind(true, shared_->transfer.pointer);
        list()->SetComputeRoot32BitConstants(constantsParameter, 4, counts, 0);
        list()->Dispatch(counts[0], counts[1], 1);
        uav_barrier();
        if (++dispatches_ >= 4u)
            submit();
    }

    void read(const std::vector<Range> &ranges, uint8_t *destination) override {
        if (ranges.empty())
            return;
        begin();
        std::vector<Range> copies;
        for (const auto &range : ranges)
            if (range.size && range.offset + uint64_t(range.size) <= readback_.size && range.offset + uint64_t(range.size) <= vram_.size)
                copies.push_back(range);
        if (!copies.empty()) {
            use(vram_, D3D12_RESOURCE_STATE_COPY_SOURCE);
            for (const auto &copy : copies)
                list()->CopyBufferRegion(readback_.resource, copy.offset, vram_.resource, copy.offset, copy.size);
        }
        flush();
        for (const auto &copy : copies)
            std::memcpy(destination + copy.offset, static_cast<uint8_t *>(readback_.mapped) + copy.offset, copy.size);
    }

    void finish() override { flush(); }

    bool hires_supported() const override { return true; }
    size_t storage_word_limit() const override { return shared_->storageWords; }

    void hires_reserve(size_t colorWords, size_t depthWords) override {
        ensure(hiColor_, uint64_t(colorWords) * 4u);
        ensure(hiDepth_, uint64_t(depthWords) * 4u);
    }

    void hires_raster(const std::vector<uint32_t> &params, unsigned groups) override {
        if (!groups)
            return;
        ensure(hiParams_, params.size() * 4u);
        copy_in(hiParams_, 0, params.data(), params.size() * 4u);
        bind(false, shared_->hires.pointer);
        list()->Dispatch(groups, 1, 1);
        uav_barrier();
        if (++dispatches_ >= 4u)
            submit();
    }

    void raster_hires(const std::vector<uint32_t> &commands, const std::vector<uint32_t> &bins,
                      const std::vector<uint32_t> &references, const std::vector<uint32_t> &palette,
                      const std::vector<uint32_t> &params, unsigned groups) override {
        if (bins.size() < 4u || !groups) {
            raster(commands, bins, references, palette);
            hires_raster(params, groups);
            return;
        }
        ensure(hiParams_, params.size() * 4u);
        stage_raster_inputs(commands, bins, references, palette);
        copy_in(hiParams_, 0, params.data(), params.size() * 4u);
        bind(false, shared_->raster.pointer);
        list()->Dispatch(UINT(bins.size() / 4u), 1, 1);
        uav_barrier();
        list()->SetPipelineState(shared_->hires.pointer);
        list()->Dispatch(groups, 1, 1);
        uav_barrier();
        dispatches_ += 2u;
        if (dispatches_ >= 4u || frames_[current_].head >= (8u << 20u))
            submit();
    }

    void hires_seed(const std::vector<uint32_t> &params, unsigned groupsX, unsigned groupsY) override {
        if (!groupsX || !groupsY)
            return;
        ensure(hiParams_, params.size() * 4u);
        copy_in(hiParams_, 0, params.data(), params.size() * 4u);
        bind(false, shared_->seed.pointer);
        list()->Dispatch(groupsX, groupsY, 1);
        uav_barrier();
    }

    bool hires_resolve(const std::vector<uint32_t> &params, unsigned groupsX, unsigned groupsY) override {
        if (!groupsX || !groupsY || !shared_->resolve)
            return false;
        ensure(hiParams_, params.size() * 4u);
        copy_in(hiParams_, 0, params.data(), params.size() * 4u);
        bind(false, shared_->resolve.pointer);
        list()->Dispatch(groupsX, groupsY, 1);
        uav_barrier();
        return true;
    }

    void hires_read(size_t offsetWords, size_t words, uint32_t *destination) override {
        if (!words)
            return;
        const uint64_t bytes = uint64_t(words) * 4u;
        if (uint64_t(offsetWords) * 4u + bytes > hiColor_.size)
            return;
        if (bytes > readback_.size) {
            flush();
            free_buffer(readback_);
            readback_ = make_buffer(bytes, Heap::readback);
        }
        begin();
        use(hiColor_, D3D12_RESOURCE_STATE_COPY_SOURCE);
        list()->CopyBufferRegion(readback_.resource, 0, hiColor_.resource, uint64_t(offsetWords) * 4u, bytes);
        flush();
        std::memcpy(destination, readback_.mapped, size_t(bytes));
    }

    void hires_upload(size_t offsetWords, const uint32_t *source, size_t words) override {
        const uint64_t offset = uint64_t(offsetWords) * 4u, bytes = uint64_t(words) * 4u;
        if (!words || offset + bytes > hiColor_.size)
            return;
        for (uint64_t done = 0; done < bytes;) {
            const uint64_t part = std::min<uint64_t>(bytes - done, 8u << 20u);
            copy_in(hiColor_, offset + done, reinterpret_cast<const uint8_t *>(source) + done, size_t(part));
            done += part;
        }
    }

    std::function<void()> present_read(const std::vector<Range> &ranges, uint8_t *destination, size_t hiresOffset,
                                       size_t hiresWords, uint32_t *hiresDestination) override {
        std::lock_guard lock(presentMutex_);
        wait_value(presentValue_);
        std::vector<Range> copies;
        uint64_t nativeBytes = 0;
        for (const auto &range : ranges)
            if (range.size && range.offset + uint64_t(range.size) <= vram_.size) {
                copies.push_back(range);
                nativeBytes = std::max<uint64_t>(nativeBytes, uint64_t(range.offset) + range.size);
            }
        const uint64_t hiresBytes =
            hiresWords && (hiresOffset + hiresWords) * 4u <= hiColor_.size ? uint64_t(hiresWords) * 4u : 0u;
        if (copies.empty() && !hiresBytes)
            return {};
        if (nativeBytes > presentNative_.size) {
            free_buffer(presentNative_);
            presentNative_ = make_buffer(vram_.size, Heap::readback);
        }
        if (hiresBytes > presentHires_.size) {
            free_buffer(presentHires_);
            presentHires_ = make_buffer(hiresBytes, Heap::readback);
        }
        submit();
        check(present_.allocator->Reset(), "command allocator reset");
        check(present_.list->Reset(present_.allocator.pointer, nullptr), "command list reset");
        auto *commands = present_.list.pointer;
        std::vector<D3D12_RESOURCE_BARRIER> barriers;
        if (!copies.empty())
            barriers.push_back(transition(vram_, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_SOURCE));
        if (hiresBytes)
            barriers.push_back(transition(hiColor_, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_SOURCE));
        commands->ResourceBarrier(UINT(barriers.size()), barriers.data());
        for (const auto &copy : copies)
            commands->CopyBufferRegion(presentNative_.resource, copy.offset, vram_.resource, copy.offset, copy.size);
        if (hiresBytes)
            commands->CopyBufferRegion(presentHires_.resource, 0, hiColor_.resource, uint64_t(hiresOffset) * 4u, hiresBytes);
        check(commands->Close(), "command list close");
        ID3D12CommandList *lists[] = {commands};
        queue_->ExecuteCommandLists(1, lists);
        presentValue_ = signal();
        return [this, copies = std::move(copies), destination, hiresBytes, hiresDestination] {
            std::lock_guard lock(presentMutex_);
            wait_value(presentValue_);
            for (const auto &copy : copies)
                std::memcpy(destination + copy.offset, static_cast<uint8_t *>(presentNative_.mapped) + copy.offset, copy.size);
            if (hiresBytes)
                std::memcpy(hiresDestination, presentHires_.mapped, size_t(hiresBytes));
        };
    }

    void destroy() override { release(); }

  private:
    static constexpr unsigned frameCount = 4u;
    struct Frame {
        Com<ID3D12CommandAllocator> allocator;
        Com<ID3D12GraphicsCommandList> list;
        Buffer staging;
        uint64_t head = 0, value = 0;
    };

    std::vector<Frame *> all_frames() {
        std::vector<Frame *> out;
        for (auto &frame : frames_)
            out.push_back(&frame);
        out.push_back(&present_);
        return out;
    }

    ID3D12GraphicsCommandList *list() {
        begin();
        return frames_[current_].list.pointer;
    }

    static D3D12_RESOURCE_BARRIER transition(const Buffer &buffer, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = buffer.resource;
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = from;
        barrier.Transition.StateAfter = to;
        return barrier;
    }

    void use(Buffer &buffer, D3D12_RESOURCE_STATES state) {
        if (buffer.heap != Heap::device || buffer.state == state)
            return;
        const auto barrier = transition(buffer, buffer.state, state);
        frames_[current_].list->ResourceBarrier(1, &barrier);
        buffer.state = state;
    }

    void uav_barrier() {
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
        barrier.UAV.pResource = nullptr;
        list()->ResourceBarrier(1, &barrier);
    }

    std::vector<Buffer *> device_buffers() {
        return {&vram_, &tables_, &commands_, &bins_, &references_, &palette_, &job_, &hiColor_, &hiDepth_, &hiParams_};
    }

    void bind(bool transferStage, ID3D12PipelineState *pipeline) {
        begin();
        Buffer *bound[bindingCount] = {&vram_, transferStage ? &job_ : &commands_, &bins_, &references_, &palette_,
                                       &tables_, &hiColor_, &hiDepth_, &hiParams_};
        std::vector<D3D12_RESOURCE_BARRIER> barriers;
        for (auto *buffer : bound)
            if (buffer->state != D3D12_RESOURCE_STATE_UNORDERED_ACCESS) {
                barriers.push_back(transition(*buffer, buffer->state, D3D12_RESOURCE_STATE_UNORDERED_ACCESS));
                buffer->state = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
            }
        auto *commands = frames_[current_].list.pointer;
        if (!barriers.empty())
            commands->ResourceBarrier(UINT(barriers.size()), barriers.data());
        commands->SetComputeRootSignature(shared_->rootSignature.pointer);
        commands->SetPipelineState(pipeline);
        for (UINT i = 0; i < bindingCount; ++i)
            commands->SetComputeRootUnorderedAccessView(i, bound[i]->resource->GetGPUVirtualAddress());
    }

    void stage_raster_inputs(const std::vector<uint32_t> &commands, const std::vector<uint32_t> &bins,
                             const std::vector<uint32_t> &references, const std::vector<uint32_t> &palette) {
        ensure(commands_, commands.size() * 4u);
        ensure(bins_, bins.size() * 4u);
        ensure(references_, references.size() * 4u);
        ensure(palette_, palette.size() * 4u);
        copy_in(commands_, 0, commands.data(), commands.size() * 4u);
        copy_in(bins_, 0, bins.data(), bins.size() * 4u);
        copy_in(references_, 0, references.data(), references.size() * 4u);
        copy_in(palette_, 0, palette.data(), palette.size() * 4u);
    }

    Buffer make_buffer(uint64_t size, Heap heap) {
        Buffer buffer;
        buffer.size = std::max<uint64_t>((size + 255u) & ~uint64_t(255u), 256u);
        buffer.heap = heap;
        D3D12_HEAP_PROPERTIES properties{};
        properties.Type = heap == Heap::upload ? D3D12_HEAP_TYPE_UPLOAD : heap == Heap::readback ? D3D12_HEAP_TYPE_READBACK : D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Width = buffer.size;
        desc.Height = 1;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.Format = DXGI_FORMAT_UNKNOWN;
        desc.SampleDesc.Count = 1;
        desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        desc.Flags = heap == Heap::device ? D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS : D3D12_RESOURCE_FLAG_NONE;
        const D3D12_RESOURCE_STATES initial = heap == Heap::upload     ? D3D12_RESOURCE_STATE_GENERIC_READ
                                              : heap == Heap::readback ? D3D12_RESOURCE_STATE_COPY_DEST
                                                                       : D3D12_RESOURCE_STATE_COMMON;
        check(device_->CreateCommittedResource(&properties, D3D12_HEAP_FLAG_NONE, &desc, initial, nullptr, __uuidof(ID3D12Resource),
                                               reinterpret_cast<void **>(&buffer.resource)),
              "buffer creation");
        buffer.state = initial;
        if (heap != Heap::device) {
            D3D12_RANGE none{0, 0};
            check(buffer.resource->Map(0, heap == Heap::upload ? &none : nullptr, &buffer.mapped), "buffer mapping");
        }
        return buffer;
    }

    void free_buffer(Buffer &buffer) {
        if (buffer.resource) {
            if (buffer.mapped)
                buffer.resource->Unmap(0, nullptr);
            buffer.resource->Release();
        }
        buffer = Buffer{};
    }

    uint64_t signal() {
        const uint64_t value = ++fenceValue_;
        check(queue_->Signal(fence_.pointer, value), "fence signal");
        return value;
    }

    void wait_value(uint64_t value) {
        if (!value || fence_->GetCompletedValue() >= value)
            return;
        check(fence_->SetEventOnCompletion(value, event_), "fence wait");
        WaitForSingleObject(event_, INFINITE);
    }

    void begin() {
        if (recording_)
            return;
        auto &frame = frames_[current_];
        wait_value(frame.value);
        frame.value = 0;
        frame.head = 0;
        check(frame.allocator->Reset(), "command allocator reset");
        check(frame.list->Reset(frame.allocator.pointer, nullptr), "command list reset");
        recording_ = true;
    }

    void submit() {
        dispatches_ = 0;
        if (!recording_)
            return;
        auto &frame = frames_[current_];
        check(frame.list->Close(), "command list close");
        recording_ = false;
        ID3D12CommandList *lists[] = {frame.list.pointer};
        queue_->ExecuteCommandLists(1, lists);
        frame.value = signal();
        for (auto *buffer : device_buffers())
            buffer->state = D3D12_RESOURCE_STATE_COMMON;
        current_ = (current_ + 1u) % frameCount;
    }

    void flush() {
        submit();
        for (auto &frame : frames_)
            wait_value(frame.value);
    }

    void ensure(Buffer &buffer, uint64_t size) {
        if (size <= buffer.size)
            return;
        flush();
        {
            std::lock_guard lock(presentMutex_);
            wait_value(presentValue_);
        }
        free_buffer(buffer);
        buffer = make_buffer(std::max<uint64_t>(size, buffer.size * 2u), Heap::device);
    }

    uint64_t stage(const void *data, size_t size) {
        const uint64_t aligned = (uint64_t(size) + 15u) & ~uint64_t(15u);
        begin();
        if (frames_[current_].head + aligned > frames_[current_].staging.size) {
            submit();
            begin();
        }
        auto &frame = frames_[current_];
        if (aligned > frame.staging.size) {
            free_buffer(frame.staging);
            frame.staging = make_buffer(aligned * 2u, Heap::upload);
        }
        const uint64_t offset = frame.head;
        std::memcpy(static_cast<uint8_t *>(frame.staging.mapped) + offset, data, size);
        frame.head += aligned;
        return offset;
    }

    void copy_in(Buffer &target, uint64_t offset, const void *data, size_t size) {
        if (!size)
            return;
        const uint64_t from = stage(data, size);
        use(target, D3D12_RESOURCE_STATE_COPY_DEST);
        frames_[current_].list->CopyBufferRegion(target.resource, offset, frames_[current_].staging.resource, from, size);
    }

    void release() {
        if (!device_)
            return;
        if (recording_) {
            frames_[current_].list->Close();
            recording_ = false;
        }
        if (fence_ && queue_) {
            const uint64_t last = ++fenceValue_;
            if (SUCCEEDED(queue_->Signal(fence_.pointer, last)))
                wait_value(last);
        }
        for (auto *buffer : device_buffers())
            free_buffer(*buffer);
        for (auto *buffer : {&readback_, &presentNative_, &presentHires_})
            free_buffer(*buffer);
        for (auto *frame : all_frames()) {
            free_buffer(frame->staging);
            frame->list.reset();
            frame->allocator.reset();
        }
        fence_.reset();
        if (event_)
            CloseHandle(event_);
        event_ = nullptr;
        device_ = nullptr;
        queue_ = nullptr;
        shared_.reset();
    }

    std::shared_ptr<Shared> shared_;
    ID3D12Device *device_ = nullptr;
    ID3D12CommandQueue *queue_ = nullptr;
    Com<ID3D12Fence> fence_;
    HANDLE event_ = nullptr;
    uint64_t fenceValue_ = 0, presentValue_ = 0;
    Frame frames_[frameCount];
    Frame present_;
    unsigned current_ = 0, dispatches_ = 0;
    Buffer vram_, tables_, commands_, bins_, references_, palette_, job_, readback_, hiColor_, hiDepth_, hiParams_;
    Buffer presentNative_, presentHires_;
    std::mutex presentMutex_;
    bool recording_ = false;
};
}

std::unique_ptr<Compute> make_d3d12_compute(std::string &error) {
    try {
        return std::make_unique<D3d12Compute>();
    } catch (const std::exception &failure) {
        error = failure.what();
        return nullptr;
    }
}

bool d3d12_available() noexcept { return libraries().load(); }
#endif
}
