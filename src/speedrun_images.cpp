// SPDX-License-Identifier: GPL-3.0-only
#include "speedrun_images.h"
#include "disc_image.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <fstream>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincodec.h>
#include <propidl.h>
#endif

namespace openkai2::speedrun {
namespace {
constexpr size_t max_file_bytes = 16u * 1024u * 1024u;
constexpr unsigned max_edge = 96, max_frames = 300;
constexpr uint64_t max_decode_pixels = 64u * 1024u * 1024u;

std::vector<uint8_t> read_image(const std::filesystem::path& file) {
    std::error_code error;
    const auto size = std::filesystem::file_size(file, error);
    if (error || !size || size > max_file_bytes)
        throw std::runtime_error("Choose a PNG, JPEG or GIF up to 16 MB.");
    std::vector<uint8_t> bytes(size_t(size), uint8_t{});
    std::ifstream in(file, std::ios::binary);
    if (!in.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(bytes.size())))
        throw std::runtime_error("Could not read the selected image.");
    return bytes;
}

#ifdef _WIN32
template<class T> struct ComPtr {
    T* value = nullptr;
    ~ComPtr() { if (value) value->Release(); }
    T* operator->() const { return value; }
    T** address() { return &value; }
};
void checked(HRESULT result) {
    if (FAILED(result))
        throw std::runtime_error("Could not decode this image. Choose a valid PNG, JPEG or GIF.");
}
unsigned metadata(IWICMetadataQueryReader* reader, const wchar_t* name, unsigned fallback = 0) {
    if (!reader)
        return fallback;
    PROPVARIANT value{};
    const auto result = reader->GetMetadataByName(name, &value);
    unsigned out = fallback;
    if (SUCCEEDED(result)) {
        if (value.vt == VT_UI1) out = value.bVal;
        else if (value.vt == VT_UI2) out = value.uiVal;
        else if (value.vt == VT_UI4) out = value.ulVal;
        else if (value.vt == VT_BOOL) out = value.boolVal != VARIANT_FALSE;
    }
    PropVariantClear(&value);
    return out;
}

ImageFrame resize_frame(const std::vector<uint8_t>& source, unsigned width, unsigned height,
                        unsigned out_width, unsigned out_height, unsigned delay) {
    ImageFrame frame;
    frame.delay_ms = delay;
    frame.rgba.resize(size_t(out_width) * out_height * 4);
    for (unsigned y = 0; y < out_height; ++y) {
        const double sy = std::clamp((double(y) + 0.5) * height / out_height - 0.5, 0.0, double(height - 1));
        const auto y0 = unsigned(sy), y1 = std::min(y0 + 1, height - 1);
        for (unsigned x = 0; x < out_width; ++x) {
            const double sx = std::clamp((double(x) + 0.5) * width / out_width - 0.5, 0.0, double(width - 1));
            const auto x0 = unsigned(sx), x1 = std::min(x0 + 1, width - 1);
            const double fx = sx - x0, fy = sy - y0;
            const size_t samples[] = {(size_t(y0)*width+x0)*4, (size_t(y0)*width+x1)*4,
                                      (size_t(y1)*width+x0)*4, (size_t(y1)*width+x1)*4};
            const double weights[] = {(1-fx)*(1-fy), fx*(1-fy), (1-fx)*fy, fx*fy};
            double alpha = 0, rgb[3]{};
            for (unsigned i = 0; i < 4; ++i) {
                const double weight = source[samples[i]+3] * weights[i];
                alpha += weight;
                for (unsigned c = 0; c < 3; ++c)
                    rgb[c] += source[samples[i]+c] * weight;
            }
            const auto target = (size_t(y)*out_width+x)*4;
            frame.rgba[target+3] = uint8_t(std::lround(alpha));
            for (unsigned c = 0; c < 3; ++c)
                frame.rgba[target+c] = alpha > 0 ? uint8_t(std::lround(rgb[c] / alpha)) : 0;
        }
    }
    return frame;
}

SplitImage decode_image(const std::vector<uint8_t>& bytes,unsigned maximum_dimension=4096) {
    const auto initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    struct Apartment { HRESULT result; ~Apartment() { if (SUCCEEDED(result)) CoUninitialize(); } } apartment{initialized};
    ComPtr<IWICImagingFactory> factory;
    checked(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                             IID_IWICImagingFactory, reinterpret_cast<void**>(factory.address())));
    ComPtr<IWICStream> stream;
    checked(factory->CreateStream(stream.address()));
    checked(stream->InitializeFromMemory(const_cast<BYTE*>(bytes.data()), DWORD(bytes.size())));
    ComPtr<IWICBitmapDecoder> decoder;
    checked(factory->CreateDecoderFromStream(stream.value, nullptr, WICDecodeMetadataCacheOnLoad, decoder.address()));
    GUID format{};
    checked(decoder->GetContainerFormat(&format));
    const bool gif = IsEqualGUID(format, GUID_ContainerFormatGif);
    if (!gif && !IsEqualGUID(format, GUID_ContainerFormatPng) && !IsEqualGUID(format, GUID_ContainerFormatJpeg))
        throw std::runtime_error("Only PNG, JPEG and GIF images are supported.");
    UINT count = 0;
    checked(decoder->GetFrameCount(&count));
    if (!count || count > max_frames)
        throw std::runtime_error("Choose a GIF with up to 300 frames.");
    if (!gif) count = 1;
    ComPtr<IWICBitmapFrameDecode> first;
    checked(decoder->GetFrame(0, first.address()));
    UINT width = 0, height = 0;
    checked(first->GetSize(&width, &height));
    ComPtr<IWICMetadataQueryReader> global;
    decoder->GetMetadataQueryReader(global.address());
    if (gif) {
        width = metadata(global.value, L"/logscrdesc/Width", width);
        height = metadata(global.value, L"/logscrdesc/Height", height);
    }
    if (!width || !height || width > maximum_dimension || height > maximum_dimension || uint64_t(width)*height*count > max_decode_pixels)
        throw std::runtime_error("This image is too large. Choose a smaller image or a shorter GIF.");
    SplitImage result;
    const double scale = std::min(1.0, double(max_edge) / std::max(width, height));
    result.width = std::max(1u, unsigned(std::lround(width * scale)));
    result.height = std::max(1u, unsigned(std::lround(height * scale)));
    std::vector<uint8_t> canvas(size_t(width)*height*4, 0), previous;
    unsigned disposal = 0, old_left = 0, old_top = 0, old_width = 0, old_height = 0;
    uint8_t background[4]{};
    if (gif) {
        ComPtr<IWICMetadataQueryReader> first_metadata;
        first->GetMetadataQueryReader(first_metadata.address());
        const auto bg = metadata(global.value, L"/logscrdesc/BackgroundColorIndex");
        const bool transparent = metadata(first_metadata.value, L"/grctlext/TransparencyFlag") &&
            metadata(first_metadata.value, L"/grctlext/TransparentColorIndex") == bg;
        ComPtr<IWICPalette> palette;
        if (!transparent && SUCCEEDED(factory->CreatePalette(palette.address())) &&
            SUCCEEDED(decoder->CopyPalette(palette.value))) {
            WICColor colors[256]{}; UINT used = 0;
            if (SUCCEEDED(palette->GetColors(256, colors, &used)) && bg < used) {
                const auto color = colors[bg];
                background[0]=uint8_t(color>>16); background[1]=uint8_t(color>>8);
                background[2]=uint8_t(color); background[3]=255;
            }
        }
        for (size_t p = 0; p < canvas.size(); p += 4)
            std::copy(background, background+4, canvas.begin()+p);
    }
    for (UINT index = 0; index < count; ++index) {
        if (disposal == 2)
            for (unsigned y = old_top; y < old_top+old_height; ++y)
                for (unsigned x = old_left; x < old_left+old_width; ++x)
                    std::copy(background, background+4, canvas.begin()+(size_t(y)*width+x)*4);
        else if (disposal == 3 && !previous.empty())
            canvas = previous;
        ComPtr<IWICBitmapFrameDecode> frame;
        checked(decoder->GetFrame(index, frame.address()));
        UINT fw = 0, fh = 0;
        checked(frame->GetSize(&fw, &fh));
        ComPtr<IWICMetadataQueryReader> query;
        frame->GetMetadataQueryReader(query.address());
        const unsigned left = gif ? metadata(query.value, L"/imgdesc/Left") : 0;
        const unsigned top = gif ? metadata(query.value, L"/imgdesc/Top") : 0;
        if (!fw || !fh || left >= width || top >= height || fw > width-left || fh > height-top)
            throw std::runtime_error("The image contains an invalid frame.");
        disposal = gif ? metadata(query.value, L"/grctlext/Disposal") : 0;
        if (disposal == 3) previous = canvas;
        ComPtr<IWICFormatConverter> converter;
        checked(factory->CreateFormatConverter(converter.address()));
        checked(converter->Initialize(frame.value, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone,
                                      nullptr, 0, WICBitmapPaletteTypeCustom));
        std::vector<uint8_t> pixels(size_t(fw)*fh*4);
        checked(converter->CopyPixels(nullptr, fw*4, UINT(pixels.size()), pixels.data()));
        for (unsigned y = 0; y < fh; ++y)
            for (unsigned x = 0; x < fw; ++x) {
                const auto from = (size_t(y)*fw+x)*4, to = (size_t(y+top)*width+x+left)*4;
                if (!gif || pixels[from+3])
                    std::copy(pixels.begin()+from, pixels.begin()+from+4, canvas.begin()+to);
            }
        const unsigned raw_delay = gif ? metadata(query.value, L"/grctlext/Delay", 10) : 10;
        result.frames.push_back(resize_frame(canvas, width, height, result.width, result.height,
                                             raw_delay ? raw_delay*10 : 100));
        old_left=left; old_top=top; old_width=fw; old_height=fh;
    }
    return result;
}

