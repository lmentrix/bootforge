// SPDX-License-Identifier: MIT
#include <bootforge/block_device.hpp>
#include <bootforge/error.hpp>
#include <bootforge/image_source.hpp>
#include <bootforge/util.hpp>

#include <algorithm>
#include <vector>

#ifdef BOOTFORGE_HAVE_ZLIB
#include <zlib.h>
#endif
#ifdef BOOTFORGE_HAVE_LZMA
#include <lzma.h>
#endif
#ifdef BOOTFORGE_HAVE_ZSTD
#include <zstd.h>
#endif

namespace bf {

const char* to_string(Compression c) {
    switch (c) {
    case Compression::None: return "none";
    case Compression::Gzip: return "gzip";
    case Compression::Xz: return "xz";
    case Compression::Zstd: return "zstd";
    case Compression::Bzip2: return "bzip2";
    case Compression::Zip: return "zip";
    }
    return "?";
}

Compression detect_compression(const std::uint8_t* h, std::size_t n) {
    if (n >= 2 && h[0] == 0x1F && h[1] == 0x8B) return Compression::Gzip;
    if (n >= 6 && h[0] == 0xFD && h[1] == '7' && h[2] == 'z' && h[3] == 'X' && h[4] == 'Z' && h[5] == 0)
        return Compression::Xz;
    if (n >= 4 && h[0] == 0x28 && h[1] == 0xB5 && h[2] == 0x2F && h[3] == 0xFD) return Compression::Zstd;
    if (n >= 3 && h[0] == 'B' && h[1] == 'Z' && h[2] == 'h') return Compression::Bzip2;
    if (n >= 4 && h[0] == 'P' && h[1] == 'K' && h[2] == 3 && h[3] == 4) return Compression::Zip;
    return Compression::None;
}

Compression detect_compression(const std::string& path) {
    auto dev = BlockDevice::open(path);
    std::uint8_t h[8] = {};
    std::size_t n = static_cast<std::size_t>(std::min<std::uint64_t>(sizeof h, dev->size()));
    if (n) dev->read_at(0, h, n);
    return detect_compression(h, n);
}

bool compression_supported(Compression c) {
    switch (c) {
    case Compression::None: return true;
#ifdef BOOTFORGE_HAVE_ZLIB
    case Compression::Gzip: return true;
#endif
#ifdef BOOTFORGE_HAVE_LZMA
    case Compression::Xz: return true;
#endif
#ifdef BOOTFORGE_HAVE_ZSTD
    case Compression::Zstd: return true;
#endif
    default: return false;
    }
}

namespace {

/// Sequential reader over a BlockDevice (works for files and devices alike).
class Input {
public:
    explicit Input(std::unique_ptr<BlockDevice> dev) : dev_(std::move(dev)) {}
    std::size_t read(void* buf, std::size_t n) {
        std::uint64_t left = dev_->size() - pos_;
        std::size_t take = static_cast<std::size_t>(std::min<std::uint64_t>(n, left));
        if (take) dev_->read_at(pos_, buf, take);
        pos_ += take;
        return take;
    }
    std::uint64_t pos() const { return pos_; }
    std::uint64_t size() const { return dev_->size(); }

private:
    std::unique_ptr<BlockDevice> dev_;
    std::uint64_t pos_ = 0;
};

class RawSource final : public ImageSource {
public:
    explicit RawSource(std::unique_ptr<BlockDevice> d) : in_(std::move(d)) {}
    std::size_t read(void* b, std::size_t n) override { return in_.read(b, n); }
    std::optional<std::uint64_t> size() const override { return in_.size(); }
    std::uint64_t input_position() const override { return in_.pos(); }
    std::uint64_t input_size() const override { return in_.size(); }
    Compression compression() const override { return Compression::None; }

private:
    Input in_;
};

/// Shared plumbing for streaming decompressors.
class StreamSource : public ImageSource {
public:
    explicit StreamSource(std::unique_ptr<BlockDevice> d) : in_(std::move(d)), inbuf_(1 << 20) {}
    std::optional<std::uint64_t> size() const override { return std::nullopt; }
    std::uint64_t input_position() const override { return in_.pos() - avail_; }
    std::uint64_t input_size() const override { return in_.size(); }

protected:
    /// Refills the input buffer if empty. Returns false at end of input.
    bool refill() {
        if (avail_) return true;
        avail_ = in_.read(inbuf_.data(), inbuf_.size());
        next_ = inbuf_.data();
        return avail_ != 0;
    }
    Input in_;
    std::vector<std::uint8_t> inbuf_;
    const std::uint8_t* next_ = nullptr;
    std::size_t avail_ = 0;
    bool done_ = false;
};

#ifdef BOOTFORGE_HAVE_ZLIB
class GzipSource final : public StreamSource {
public:
    explicit GzipSource(std::unique_ptr<BlockDevice> d) : StreamSource(std::move(d)) {
        if (inflateInit2(&zs_, 15 + 32) != Z_OK) throw Error("zlib initialisation failed");
    }
    ~GzipSource() override { inflateEnd(&zs_); }
    Compression compression() const override { return Compression::Gzip; }

