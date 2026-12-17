// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#include <new>
#include <string.h>
#include "app.hpp"
namespace ga {
namespace {
// bmw::Image copies the bytes; it has no exported destructor, so its two members are destroyed by hand. EntryEVO
// layout (libCoreFramework disassembly): +0 BasicString<char>, +4 BufferStream (vptr + 5 words); 28 bytes.
const size_t kImageWords = 16;
const size_t kImageRealSize = 28;
GA_STATIC_ASSERT(sizeof(bmw::Image) >= kImageRealSize && sizeof(bmw::Image) <= kImageWords * sizeof(void*),
                 image_storage_fits);

bool sendImageData(void* ctx, unsigned model, const unsigned char* data, unsigned size) {
    bmw::PluginApp* app = static_cast<bmw::PluginApp*>(ctx);
    void* mem[kImageWords];                  // >= sizeof(bmw::Image), pointer aligned
    memset(mem, 0, sizeof(mem));
    bmw::Image* img = new (mem) bmw::Image(data, size);
    app->updateModel(model, *img);
    reinterpret_cast<bmw::BufferStream*>(reinterpret_cast<char*>(mem) + sizeof(void*))->~BufferStream();
    reinterpret_cast<bmw::BasicString<char>*>(mem)->~BasicString();
    return true;
}

} // namespace

FrameSink pluginSink(bmw::PluginApp* app) {
    FrameSink s = { app, &sendImageData };
    return s;
}

} // namespace ga