std::vector<uint8_t> encode_jpeg(const std::vector<uint8_t>& rgb, unsigned side, float quality) {
    const auto initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    struct Apartment { HRESULT result; ~Apartment() { if (SUCCEEDED(result)) CoUninitialize(); } } apartment{initialized};
    ComPtr<IWICImagingFactory> factory;
    checked(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                             IID_IWICImagingFactory, reinterpret_cast<void**>(factory.address())));
    ComPtr<IStream> memory;
    checked(CreateStreamOnHGlobal(nullptr, TRUE, memory.address()));
    ComPtr<IWICBitmapEncoder> encoder;
    checked(factory->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, encoder.address()));
    checked(encoder->Initialize(memory.value, WICBitmapEncoderNoCache));
    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IPropertyBag2> options;
    checked(encoder->CreateNewFrame(frame.address(), options.address()));
    PROPBAG2 name{};
    name.pstrName = const_cast<LPOLESTR>(L"ImageQuality");
    VARIANT value{};
    value.vt = VT_R4;
    value.fltVal = quality;
    checked(options->Write(1, &name, &value));
    checked(frame->Initialize(options.value));
    checked(frame->SetSize(side, side));
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    checked(frame->SetPixelFormat(&format));
    if (!IsEqualGUID(format, GUID_WICPixelFormat24bppBGR))
        throw std::runtime_error("Could not encode the profile picture.");
    std::vector<uint8_t> bgr(rgb.size());
    for (size_t i = 0; i + 2 < rgb.size(); i += 3) {
        bgr[i] = rgb[i + 2];
        bgr[i + 1] = rgb[i + 1];
        bgr[i + 2] = rgb[i];
    }
    checked(frame->WritePixels(side, side * 3, UINT(bgr.size()), bgr.data()));
    checked(frame->Commit());
    checked(encoder->Commit());
    HGLOBAL handle = nullptr;
    checked(GetHGlobalFromStream(memory.value, &handle));
    STATSTG stat{};
    checked(memory->Stat(&stat, STATFLAG_NONAME));
    const auto bytes = size_t(stat.cbSize.QuadPart);
    std::vector<uint8_t> out(bytes);
    if (const void* data = GlobalLock(handle)) {
        std::copy_n(static_cast<const uint8_t*>(data), bytes, out.begin());
        GlobalUnlock(handle);
    } else
        out.clear();
    return out;
}
#else
SplitImage decode_image(const std::vector<uint8_t>&,unsigned =4096) {
    throw std::runtime_error("Custom split images require Windows.");
}
std::vector<uint8_t> encode_jpeg(const std::vector<uint8_t>&, unsigned, float) { return {}; }
#endif
}

