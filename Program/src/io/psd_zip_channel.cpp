#include "psd_zip_channel.hpp"
#include "sample16.hpp"

#include <zlib.h>

namespace Draw {

namespace {

constexpr size_t kBytesPerSample16 = 2;
constexpr int kBitsPerByte = 8;
constexpr size_t kOutputStepBytes = 64 * 1024;

} // namespace

struct PsdZipChannel::Stream {
    z_stream z{};
};

PsdZipChannel::PsdZipChannel() : stream_(std::make_unique<Stream>()) {
    ok_ = deflateInit(&stream_->z, Z_DEFAULT_COMPRESSION) == Z_OK;
}

PsdZipChannel::~PsdZipChannel() {
    deflateEnd(&stream_->z);   // sem efeito depois de Finish
}

void PsdZipChannel::AddRow(const uint8_t* row, size_t count) {
    row_bytes_.resize(count * kBytesPerSample16);
    uint16_t previous = 0;
    for (size_t i = 0; i < count; ++i) {
        const uint16_t sample = Sample8To16(row[i]);
        const auto delta = static_cast<uint16_t>(sample - previous);
        row_bytes_[i * kBytesPerSample16] = static_cast<uint8_t>(delta >> kBitsPerByte);
        row_bytes_[i * kBytesPerSample16 + 1] = static_cast<uint8_t>(delta);
        previous = sample;
    }
    Run(row_bytes_.data(), row_bytes_.size(), Z_NO_FLUSH);
}

bool PsdZipChannel::Finish() {
    Run(nullptr, 0, Z_FINISH);
    return ok_;
}

void PsdZipChannel::Run(const uint8_t* bytes, size_t size, int flush) {
    if (!ok_) {
        return;
    }
    z_stream& z = stream_->z;
    z.next_in = const_cast<Bytef*>(bytes);
    z.avail_in = static_cast<uInt>(size);
    do {
        const size_t used = data_.size();
        data_.resize(used + kOutputStepBytes);
        z.next_out = data_.data() + used;
        z.avail_out = static_cast<uInt>(kOutputStepBytes);
        ok_ = deflate(&z, flush) != Z_STREAM_ERROR;
        data_.resize(used + kOutputStepBytes - z.avail_out);
    } while (ok_ && z.avail_out == 0);
}

} // namespace Draw
