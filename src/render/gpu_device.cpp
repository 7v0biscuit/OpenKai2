// SPDX-License-Identifier: GPL-3.0-only
#include "gpu_device.h"
#include "work_timings.h"
#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <future>
#include <mutex>
#include <thread>
#include <utility>
namespace openkai2::gpu {
namespace {
std::atomic<uint64_t> deviceMemory{0};
std::atomic<bool> deviceIntegrated{false};
constexpr size_t queueDepth=16u;
struct VulkanHost final:Host {
    std::unique_ptr<Compute> keeper;
    std::unique_ptr<Compute> create()override{
        std::string error;auto made=make_vulkan_compute(error);if(!made)throw std::runtime_error("Vulkan renderer: "+error);return made;
    }
};
struct D3d12Host final:Host {
    std::unique_ptr<Compute> keeper;
    std::unique_ptr<Compute> create()override{
        std::string error;auto made=make_d3d12_compute(error);if(!made)throw std::runtime_error("Direct3D 12 renderer: "+error);return made;
    }
};
}
struct Device::Impl {
    Context context;std::string description;std::thread thread;
    std::mutex mutex;std::condition_variable changed;std::deque<std::function<void(Host&)>> jobs;
    bool stopping=false,finished=false;std::exception_ptr failure;
    explicit Impl(Context c):context(std::move(c)){}
    ~Impl(){if(context.destroy)context.destroy();}
};
Device::Device(Context context):m(std::make_unique<Impl>(std::move(context))) {
    auto ready=std::make_shared<std::promise<void>>();auto future=ready->get_future();
    m->thread=std::thread([this,ready]{
        try {
            std::unique_ptr<Host> host;
            if(m->context.d3d12){
                auto d3d12=std::make_unique<D3d12Host>();d3d12->keeper=d3d12->create();m->description=d3d12->keeper->description();host=std::move(d3d12);
            }else{
                auto vulkan=std::make_unique<VulkanHost>();vulkan->keeper=vulkan->create();m->description=vulkan->keeper->description();host=std::move(vulkan);
            }
            ready->set_value();
            for(;;){
                std::function<void(Host&)> job;
                {
                    std::unique_lock lock(m->mutex);m->changed.wait(lock,[&]{return m->stopping || !m->jobs.empty();});
                    if(m->jobs.empty() && m->stopping)break;
                    job=std::move(m->jobs.front());m->jobs.pop_front();m->changed.notify_all();
                }
                try{RuntimeWorkTimer busy(RuntimeWork::gpuDevice);job(*host);}catch(...){std::lock_guard lock(m->mutex);if(!m->failure)m->failure=std::current_exception();}
            }
            host.reset();
        }catch(...){
            const auto error=std::current_exception();
            {std::lock_guard lock(m->mutex);if(!m->failure)m->failure=error;}
            try{ready->set_exception(error);}catch(const std::future_error&){}
        }
        {std::lock_guard lock(m->mutex);m->finished=true;m->changed.notify_all();}
    });
    try{future.get();}catch(...){stop();throw;}
}
Device::~Device(){stop();}
void Device::post(std::function<void(Host&)> job) {
    std::unique_lock lock(m->mutex);
    if(m->jobs.size()>=queueDepth){RuntimeWorkTimer wait(RuntimeWork::gpuWait);m->changed.wait(lock,[&]{return m->jobs.size()<queueDepth || m->failure || m->stopping || m->finished;});}
    m->changed.wait(lock,[&]{return m->jobs.size()<queueDepth || m->failure || m->stopping || m->finished;});
    if(m->failure)std::rethrow_exception(m->failure);
    if(m->stopping || m->finished)throw std::runtime_error("GPU device has stopped");
    m->jobs.push_back(std::move(job));m->changed.notify_all();
}
void Device::invoke(std::function<void(Host&)> job) {
    auto done=std::make_shared<std::promise<void>>();auto future=done->get_future();
    post([job=std::move(job),done](Host& host){try{job(host);done->set_value();}catch(...){done->set_exception(std::current_exception());}});
    future.get();
}
void Device::stop(){
    if(!m)return;
    {std::lock_guard lock(m->mutex);m->stopping=true;m->changed.notify_all();}
    if(m->thread.joinable())m->thread.join();
    if(m->context.destroy){auto destroy=std::move(m->context.destroy);destroy();}
}
bool Device::running()const{std::lock_guard lock(m->mutex);return !m->stopping && !m->finished && !m->failure;}
const std::string& Device::description()const{return m->description;}
namespace {std::mutex deviceMutex;std::shared_ptr<Device> device;}
std::shared_ptr<Device> current_device(){std::lock_guard lock(deviceMutex);return device;}
bool initialize_device(Context context,std::string& error){
    try{auto created=std::make_shared<Device>(std::move(context));std::lock_guard lock(deviceMutex);device=std::move(created);return true;}
    catch(const std::exception& e){error=e.what();return false;}
}
void shutdown_device(){std::shared_ptr<Device> previous;{std::lock_guard lock(deviceMutex);previous=std::move(device);}if(previous)previous->stop();}
bool initialize_vulkan(std::string& error){return initialize_device(Context{},error);}
bool initialize_d3d12(std::string& error){Context c;c.d3d12=true;return initialize_device(std::move(c),error);}
bool initialize_headless(std::string& error){
    if(const char* renderer=std::getenv("OPENKAI2_RENDERER");renderer && std::string(renderer)=="d3d12")return initialize_d3d12(error);
    return initialize_vulkan(error);
}
void note_device_memory(uint64_t bytes,bool integrated){deviceMemory.store(bytes);deviceIntegrated.store(integrated);}
uint64_t device_memory_bytes(){return deviceMemory.load();}
bool device_integrated(){return deviceIntegrated.load();}
}