SplitImage decode_image_bytes(const std::vector<uint8_t>& bytes) { return decode_image(bytes); }

Framing picture_framing(unsigned width, unsigned height, unsigned side, unsigned mode) {
    Framing out{1.0, width / 2.0, height / 2.0, mode == 1};
    if (!width || !height || !side)
        return out;
    const double fill = std::max(double(side) / width, double(side) / height);
    out.scale = mode == 1 ? std::min(double(side) / width, double(side) / height) : mode == 3 ? fill * 1.4 : fill;
    if (mode == 2)
        out.centerY = std::min(height / 2.0, side / 2.0 / out.scale);
    return out;
}

static std::vector<uint8_t> render_thumbnail(const SplitImage& image, size_t index, unsigned side, unsigned mode, uint32_t background) {
    std::vector<uint8_t> rgb(size_t(side) * side * 3);
    const uint8_t back[3] = {uint8_t(background >> 16u), uint8_t(background >> 8u), uint8_t(background)};
    for (size_t i = 0; i < rgb.size(); ++i)
        rgb[i] = back[i % 3];
    if (image.frames.empty() || !image.width || !image.height || !side)
        return rgb;
    const auto& source = image.frames[index].rgba;
    const auto frame = picture_framing(image.width, image.height, side, mode);
    const double scale = frame.scale;
    for (unsigned y = 0; y < side; ++y)
        for (unsigned x = 0; x < side; ++x) {
            const double cx = (x + 0.5 - side / 2.0) / scale + frame.centerX,
                         cy = (y + 0.5 - side / 2.0) / scale + frame.centerY;
            if (cx < 0 || cy < 0 || cx >= image.width || cy >= image.height)
                continue;
            const double reach = std::max(0.5, 0.5 / scale);
            const int x0 = std::max(0, int(std::floor(cx - reach))), x1 = std::min(int(image.width) - 1, int(std::ceil(cx + reach)) - 1);
            const int y0 = std::max(0, int(std::floor(cy - reach))), y1 = std::min(int(image.height) - 1, int(std::ceil(cy + reach)) - 1);
            double sum[4]{}, count = 0;
            for (int sy = y0; sy <= std::max(y0, y1); ++sy)
                for (int sx = x0; sx <= std::max(x0, x1); ++sx) {
                    const size_t at = (size_t(sy) * image.width + size_t(sx)) * 4;
                    const double alpha = source[at + 3] / 255.0;
                    for (unsigned c = 0; c < 3; ++c)
                        sum[c] += source[at + c] * alpha;
                    sum[3] += alpha;
                    ++count;
                }
            const size_t target = (size_t(y) * side + x) * 3;
            const double coverage = count ? sum[3] / count : 0.0;
            for (unsigned c = 0; c < 3; ++c) {
                const double color = sum[3] > 0 ? sum[c] / sum[3] : 0.0;
                rgb[target + c] = uint8_t(std::lround(color * coverage + back[c] * (1.0 - coverage)));
            }
        }
    return rgb;
}

