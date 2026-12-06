#ifndef BINARY_CONVERTERS_LITTLEENDIANCONVERTER_HPP
#define BINARY_CONVERTERS_LITTLEENDIANCONVERTER_HPP

#include "binary/Converter.hpp"
#include "binary/internal/AllocatorUnsafeAccessor.hpp"
#include "binary/internal/Define.hpp"
#include "binary/internal/Endian.hpp"
#include "binary/internal/Exception.hpp"

namespace binary::converters {
template <typename T>
    requires std::same_as<T, std::remove_cv_t<T>> && std::is_trivially_copyable_v<T>
class LittleEndianConverter : public Converter<T> {
public:
    LittleEndianConverter()
        : Converter<T>(sizeof(T)) {}

    BINARY_OVERRIDE_ENCODE_METHOD(T) {
        ::binary::internal::EncodeLittleEndian(::binary::internal::AllocatorUnsafeAccessor::Assign(allocator, sizeof(T)), item);
    }

    BINARY_OVERRIDE_ENCODE_WITH_LENGTH_PREFIX_METHOD(T) {
        ::binary::Encode(allocator, sizeof(T));
        Encode(allocator, item);
    }

    BINARY_OVERRIDE_DECODE_METHOD(T) {
        if (span.size() < sizeof(T)) {
            ::binary::internal::ThrowNotEnoughBytes();
        }
        return ::binary::internal::DecodeLittleEndian<T>(span.data());
    }

    BINARY_OVERRIDE_DECODE_AUTO_METHOD(T) {
        auto result = Decode(span);
        span = span.subspan(sizeof(T));
        return result;
    }
};
}

#endif
