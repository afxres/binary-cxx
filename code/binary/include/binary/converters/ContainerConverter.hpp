#ifndef BINARY_CONVERTERS_CONTAINERCONVERTER_HPP
#define BINARY_CONVERTERS_CONTAINERCONVERTER_HPP

#include <cassert>
#include <memory>

#include "binary/Converter.hpp"
#include "binary/converters/LittleEndianConverter.hpp"
#include "binary/internal/ContainerInsertFunction.hpp"
#include "binary/internal/ContainerResizeFunction.hpp"
#include "binary/internal/Define.hpp"
#include "binary/internal/Exception.hpp"
#include "binary/internal/Length.hpp"
#include "binary/internal/TupleSize.hpp"

namespace binary::converters {
// A tuple like type is not a container: it is written positionally, with its own
// element boundaries, so treating it as a range yields a wire nothing else reads.
template <typename T>
    requires std::same_as<T, std::remove_cv_t<T>> && (!requires { ::binary::internal::TupleSize<T>::Value; })
class ContainerConverter : public Converter<T> {
private:
    using E = std::ranges::range_value_t<T>;
    static constexpr bool Contiguous = (requires(T& item) { item.data(); }) && (sizeof(E) == 1 || std::is_trivially_copyable_v<E>);
    static constexpr bool Copyable = Contiguous && (sizeof(E) == 1 || std::endian::native == std::endian::little);
    std::shared_ptr<Converter<std::ranges::range_value_t<T>>> converter;
    bool copy;

    // MSVC instantiates the virtual method bodies of a class template when the
    // class itself is instantiated, so the dynamic cast has to stay out of the
    // way for the element types LittleEndianConverter does not cover.
    static bool CopyEligible(Converter<E>* converter) {
        if constexpr (std::is_trivially_copyable_v<E>) {
            return dynamic_cast<LittleEndianConverter<E>*>(converter) != nullptr;
        } else {
            return false;
        }
    }

public:
    explicit ContainerConverter(const std::shared_ptr<Converter<std::ranges::range_value_t<T>>>& converter)
        : converter(converter), copy(Contiguous && CopyEligible(converter.get())) {
    }

    BINARY_OVERRIDE_ENCODE_METHOD(T) {
        if constexpr (Copyable) {
            if (this->copy) {
                assert(converter->Length() == sizeof(E));
                allocator.Append(std::span(reinterpret_cast<const std::byte*>(item.data()), sizeof(E) * item.size()));
                return;
            }
        }
        for (const auto& i : item) {
            converter->EncodeAuto(allocator, i);
        }
    }

    BINARY_OVERRIDE_ENCODE_WITH_LENGTH_PREFIX_METHOD(T) {
        if constexpr (Contiguous) {
            if (this->copy && Copyable) {
                assert(converter->Length() == sizeof(E));
                ::binary::EncodeWithLengthPrefix(allocator, std::span(reinterpret_cast<const std::byte*>(item.data()), sizeof(E) * item.size()));
                return;
            }
            // The byte length is known even when the elements are not copied as raw
            // bytes, so write the exact prefix width instead of the anchored one.
            auto length = converter->Length();
            if (length != 0) {
                ::binary::Encode(allocator, length * item.size());
                for (const auto& i : item) {
                    converter->EncodeAuto(allocator, i);
                }
                return;
            }
        }
        if constexpr (!Contiguous && std::ranges::sized_range<T>) {
            auto length = converter->Length();
            if (length != 0) {
                ::binary::Encode(allocator, length * static_cast<size_t>(std::ranges::size(item)));
                for (const auto& i : item) {
                    converter->EncodeAuto(allocator, i);
                }
                return;
            }
        }
        Converter<T>::EncodeWithLengthPrefix(allocator, item);
    }

    BINARY_OVERRIDE_DECODE_METHOD(T) {
        if constexpr (!::binary::internal::ContainerInsertFunction<T>::IsEnable) {
            ::binary::internal::ThrowNoSuitableEmplaceMethod(typeid(T));
        } else {
            if (span.empty()) {
                return {};
            }
            if constexpr (Copyable) {
                if (this->copy) {
                    assert(converter->Length() == sizeof(E));
                    T result{};
                    auto capacity = ::binary::internal::GetCapacity(span.size(), sizeof(E), typeid(T));
                    auto data = std::span<const E>(reinterpret_cast<const E*>(span.data()), capacity);
                    return T(data.begin(), data.end());
                }
            }
            T result{};
            std::span<const std::byte> copy = span;
            const auto& converter = this->converter;
            if constexpr (::binary::internal::ContainerResizeFunction<T>::IsEnable) {
                if (converter->Length() != 0) {
                    size_t capacity = ::binary::internal::GetCapacity(span.size(), converter->Length(), typeid(T));
                    ::binary::internal::ContainerResizeFunction<T>::Invoke(result, capacity);
                }
            }
            while (!copy.empty()) {
                ::binary::internal::ContainerInsertFunction<T>::Invoke(result, converter->DecodeAuto(copy));
            }
            return result;
        }
    }
};
}

#endif