std::vector<uint8_t> thumbnail_pixels(const SplitImage& image, unsigned side, unsigned mode, uint32_t background) {
    return render_thumbnail(image,0,side,mode,background);
}

std::vector<uint8_t> encode_thumbnail(const SplitImage& image, unsigned mode, uint32_t background, size_t limit) {
    for (const unsigned side : {96u, 72u, 56u})
        for (const float quality : {0.86f, 0.72f, 0.55f}) {
            auto bytes = encode_jpeg(thumbnail_pixels(image, side, mode, background), side, quality);
            if (bytes.empty())
                return {};
            if (bytes.size() <= limit)
                return bytes;
        }
    return {};
}

namespace {
constexpr std::array<uint8_t,6> portrait_signature{'O','K','2','G','I','F'};
constexpr size_t max_portrait_frames=6;

unsigned portrait_word(const std::vector<uint8_t>& bytes,size_t index) {
    return unsigned(bytes[index])*256u+bytes[index+1];
}

void portrait_word(std::vector<uint8_t>& bytes,unsigned value) {
    bytes.push_back(uint8_t(value>>8));
    bytes.push_back(uint8_t(value));
}
}

std::vector<uint8_t> encode_profile_portrait(const SplitImage& image,unsigned mode,uint32_t background,size_t limit) {
    if (image.frames.size()>1) {
        const size_t count=std::min(max_portrait_frames,image.frames.size());
        for (const auto side:{64u,44u}) {
            std::vector<uint8_t> segment{0xff,0xef,0,0};
            segment.insert(segment.end(),portrait_signature.begin(),portrait_signature.end());
            segment.push_back(uint8_t(count));
            std::vector<uint8_t> poster;
            bool fits=true;
            for (size_t index=0;index<count;++index) {
                const auto first=index*image.frames.size()/count;
                const auto end=(index+1)*image.frames.size()/count;
                unsigned delay=0;
                for (size_t i=first;i<end;++i) delay=std::min(65535u,delay+std::min(65535u,image.frames[i].delay_ms));
                portrait_word(segment,std::max(20u,delay));
                auto frame=encode_jpeg(render_thumbnail(image,first,side,mode,background),side,0.67f);
                if (frame.size()<8 || frame.size()>65535u || poster.size()+segment.size()+frame.size()+(index ? 2 : 0)>limit) {
                    fits=false;
                    break;
                }
                if (!index) {
                    poster=std::move(frame);
                } else {
                    portrait_word(segment,unsigned(frame.size()));
                    segment.insert(segment.end(),frame.begin(),frame.end());
                }
            }
            if (fits && segment.size()<=65535u) {
                const auto size=segment.size()-2;
                segment[2]=uint8_t(size>>8);
                segment[3]=uint8_t(size);
                // Older clients ignore the APP15 marker and still display the first JPEG frame.
                poster.insert(poster.begin()+2,segment.begin(),segment.end());
                return poster;
            }
        }
    }
    return encode_thumbnail(image,mode,background,limit);
}