    std::size_t read(void* buf, std::size_t n) override {
        if (done_) return 0;
        zs_.next_out = static_cast<Bytef*>(buf);
        zs_.avail_out = static_cast<uInt>(std::min<std::size_t>(n, 1u << 30));
        while (zs_.avail_out) {
            if (!avail_ && !refill()) {
                if (!stream_end_) throw Error("truncated gzip image");
                done_ = true;
                break;
            }
            zs_.next_in = const_cast<Bytef*>(next_);
            zs_.avail_in = static_cast<uInt>(avail_);
            int rc = inflate(&zs_, Z_NO_FLUSH);
            next_ = zs_.next_in;
            avail_ = zs_.avail_in;
            stream_end_ = false;
            if (rc == Z_STREAM_END) {
                stream_end_ = true;
                // Concatenated gzip members are legal; keep going if more input follows.
                if (avail_ || refill()) inflateReset(&zs_);
                else { done_ = true; break; }
            } else if (rc != Z_OK && rc != Z_BUF_ERROR) {
                throw Error(std::string("corrupt gzip image: ") + (zs_.msg ? zs_.msg : "inflate error"));
            }
        }
        return n - zs_.avail_out;
    }

private:
    z_stream zs_{};
    bool stream_end_ = false;
};
#endif

#ifdef BOOTFORGE_HAVE_LZMA
class XzSource final : public StreamSource {
public:
    explicit XzSource(std::unique_ptr<BlockDevice> d) : StreamSource(std::move(d)) {
        if (lzma_stream_decoder(&ls_, UINT64_MAX, LZMA_CONCATENATED) != LZMA_OK)
            throw Error("liblzma initialisation failed");
    }
    ~XzSource() override { lzma_end(&ls_); }
    Compression compression() const override { return Compression::Xz; }

    std::size_t read(void* buf, std::size_t n) override {
        if (done_) return 0;
        ls_.next_out = static_cast<std::uint8_t*>(buf);
        ls_.avail_out = n;
        while (ls_.avail_out) {
            lzma_action action = LZMA_RUN;
            if (!avail_ && !refill()) action = LZMA_FINISH;
            ls_.next_in = next_;
            ls_.avail_in = avail_;
            lzma_ret rc = lzma_code(&ls_, action);
            next_ = ls_.next_in;
            avail_ = ls_.avail_in;
            if (rc == LZMA_STREAM_END) { done_ = true; break; }
            if (rc != LZMA_OK) throw Error("corrupt xz image (liblzma error " + std::to_string(rc) + ")");
        }
        return n - ls_.avail_out;
    }

private:
    lzma_stream ls_ = LZMA_STREAM_INIT;
};
#endif

#ifdef BOOTFORGE_HAVE_ZSTD
class ZstdSource final : public StreamSource {
public:
    explicit ZstdSource(std::unique_ptr<BlockDevice> d) : StreamSource(std::move(d)), ds_(ZSTD_createDStream()) {
        if (!ds_) throw Error("libzstd initialisation failed");
        ZSTD_initDStream(ds_);
    }
    ~ZstdSource() override { ZSTD_freeDStream(ds_); }
    Compression compression() const override { return Compression::Zstd; }

    std::size_t read(void* buf, std::size_t n) override {
        if (done_) return 0;
        ZSTD_outBuffer out{buf, n, 0};
        while (out.pos < out.size) {
            if (!avail_ && !refill()) {
                if (last_ != 0) throw Error("truncated zstd image");
                done_ = true;
                break;
            }
            ZSTD_inBuffer in{next_, avail_, 0};
            last_ = ZSTD_decompressStream(ds_, &out, &in);
            if (ZSTD_isError(last_)) throw Error(std::string("corrupt zstd image: ") + ZSTD_getErrorName(last_));
            next_ += in.pos;
            avail_ -= in.pos;
        }
        return out.pos;
    }

private:
    ZSTD_DStream* ds_;
    std::size_t last_ = 1;
};
#endif

} // namespace

std::unique_ptr<ImageSource> ImageSource::open(const std::string& path) {
    auto dev = BlockDevice::open(path);
    std::uint8_t h[8] = {};
    std::size_t n = static_cast<std::size_t>(std::min<std::uint64_t>(sizeof h, dev->size()));
    if (n) dev->read_at(0, h, n);
    Compression c = detect_compression(h, n);
    switch (c) {
    case Compression::None: return std::make_unique<RawSource>(std::move(dev));
#ifdef BOOTFORGE_HAVE_ZLIB
    case Compression::Gzip: return std::make_unique<GzipSource>(std::move(dev));
#endif
#ifdef BOOTFORGE_HAVE_LZMA
    case Compression::Xz: return std::make_unique<XzSource>(std::move(dev));
#endif
#ifdef BOOTFORGE_HAVE_ZSTD
    case Compression::Zstd: return std::make_unique<ZstdSource>(std::move(dev));
#endif
    default:
        throw Error(std::string(to_string(c)) + "-compressed images are not supported by this build — "
                    "decompress " + path + " first");
    }
}

} // namespace bf