SplitImage decode_profile_portrait(const std::vector<uint8_t>& bytes) {
    constexpr size_t header=6+portrait_signature.size()+1;
    if (bytes.size()<header || bytes[0]!=0xff || bytes[1]!=0xd8 || bytes[2]!=0xff || bytes[3]!=0xef ||
        !std::equal(portrait_signature.begin(),portrait_signature.end(),bytes.begin()+6))
        return decode_image_bytes(bytes);
    const auto end=size_t(portrait_word(bytes,4))+4;
    if (end<header || end>=bytes.size()) return decode_image_bytes(bytes);
    std::vector<uint8_t> poster{0xff,0xd8};
    poster.insert(poster.end(),bytes.begin()+end,bytes.end());
    auto first=decode_image_bytes(poster);
    const unsigned count=bytes[header-1];
    if (count<2 || count>max_portrait_frames || first.width>64 || first.width!=first.height) return first;
    try {
        SplitImage animated=first;
        size_t offset=header;
        for (unsigned index=0;index<count;++index) {
            if (end-offset<2) return first;
            const auto duration=portrait_word(bytes,offset);
            offset+=2;
            if (duration<20) return first;
            if (index) {
                if (end-offset<2) return first;
                const auto length=portrait_word(bytes,offset);
                offset+=2;
                if (length<8 || length>end-offset || bytes[offset]!=0xff || bytes[offset+1]!=0xd8) return first;
                auto frame=decode_image({bytes.begin()+offset,bytes.begin()+offset+length},64);
                if (frame.width!=first.width || frame.height!=first.height || frame.frames.size()!=1) return first;
                animated.frames.push_back(std::move(frame.frames.front()));
                offset+=length;
            }
            animated.frames.back().delay_ms=duration;
        }
        if (offset==end) return animated;
    } catch (const std::exception&) {
        // Keep the poster if a supplemental frame cannot be decoded.
    }
    return first;
}

size_t SplitImage::frame_at(uint64_t milliseconds) const {
    uint64_t duration = 0;
    for (const auto& frame : frames) duration += frame.delay_ms;
    if (!duration) return 0;
    milliseconds %= duration;
    for (size_t i = 0; i < frames.size(); ++i) {
        if (milliseconds < frames[i].delay_ms) return i;
        milliseconds -= frames[i].delay_ms;
    }
    return 0;
}

bool valid_image_file(const std::string& file) {
    if (file.empty()) return true;
    if (file.size() < 68 || file.size() > 69 || file[64] != '.') return false;
    if (!std::all_of(file.begin(), file.begin()+64, [](unsigned char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    })) return false;
    const auto extension = file.substr(64);
    return extension == ".png" || extension == ".jpg" || extension == ".jpeg" || extension == ".gif";
}

SplitImage load_split_image(const std::filesystem::path& file) { return decode_image(read_image(file)); }

ImportedImage import_split_image(const std::filesystem::path& source, const std::filesystem::path& directory) {
    auto extension = source.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    if (extension != ".png" && extension != ".jpg" && extension != ".jpeg" && extension != ".gif")
        throw std::runtime_error("Choose a PNG, JPEG or GIF image.");
    const auto bytes = read_image(source);
    ImportedImage result;
    result.image = decode_image(bytes);
    result.file = sha256_text(std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size())) + extension;
    const auto filename = source.filename().u8string();
    result.name.assign(reinterpret_cast<const char*>(filename.data()), filename.size());
    std::filesystem::create_directories(directory);
    const auto destination = directory / result.file;
    if (!std::filesystem::exists(destination) || sha256_file(destination) != result.file.substr(0,64)) {
        auto temporary = destination; temporary += ".tmp";
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
        out.close();
        if (!out) throw std::runtime_error("Could not store the split image.");
#ifdef _WIN32
        if (!MoveFileExW(temporary.c_str(),destination.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Could not store the split image.");
#else
        std::filesystem::rename(temporary,destination);
#endif
    }
    return result;
}
}
