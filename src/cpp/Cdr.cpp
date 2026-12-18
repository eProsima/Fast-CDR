// Copyright 2016 Proyectos y Sistemas de Mantenimiento SL (eProsima).
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include <cfloat>
#include <cstring>
#include <limits>
#include <memory>

#include <fastcdr/Cdr.h>
#include <fastcdr/CdrContext.hpp>
#include "helpers/memory_helpers.hpp"

#if !FASTCDR_DISABLE_WSTRINGS
#include <cwchar>
#endif // if !FASTCDR_DISABLE_WSTRINGS

namespace eprosima {
namespace fastcdr {

using namespace exception;

#if FASTCDR_IS_BIG_ENDIAN_TARGET
const Cdr::Endianness Cdr::DEFAULT_ENDIAN = BIG_ENDIANNESS;
#else
const Cdr::Endianness Cdr::DEFAULT_ENDIAN = LITTLE_ENDIANNESS;
#endif // if FASTCDR_IS_BIG_ENDIAN_TARGET

constexpr std::uint16_t PID_EXTENDED = 0x3F01;
constexpr std::uint16_t PID_EXTENDED_LENGTH = 0x8;
constexpr std::uint16_t PID_SENTINEL = 0x3F02;
constexpr std::uint16_t PID_SENTINEL_LENGTH = 0x0;
constexpr std::uint16_t PID_IGNORE = 0x3F03;

#if !(FASTCDR_HAVE_FLOAT128 && FASTCDR_SIZEOF_LONG_DOUBLE < 16) && FASTCDR_SIZEOF_LONG_DOUBLE == 16 && \
    LDBL_MANT_DIG == 64
// The long double is the x87 80-bit extended precision format stored in 16 bytes (x86 and x86-64). Only its first 10
// bytes hold the value. The other 6 are padding with indeterminate contents, so two equal values could be serialized
// differently and get different key hashes. They are serialized as zeros.
#define FASTCDR_LONG_DOUBLE_HAS_PADDING 1

static void copy_long_double_value(
        const long double& value,
        char (& buffer)[16])
{
    std::memset(buffer, 0, sizeof(buffer));
    std::memcpy(buffer, &value, 10);
}

#else
#define FASTCDR_LONG_DOUBLE_HAS_PADDING 0
#endif // !(FASTCDR_HAVE_FLOAT128 && FASTCDR_SIZEOF_LONG_DOUBLE < 16) && FASTCDR_SIZEOF_LONG_DOUBLE == 16 && ...

constexpr std::uint8_t operator ""_8u(
        unsigned long long int value)
{
    return static_cast<std::uint8_t>(value);
}

inline std::size_t alignment_on_state(
        const FastBuffer::iterator& origin,
        const FastBuffer::iterator& offset,
        std::size_t data_size)
{
    return (data_size - ((offset - origin) % data_size)) & (data_size - 1);
}

inline std::uint32_t Cdr::get_long_lc(
        SerializedMemberSizeForNextInt serialized_member_size)
{
    std::uint32_t lc {0x40000000};

    switch (serialized_member_size)
    {
        case SERIALIZED_MEMBER_SIZE_8:
            lc =  0x70000000u;
            break;
        case SERIALIZED_MEMBER_SIZE_4:
            lc =  0x60000000u;
            break;
        case SERIALIZED_MEMBER_SIZE:
            lc = 0x50000000u;
            break;
        default:
            break;
    }

    return lc;
}

inline std::uint32_t Cdr::get_short_lc(
        std::size_t member_serialized_size)
{
    std::uint32_t lc {0xFFFFFFFFu};
    switch (member_serialized_size)
    {
        case 1:
            lc = 0x00000000u;
            break;
        case 2:
            lc = 0x10000000u;
            break;
        case 4:
            lc = 0x20000000u;
            break;
        case 8:
            lc = 0x30000000u;
            break;
        default:
            break;
    }

    return lc;
}

Cdr::state::state(
        const Cdr& cdr)
    : offset_(cdr.offset_)
    , origin_(cdr.origin_)
    , swap_bytes_(cdr.swap_bytes_)
    , last_data_size_(cdr.last_data_size_)
    , next_member_id_(cdr.next_member_id_)
    , previous_encoding_(cdr.current_encoding_)
{
}

Cdr::state::state(
        const state& current_state)
    : offset_(current_state.offset_)
    , origin_(current_state.origin_)
    , swap_bytes_(current_state.swap_bytes_)
    , last_data_size_(current_state.last_data_size_)
    , next_member_id_(current_state.next_member_id_)
    , previous_encoding_(current_state.previous_encoding_)
{
}

bool Cdr::state::operator ==(
        const Cdr::state& other_state) const
{
    return
        other_state.offset_ == offset_ &&
        other_state.origin_ == origin_ &&
        other_state.swap_bytes_ == swap_bytes_ &&
        (0 == other_state.last_data_size_ ||
        0 == last_data_size_ ||
        other_state.last_data_size_ == last_data_size_
        );
}

Cdr::Cdr(
        FastBuffer& cdr_buffer,
        const Endianness endianness,
        const CdrVersion cdr_version)
    : Cdr(cdr_buffer, nullptr, endianness, cdr_version)
{
}

Cdr::Cdr(
        FastBuffer& cdr_buffer,
        const std::shared_ptr<CdrContext>& context,
        const Endianness endianness,
        const CdrVersion cdr_version)
    : cdr_buffer_(cdr_buffer)
    , cdr_version_(cdr_version)
    , endianness_(endianness)
    , swap_bytes_(endianness == DEFAULT_ENDIAN ? false : true)
    , offset_(cdr_buffer.begin())
    , origin_(cdr_buffer.begin())
    , end_(cdr_buffer.end())
    , initial_state_(*this)
    , context_(context)
{
    switch (cdr_version_)
    {
        case CdrVersion::XCDRv2:
            break;
        case CdrVersion::XCDRv1:
            align64_ = 8;
            encoding_flag_ = EncodingAlgorithmFlag::PLAIN_CDR;
            current_encoding_ = EncodingAlgorithmFlag::PLAIN_CDR;
            break;
        default:
            align64_ = 8;
            encoding_flag_ = EncodingAlgorithmFlag::PLAIN_CDR;
            current_encoding_ = EncodingAlgorithmFlag::PLAIN_CDR;
            break;
    }
    reset_callbacks();
}

void Cdr::reset_callbacks()
{
    switch (cdr_version_)
    {
        case CdrVersion::XCDRv2:
            begin_serialize_member_ = &Cdr::xcdr2_begin_serialize_member;
            end_serialize_member_ = &Cdr::xcdr2_end_serialize_member;
            begin_serialize_opt_member_ = &Cdr::xcdr2_begin_serialize_member;
            end_serialize_opt_member_ = &Cdr::xcdr2_end_serialize_member;
            begin_serialize_type_ = &Cdr::xcdr2_begin_serialize_type;
            end_serialize_type_ = &Cdr::xcdr2_end_serialize_type;
            deserialize_type_ = &Cdr::xcdr2_deserialize_type;
            break;
        case CdrVersion::XCDRv1:
            begin_serialize_member_ = &Cdr::xcdr1_begin_serialize_member;
            end_serialize_member_ = &Cdr::xcdr1_end_serialize_member;
            begin_serialize_opt_member_ = &Cdr::xcdr1_begin_serialize_opt_member;
            end_serialize_opt_member_ = &Cdr::xcdr1_end_serialize_opt_member;
            begin_serialize_type_ = &Cdr::xcdr1_begin_serialize_type;
            end_serialize_type_ = &Cdr::xcdr1_end_serialize_type;
            deserialize_type_ = &Cdr::xcdr1_deserialize_type;
            break;
        default:
            begin_serialize_member_ = &Cdr::cdr_begin_serialize_member;
            end_serialize_member_ = &Cdr::cdr_end_serialize_member;
            begin_serialize_opt_member_ = &Cdr::cdr_begin_serialize_member;
            end_serialize_opt_member_ = &Cdr::cdr_end_serialize_member;
            begin_serialize_type_ = &Cdr::cdr_begin_serialize_type;
            end_serialize_type_ = &Cdr::cdr_end_serialize_type;
            deserialize_type_ = &Cdr::cdr_deserialize_type;
            break;
    }
}

Cdr& Cdr::read_encapsulation()
{
    std::uint8_t dummy {0};
    std::uint8_t encapsulation {0};
    state state_before_error(*this);

    try
    {
        // If it is DDS_CDR, the first step is to get the dummy byte.
        if (CdrVersion::CORBA_CDR < cdr_version_)
        {
            (*this) >> dummy;
            if (0 != dummy)
            {
                throw BadParamException("Unexpected non-zero initial byte received in Cdr::read_encapsulation");
            }
        }

        // Get the ecampsulation byte.
        (*this) >> encapsulation;


        // If it is a different endianness, make changes.
        const std::uint8_t endianness = encapsulation & 0x1_8u;
        if (endianness_ != endianness)
        {
            swap_bytes_ = !swap_bytes_;
            endianness_ = endianness;
        }

        // Check encapsulationKind correctness
        const std::uint8_t encoding_flag = encapsulation & static_cast<std::uint8_t>(~0x1);
        switch (encoding_flag)
        {
            case EncodingAlgorithmFlag::PLAIN_CDR2:
            case EncodingAlgorithmFlag::DELIMIT_CDR2:
            case EncodingAlgorithmFlag::PL_CDR2:
                if (CdrVersion::XCDRv1 <= cdr_version_)
                {
                    cdr_version_ = CdrVersion::XCDRv2;
                    align64_ = 4;
                }
                else
                {
                    throw BadParamException(
                              "Unexpected encoding algorithm received in Cdr::read_encapsulation. XCDRv2 should be selected.");
                }
                break;
            case EncodingAlgorithmFlag::PL_CDR:
                if (CdrVersion::XCDRv1 <= cdr_version_)
                {
                    cdr_version_ = CdrVersion::XCDRv1;
                    align64_ = 8;
                }
                else
                {
                    throw BadParamException(
                              "Unexpected encoding algorithm received in Cdr::read_encapsulation. XCDRv1 should be selected");
                }
                break;
            case EncodingAlgorithmFlag::PLAIN_CDR:
                if (CdrVersion::XCDRv1 <= cdr_version_)
                {
                    cdr_version_ = CdrVersion::XCDRv1;
                    align64_ = 8;
                }
                break;
            default:
                throw BadParamException(
                          "Unexpected encoding algorithm received in Cdr::read_encapsulation for DDS CDR");
        }
        reset_callbacks();

        encoding_flag_ = static_cast<EncodingAlgorithmFlag>(encoding_flag);
        current_encoding_ = encoding_flag_;

        if (CdrVersion::CORBA_CDR < cdr_version_)
        {
            deserialize(options_);

            std::uint8_t option_align {static_cast<std::uint8_t>(options_[1] & 0x3u)};

            if (0 < option_align)
            {
                auto length {end_ - cdr_buffer_.begin()};
                auto alignment = ((length + 3u) & ~3u) - length;

                if (0 == alignment)
                {
                    // The padding bytes must be in the buffer
                    if ((end_ - offset_) < option_align)
                    {
                        throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
                    }
                    end_ -= option_align;
                }
            }
        }

    }
    catch (Exception& ex)
    {
        set_state(state_before_error);
        ex.raise();
    }
    catch (...)
    {
        set_state(state_before_error);
        throw NotEnoughMemoryException("Unexpected exception while accessing the buffer stream");
    }

    reset_alignment();
    return *this;
}

Cdr& Cdr::serialize_encapsulation()
{
    std::uint8_t dummy = 0;
    std::uint8_t encapsulation = 0;
    state state_before_error(*this);

    try
    {
        // If it is DDS_CDR, the first step is to serialize the dummy byte.
        if (CdrVersion::CORBA_CDR < cdr_version_)
        {
            (*this) << dummy;
        }

        // Construct encapsulation byte.
        encapsulation = (encoding_flag_ | endianness_);

        // Serialize the encapsulation byte.
        (*this) << encapsulation;

        current_encoding_ = encoding_flag_;
    }
    catch (Exception& ex)
    {
        set_state(state_before_error);
        ex.raise();
    }
    catch (...)
    {
        set_state(state_before_error);
        throw NotEnoughMemoryException("Unexpected exception while accessing the buffer stream");
    }

    try
    {
        if (CdrVersion::CORBA_CDR < cdr_version_)
        {
            serialize(options_);
        }
    }
    catch (Exception& ex)
    {
        set_state(state_before_error);
        ex.raise();
    }
    catch (...)
    {
        set_state(state_before_error);
        throw NotEnoughMemoryException("Unexpected exception while accessing the buffer stream");
    }

    reset_alignment();
    encapsulation_serialized_ = true;
    return *this;
}

CdrVersion Cdr::get_cdr_version() const
{
    return cdr_version_;
}

EncodingAlgorithmFlag Cdr::get_encoding_flag() const
{
    return encoding_flag_;
}

bool Cdr::set_encoding_flag(
        EncodingAlgorithmFlag encoding_flag)
{
    bool ret_value = false;

    if (CdrVersion::CORBA_CDR != cdr_version_)
    {
        if (offset_ == cdr_buffer_.begin())
        {
            encoding_flag_ = encoding_flag;
            ret_value = true;
        }
    }

    return ret_value;
}

std::array<std::uint8_t, 2> Cdr::get_dds_cdr_options() const
{
    return options_;
}

void Cdr::set_dds_cdr_options(
        const std::array<std::uint8_t, 2>& options)
{
    options_ = options;

    if (CdrVersion::XCDRv1 == cdr_version_ ||
            CdrVersion::XCDRv2 == cdr_version_)
    {
        auto length {offset_ - cdr_buffer_.begin()};
        auto alignment = ((length + 3u) & ~3u) - length;
        options_[1] = static_cast<std::uint8_t>(options_[1] & 0xC) + static_cast<std::uint8_t>(alignment & 0x3);
    }

    if (encapsulation_serialized_ && CdrVersion::CORBA_CDR < cdr_version_)
    {
        state previous_state(*this);
        set_state(initial_state_);

        jump(2);
        serialize(options_);

        set_state(previous_state);
    }
}

void Cdr::change_endianness(
        Endianness endianness)
{
    if (endianness_ != endianness)
    {
        swap_bytes_ = !swap_bytes_;
        endianness_ = endianness;
    }
}

Cdr::Endianness Cdr::endianness() const
{
    return static_cast<Endianness>(endianness_);
}

std::shared_ptr<CdrContext> Cdr::get_context() const
{
    return context_;
}

void Cdr::set_max_deserialization_depth(
        std::uint32_t max_depth)
{
    max_deserialization_depth_ = max_depth;
}

std::uint32_t Cdr::get_max_deserialization_depth() const
{
    return max_deserialization_depth_;
}

bool Cdr::jump(
        std::size_t num_bytes)
{
    bool ret_value = false;

    if (((end_ - offset_) >= num_bytes) || resize(num_bytes))
    {
        offset_ += num_bytes;
        last_data_size_ = 0;
        ret_value = true;
    }

    return ret_value;
}

char* Cdr::get_buffer_pointer()
{
    return cdr_buffer_.getBuffer();
}

char* Cdr::get_current_position()
{
    return &offset_;
}

std::size_t Cdr::get_serialized_data_length() const
{
    return offset_ - cdr_buffer_.begin();
}

Cdr::state Cdr::get_state() const
{
    return Cdr::state(*this);
}

void Cdr::set_state(
        const state& current_state)
{
    offset_ >> current_state.offset_;
    origin_ >> current_state.origin_;
    swap_bytes_ = current_state.swap_bytes_;
    last_data_size_ = current_state.last_data_size_;
    next_member_id_ = current_state.next_member_id_;
}

void Cdr::reset()
{
    offset_ = cdr_buffer_.begin();
    origin_ = cdr_buffer_.begin();
    swap_bytes_ = endianness_ == DEFAULT_ENDIAN ? false : true;
    last_data_size_ = 0;
    encoding_flag_ = CdrVersion::XCDRv2 ==
            cdr_version_ ? EncodingAlgorithmFlag::PLAIN_CDR2 : EncodingAlgorithmFlag::PLAIN_CDR;
    current_encoding_ = encoding_flag_;
    next_member_id_ = MEMBER_ID_INVALID;
    options_ = {0, 0};
}

bool Cdr::move_alignment_forward(
        std::size_t num_bytes)
{
    bool ret_value = false;

    if (((end_ - origin_) >= num_bytes) || resize(num_bytes))
    {
        origin_ += num_bytes;
        last_data_size_ = 0;
        ret_value = true;
    }

    return ret_value;
}

bool Cdr::resize(
        std::size_t min_size_inc)
{
    if (cdr_buffer_.resize(min_size_inc))
    {
        offset_ << cdr_buffer_.begin();
        origin_ << cdr_buffer_.begin();
        end_ = cdr_buffer_.end();
        return true;
    }

    return false;
}

Cdr& Cdr::serialize(
        const std::uint8_t& octet_t)
{
    return serialize(static_cast<char>(octet_t));
}

Cdr& Cdr::serialize(
        const char char_t)
{
    if (((end_ - offset_) >= sizeof(char_t)) || resize(sizeof(char_t)))
    {
        // Save last datasize.
        last_data_size_ = sizeof(char_t);

        offset_++ << char_t;
        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::serialize(
        const std::int8_t int8)
{
    return serialize(static_cast<char>(int8));
}

Cdr& Cdr::serialize(
        const std::uint16_t ushort_t)
{
    return serialize(static_cast<std::int16_t>(ushort_t));
}

Cdr& Cdr::serialize(
        const std::int16_t short_t)
{
    std::size_t align = alignment(sizeof(short_t));
    std::size_t size_aligned = sizeof(short_t) + align;

    if (((end_ - offset_) >= size_aligned) || resize(size_aligned))
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = sizeof(short_t);

        if (swap_bytes_)
        {
            const char* dst = reinterpret_cast<const char*>(&short_t);

            offset_++ << dst[1];
            offset_++ << dst[0];
        }
        else
        {
            offset_ << short_t;
            offset_ += sizeof(short_t);
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::serialize(
        const std::uint32_t ulong_t)
{
    return serialize(static_cast<std::int32_t>(ulong_t));
}

Cdr& Cdr::serialize(
        const std::int32_t long_t)
{
    std::size_t align = alignment(sizeof(long_t));
    std::size_t size_aligned = sizeof(long_t) + align;

    if (((end_ - offset_) >= size_aligned) || resize(size_aligned))
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = sizeof(long_t);

        if (swap_bytes_)
        {
            const char* dst = reinterpret_cast<const char*>(&long_t);

            offset_++ << dst[3];
            offset_++ << dst[2];
            offset_++ << dst[1];
            offset_++ << dst[0];
        }
        else
        {
            offset_ << long_t;
            offset_ += sizeof(long_t);
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

#if !FASTCDR_DISABLE_WSTRINGS
Cdr& Cdr::serialize(
        const wchar_t wchar)
{
    return serialize(static_cast<std::uint16_t>(wchar));
}

#endif // if !FASTCDR_DISABLE_WSTRINGS

Cdr& Cdr::serialize(
        const std::uint64_t ulonglong_t)
{
    return serialize(static_cast<std::int64_t>(ulonglong_t));
}

Cdr& Cdr::serialize(
        const std::int64_t longlong_t)
{
    std::size_t align = alignment(align64_);
    std::size_t size_aligned = sizeof(longlong_t) + align;

    if (((end_ - offset_) >= size_aligned) || resize(size_aligned))
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = align64_;

        if (swap_bytes_)
        {
            const char* dst = reinterpret_cast<const char*>(&longlong_t);

            offset_++ << dst[7];
            offset_++ << dst[6];
            offset_++ << dst[5];
            offset_++ << dst[4];
            offset_++ << dst[3];
            offset_++ << dst[2];
            offset_++ << dst[1];
            offset_++ << dst[0];
        }
        else
        {
            offset_ << longlong_t;
            offset_ += sizeof(longlong_t);
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::serialize(
        const float float_t)
{
    std::size_t align = alignment(sizeof(float_t));
    std::size_t size_aligned = sizeof(float_t) + align;

    if (((end_ - offset_) >= size_aligned) || resize(size_aligned))
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = sizeof(float_t);

        if (swap_bytes_)
        {
            const char* dst = reinterpret_cast<const char*>(&float_t);

            offset_++ << dst[3];
            offset_++ << dst[2];
            offset_++ << dst[1];
            offset_++ << dst[0];
        }
        else
        {
            offset_ << float_t;
            offset_ += sizeof(float_t);
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::serialize(
        const double double_t)
{
    std::size_t align = alignment(align64_);
    std::size_t size_aligned = sizeof(double_t) + align;

    if (((end_ - offset_) >= size_aligned) || resize(size_aligned))
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = align64_;

        if (swap_bytes_)
        {
            const char* dst = reinterpret_cast<const char*>(&double_t);

            offset_++ << dst[7];
            offset_++ << dst[6];
            offset_++ << dst[5];
            offset_++ << dst[4];
            offset_++ << dst[3];
            offset_++ << dst[2];
            offset_++ << dst[1];
            offset_++ << dst[0];
        }
        else
        {
            offset_ << double_t;
            offset_ += sizeof(double_t);
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::serialize(
        const long double ldouble_t)
{
    std::size_t align = alignment(align64_);
    std::size_t size_aligned = sizeof(ldouble_t) + align;

    if (((end_ - offset_) >= size_aligned) || resize(size_aligned))
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = align64_;

        if (swap_bytes_)
        {
#if FASTCDR_HAVE_FLOAT128 && FASTCDR_SIZEOF_LONG_DOUBLE < 16
            __float128 tmp = ldouble_t;
            const char* dst = reinterpret_cast<const char*>(&tmp);
#elif FASTCDR_LONG_DOUBLE_HAS_PADDING
            char tmp[16];
            copy_long_double_value(ldouble_t, tmp);
            const char* dst = tmp;
#else
            const char* dst = reinterpret_cast<const char*>(&ldouble_t);
#endif // FASTCDR_HAVE_FLOAT128 && FASTCDR_SIZEOF_LONG_DOUBLE < 16
#if FASTCDR_HAVE_FLOAT128 || FASTCDR_SIZEOF_LONG_DOUBLE == 16
            offset_++ << dst[15];
            offset_++ << dst[14];
            offset_++ << dst[13];
            offset_++ << dst[12];
            offset_++ << dst[11];
            offset_++ << dst[10];
            offset_++ << dst[9];
            offset_++ << dst[8];
            offset_++ << dst[7];
            offset_++ << dst[6];
            offset_++ << dst[5];
            offset_++ << dst[4];
            offset_++ << dst[3];
            offset_++ << dst[2];
            offset_++ << dst[1];
            offset_++ << dst[0];
#else
#if FASTCDR_SIZEOF_LONG_DOUBLE == 8
            // Filled with 0's.
            offset_++ << static_cast<char>(0);
            offset_++ << static_cast<char>(0);
            offset_++ << static_cast<char>(0);
            offset_++ << static_cast<char>(0);
            offset_++ << static_cast<char>(0);
            offset_++ << static_cast<char>(0);
            offset_++ << static_cast<char>(0);
            offset_++ << static_cast<char>(0);
            offset_++ << dst[7];
            offset_++ << dst[6];
            offset_++ << dst[5];
            offset_++ << dst[4];
            offset_++ << dst[3];
            offset_++ << dst[2];
            offset_++ << dst[1];
            offset_++ << dst[0];
#else
#error unsupported long double type and no __float128 available
#endif // FASTCDR_SIZEOF_LONG_DOUBLE == 8
#endif // FASTCDR_HAVE_FLOAT128 || FASTCDR_SIZEOF_LONG_DOUBLE == 16
        }
        else
        {
#if FASTCDR_HAVE_FLOAT128 && FASTCDR_SIZEOF_LONG_DOUBLE < 16
            __float128 tmp = ldouble_t;
            offset_ << tmp;
            offset_ += 16;
#else
#if FASTCDR_SIZEOF_LONG_DOUBLE == 8
            offset_ << static_cast<long double>(0);
            offset_ += sizeof(ldouble_t);
#endif // FASTCDR_SIZEOF_LONG_DOUBLE == 8
#if FASTCDR_LONG_DOUBLE_HAS_PADDING
            char tmp[16];
            copy_long_double_value(ldouble_t, tmp);
            offset_.memcopy(tmp, sizeof(tmp));
            offset_ += sizeof(tmp);
#elif FASTCDR_SIZEOF_LONG_DOUBLE == 8 || FASTCDR_SIZEOF_LONG_DOUBLE == 16
            offset_ << ldouble_t;
            offset_ += sizeof(ldouble_t);
#else
#error unsupported long double type and no __float128 available
#endif // FASTCDR_SIZEOF_LONG_DOUBLE == 8 || FASTCDR_SIZEOF_LONG_DOUBLE == 16
#endif // FASTCDR_HAVE_FLOAT128 && FASTCDR_SIZEOF_LONG_DOUBLE < 16
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::serialize(
        const bool bool_t)
{
    if (((end_ - offset_) >= sizeof(std::uint8_t)) || resize(sizeof(std::uint8_t)))
    {
        // Save last datasize.
        last_data_size_ = sizeof(std::uint8_t);

        serialize_bool(bool_t);

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::serialize(
        char* string_t)
{
    return serialize(static_cast<const char*>(string_t));
}

Cdr& Cdr::serialize(
        const char* string_t)
{
    std::uint32_t length = 0;

    if (string_t != nullptr)
    {
        length = size_to_uint32(std::strlen(string_t)) + 1;
    }

    if (length > 0)
    {
        Cdr::state state_before_error(*this);
        serialize(length);

        if (((end_ - offset_) >= length) || resize(length))
        {
            // Save last datasize.
            last_data_size_ = sizeof(std::uint8_t);

            offset_.memcopy(string_t, length);
            offset_ += length;
        }
        else
        {
            set_state(state_before_error);
            throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
        }
    }
    else
    {
        serialize(length);
    }

    serialized_member_size_ = SERIALIZED_MEMBER_SIZE;

    return *this;
}

#if !FASTCDR_DISABLE_WSTRINGS
Cdr& Cdr::serialize(
        const wchar_t* string_t)
{
    std::uint32_t bytes_length = 0;
    std::size_t wstrlen = 0;

    if (string_t != nullptr)
    {
        wstrlen = std::wcslen(string_t);
        bytes_length = size_to_uint32(wstrlen * 2);
    }

    if (bytes_length > 0)
    {
        Cdr::state state_(*this);
        serialize(size_to_uint32(wstrlen));

        if (((end_ - offset_) >= bytes_length) || resize(bytes_length))
        {
            serialize_array(string_t, wstrlen);
        }
        else
        {
            set_state(state_);
            throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
        }
    }
    else
    {
        serialize(bytes_length);
    }

    return *this;
}

#endif // if !FASTCDR_DISABLE_WSTRINGS

Cdr& Cdr::serialize_array(
        const bool* bool_t,
        std::size_t num_elements)
{
    std::size_t total_size = sizeof(*bool_t) * num_elements;

    if (((end_ - offset_) >= total_size) || resize(total_size))
    {
        // Save last datasize.
        last_data_size_ = sizeof(*bool_t);

        for (std::size_t count = 0; count < num_elements; ++count)
        {
            serialize_bool(bool_t[count]);
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::serialize_array(
        const char* char_t,
        std::size_t num_elements)
{
    std::size_t total_size = sizeof(*char_t) * num_elements;

    if (((end_ - offset_) >= total_size) || resize(total_size))
    {
        // Save last datasize.
        last_data_size_ = sizeof(*char_t);

        offset_.memcopy(char_t, total_size);
        offset_ += total_size;
        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::serialize_array(
        const std::int16_t* short_t,
        std::size_t num_elements)
{
    if (num_elements == 0)
    {
        return *this;
    }

    std::size_t align = alignment(sizeof(*short_t));
    std::size_t total_size = sizeof(*short_t) * num_elements;
    std::size_t size_aligned = total_size + align;

    if (((end_ - offset_) >= size_aligned) || resize(size_aligned))
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = sizeof(*short_t);

        if (swap_bytes_)
        {
            const char* dst = reinterpret_cast<const char*>(short_t);
            const char* end = dst + total_size;

            for (; dst < end; dst += sizeof(*short_t))
            {
                offset_++ << dst[1];
                offset_++ << dst[0];
            }
        }
        else
        {
            offset_.memcopy(short_t, total_size);
            offset_ += total_size;
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::serialize_array(
        const std::int32_t* long_t,
        std::size_t num_elements)
{
    if (num_elements == 0)
    {
        return *this;
    }

    std::size_t align = alignment(sizeof(*long_t));
    std::size_t total_size = sizeof(*long_t) * num_elements;
    std::size_t size_aligned = total_size + align;

    if (((end_ - offset_) >= size_aligned) || resize(size_aligned))
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = sizeof(*long_t);

        if (swap_bytes_)
        {
            const char* dst = reinterpret_cast<const char*>(long_t);
            const char* end = dst + total_size;

            for (; dst < end; dst += sizeof(*long_t))
            {
                offset_++ << dst[3];
                offset_++ << dst[2];
                offset_++ << dst[1];
                offset_++ << dst[0];
            }
        }
        else
        {
            offset_.memcopy(long_t, total_size);
            offset_ += total_size;
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

#if !FASTCDR_DISABLE_WSTRINGS
Cdr& Cdr::serialize_array(
        const wchar_t* wchar,
        std::size_t num_elements)
{
    if (num_elements == 0)
    {
        return *this;
    }

    for (std::size_t count = 0; count < num_elements; ++count)
    {
        serialize(wchar[count]);
    }
    return *this;
}

#endif // if !FASTCDR_DISABLE_WSTRINGS

Cdr& Cdr::serialize_array(
        const std::int64_t* longlong_t,
        std::size_t num_elements)
{
    if (num_elements == 0)
    {
        return *this;
    }

    std::size_t align = alignment(align64_);
    std::size_t total_size = sizeof(*longlong_t) * num_elements;
    std::size_t size_aligned = total_size + align;

    if (((end_ - offset_) >= size_aligned) || resize(size_aligned))
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = align64_;

        if (swap_bytes_)
        {
            const char* dst = reinterpret_cast<const char*>(longlong_t);
            const char* end = dst + total_size;

            for (; dst < end; dst += sizeof(*longlong_t))
            {
                offset_++ << dst[7];
                offset_++ << dst[6];
                offset_++ << dst[5];
                offset_++ << dst[4];
                offset_++ << dst[3];
                offset_++ << dst[2];
                offset_++ << dst[1];
                offset_++ << dst[0];
            }
        }
        else
        {
            offset_.memcopy(longlong_t, total_size);
            offset_ += total_size;
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::serialize_array(
        const float* float_t,
        std::size_t num_elements)
{
    if (num_elements == 0)
    {
        return *this;
    }

    std::size_t align = alignment(sizeof(*float_t));
    std::size_t total_size = sizeof(*float_t) * num_elements;
    std::size_t size_aligned = total_size + align;

    if (((end_ - offset_) >= size_aligned) || resize(size_aligned))
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = sizeof(*float_t);

        if (swap_bytes_)
        {
            const char* dst = reinterpret_cast<const char*>(float_t);
            const char* end = dst + total_size;

            for (; dst < end; dst += sizeof(*float_t))
            {
                offset_++ << dst[3];
                offset_++ << dst[2];
                offset_++ << dst[1];
                offset_++ << dst[0];
            }
        }
        else
        {
            offset_.memcopy(float_t, total_size);
            offset_ += total_size;
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::serialize_array(
        const double* double_t,
        std::size_t num_elements)
{
    if (num_elements == 0)
    {
        return *this;
    }

    std::size_t align = alignment(align64_);
    std::size_t total_size = sizeof(*double_t) * num_elements;
    std::size_t size_aligned = total_size + align;

    if (((end_ - offset_) >= size_aligned) || resize(size_aligned))
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = align64_;

        if (swap_bytes_)
        {
            const char* dst = reinterpret_cast<const char*>(double_t);
            const char* end = dst + total_size;

            for (; dst < end; dst += sizeof(*double_t))
            {
                offset_++ << dst[7];
                offset_++ << dst[6];
                offset_++ << dst[5];
                offset_++ << dst[4];
                offset_++ << dst[3];
                offset_++ << dst[2];
                offset_++ << dst[1];
                offset_++ << dst[0];
            }
        }
        else
        {
            offset_.memcopy(double_t, total_size);
            offset_ += total_size;
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::serialize_array(
        const long double* ldouble_t,
        std::size_t num_elements)
{
    if (num_elements == 0)
    {
        return *this;
    }

    std::size_t align = alignment(align64_);
    // Fix for Windows ( long doubles only store 8 bytes )
    std::size_t total_size = 16 * num_elements; // sizeof(*ldouble_t)
    std::size_t size_aligned = total_size + align;

    if (((end_ - offset_) >= size_aligned) || resize(size_aligned))
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = align64_;

#if FASTCDR_HAVE_FLOAT128 && FASTCDR_SIZEOF_LONG_DOUBLE < 16
        if (swap_bytes_)
        {
            for (std::size_t i = 0; i < num_elements; ++i, ++ldouble_t)
            {
                __float128 tmp = *ldouble_t;
                const char* dst = reinterpret_cast<const char*>(&tmp);
                offset_++ << dst[15];
                offset_++ << dst[14];
                offset_++ << dst[13];
                offset_++ << dst[12];
                offset_++ << dst[11];
                offset_++ << dst[10];
                offset_++ << dst[9];
                offset_++ << dst[8];
                offset_++ << dst[7];
                offset_++ << dst[6];
                offset_++ << dst[5];
                offset_++ << dst[4];
                offset_++ << dst[3];
                offset_++ << dst[2];
                offset_++ << dst[1];
                offset_++ << dst[0];
            }
        }
        else
        {
            for (std::size_t i = 0; i < num_elements; ++i, ++ldouble_t)
            {
                __float128 tmp = *ldouble_t;
                offset_ << tmp;
                offset_ += 16;
            }
        }
#elif FASTCDR_LONG_DOUBLE_HAS_PADDING
        for (std::size_t i = 0; i < num_elements; ++i)
        {
            char tmp[16];
            copy_long_double_value(ldouble_t[i], tmp);
            if (swap_bytes_)
            {
                for (std::size_t byte = sizeof(tmp); byte > 0; --byte)
                {
                    offset_++ << tmp[byte - 1];
                }
            }
            else
            {
                offset_.memcopy(tmp, sizeof(tmp));
                offset_ += sizeof(tmp);
            }
        }
#else
#if FASTCDR_SIZEOF_LONG_DOUBLE == 8 || FASTCDR_SIZEOF_LONG_DOUBLE == 16
        if (swap_bytes_)
        {
            const char* dst = reinterpret_cast<const char*>(ldouble_t);
            const char* end = dst + total_size;

            for (; dst < end; dst += sizeof(*ldouble_t))
            {
#if FASTCDR_SIZEOF_LONG_DOUBLE == 16
                offset_++ << dst[15];
                offset_++ << dst[14];
                offset_++ << dst[13];
                offset_++ << dst[12];
                offset_++ << dst[11];
                offset_++ << dst[10];
                offset_++ << dst[9];
                offset_++ << dst[8];
#else
                offset_++ << static_cast<char>(0);
                offset_++ << static_cast<char>(0);
                offset_++ << static_cast<char>(0);
                offset_++ << static_cast<char>(0);
                offset_++ << static_cast<char>(0);
                offset_++ << static_cast<char>(0);
                offset_++ << static_cast<char>(0);
                offset_++ << static_cast<char>(0);
#endif // FASTCDR_SIZEOF_LONG_DOUBLE == 16
                offset_++ << dst[7];
                offset_++ << dst[6];
                offset_++ << dst[5];
                offset_++ << dst[4];
                offset_++ << dst[3];
                offset_++ << dst[2];
                offset_++ << dst[1];
                offset_++ << dst[0];
            }
        }
        else
        {
#if FASTCDR_SIZEOF_LONG_DOUBLE == 16
            offset_.memcopy(ldouble_t, total_size);
            offset_ += total_size;
#else
            for (std::size_t i = 0; i < num_elements; ++i)
            {
                offset_ << static_cast<long double>(0);
                offset_ += 8;
                offset_ << ldouble_t[i];
                offset_ += 8;
            }
#endif // FASTCDR_SIZEOF_LONG_DOUBLE == 16
        }
#else
#error unsupported long double type and no __float128 available
#endif // FASTCDR_SIZEOF_LONG_DOUBLE == 8 || FASTCDR_SIZEOF_LONG_DOUBLE == 16
#endif // FASTCDR_HAVE_FLOAT128 && FASTCDR_SIZEOF_LONG_DOUBLE < 16

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::deserialize(
        char& char_t)
{
    if ((end_ - offset_) >= sizeof(char_t))
    {
        // Save last datasize.
        last_data_size_ = sizeof(char_t);

        if (!fake_mode_)
        {
            offset_++ >> char_t;
        }
        else
        {
            offset_++;
        }
        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::deserialize(
        std::int16_t& short_t)
{
    std::size_t align = alignment(sizeof(short_t));
    std::size_t size_aligned = sizeof(short_t) + align;

    if ((end_ - offset_) >= size_aligned)
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = sizeof(short_t);

        if (!fake_mode_)
        {
            if (swap_bytes_)
            {
                char* dst = reinterpret_cast<char*>(&short_t);

                offset_++ >> dst[1];
                offset_++ >> dst[0];
            }
            else
            {
                offset_ >> short_t;
                offset_ += sizeof(short_t);
            }
        }
        else
        {
            offset_ += sizeof(short_t);
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::deserialize(
        std::int32_t& long_t)
{
    std::size_t align = alignment(sizeof(long_t));
    std::size_t size_aligned = sizeof(long_t) + align;

    if ((end_ - offset_) >= size_aligned)
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = sizeof(long_t);

        if (!fake_mode_)
        {
            if (swap_bytes_)
            {
                char* dst = reinterpret_cast<char*>(&long_t);

                offset_++ >> dst[3];
                offset_++ >> dst[2];
                offset_++ >> dst[1];
                offset_++ >> dst[0];
            }
            else
            {
                offset_ >> long_t;
                offset_ += sizeof(long_t);
            }
        }
        else
        {
            offset_ += sizeof(long_t);
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::deserialize(
        std::int64_t& longlong_t)
{
    std::size_t align = alignment(align64_);
    std::size_t size_aligned = sizeof(longlong_t) + align;

    if ((end_ - offset_) >= size_aligned)
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = align64_;

        if (!fake_mode_)
        {
            if (swap_bytes_)
            {
                char* dst = reinterpret_cast<char*>(&longlong_t);

                offset_++ >> dst[7];
                offset_++ >> dst[6];
                offset_++ >> dst[5];
                offset_++ >> dst[4];
                offset_++ >> dst[3];
                offset_++ >> dst[2];
                offset_++ >> dst[1];
                offset_++ >> dst[0];
            }
            else
            {
                offset_ >> longlong_t;
                offset_ += sizeof(longlong_t);
            }
        }
        else
        {
            offset_ += sizeof(longlong_t);
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::deserialize(
        float& float_t)
{
    std::size_t align = alignment(sizeof(float_t));
    std::size_t size_aligned = sizeof(float_t) + align;

    if ((end_ - offset_) >= size_aligned)
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = sizeof(float_t);

        if (!fake_mode_)
        {
            if (swap_bytes_)
            {
                char* dst = reinterpret_cast<char*>(&float_t);

                offset_++ >> dst[3];
                offset_++ >> dst[2];
                offset_++ >> dst[1];
                offset_++ >> dst[0];
            }
            else
            {
                offset_ >> float_t;
                offset_ += sizeof(float_t);
            }
        }
        else
        {
            offset_ += sizeof(float_t);
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::deserialize(
        double& double_t)
{
    std::size_t align = alignment(align64_);
    std::size_t size_aligned = sizeof(double_t) + align;

    if ((end_ - offset_) >= size_aligned)
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = align64_;

        if (!fake_mode_)
        {
            if (swap_bytes_)
            {
                char* dst = reinterpret_cast<char*>(&double_t);

                offset_++ >> dst[7];
                offset_++ >> dst[6];
                offset_++ >> dst[5];
                offset_++ >> dst[4];
                offset_++ >> dst[3];
                offset_++ >> dst[2];
                offset_++ >> dst[1];
                offset_++ >> dst[0];
            }
            else
            {
                offset_ >> double_t;
                offset_ += sizeof(double_t);
            }
        }
        else
        {
            offset_ += sizeof(double_t);
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::deserialize(
        long double& ldouble_t)
{
    std::size_t align = alignment(align64_);
    // Fix for Windows ( long doubles only store 8 bytes )
    std::size_t size_aligned = 16 + align;

    if ((end_ - offset_) >= size_aligned)
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = align64_;

        if (!fake_mode_)
        {
            if (swap_bytes_)
            {
#if FASTCDR_HAVE_FLOAT128 && FASTCDR_SIZEOF_LONG_DOUBLE < 16
                __float128 tmp = ldouble_t;
                char* dst = reinterpret_cast<char*>(&tmp);
#else
                char* dst = reinterpret_cast<char*>(&ldouble_t);
#endif // FASTCDR_HAVE_FLOAT128 && FASTCDR_SIZEOF_LONG_DOUBLE < 16
#if FASTCDR_HAVE_FLOAT128 || FASTCDR_SIZEOF_LONG_DOUBLE == 16
                offset_++ >> dst[15];
                offset_++ >> dst[14];
                offset_++ >> dst[13];
                offset_++ >> dst[12];
                offset_++ >> dst[11];
                offset_++ >> dst[10];
                offset_++ >> dst[9];
                offset_++ >> dst[8];
                offset_++ >> dst[7];
                offset_++ >> dst[6];
                offset_++ >> dst[5];
                offset_++ >> dst[4];
                offset_++ >> dst[3];
                offset_++ >> dst[2];
                offset_++ >> dst[1];
                offset_++ >> dst[0];
#if FASTCDR_HAVE_FLOAT128 && FASTCDR_SIZEOF_LONG_DOUBLE < 16
                ldouble_t = static_cast<long double>(tmp);
#endif // FASTCDR_HAVE_FLOAT128 && FASTCDR_SIZEOF_LONG_DOUBLE < 16
#else
#if FASTCDR_SIZEOF_LONG_DOUBLE == 8
                offset_ += 8;
                offset_++ >> dst[7];
                offset_++ >> dst[6];
                offset_++ >> dst[5];
                offset_++ >> dst[4];
                offset_++ >> dst[3];
                offset_++ >> dst[2];
                offset_++ >> dst[1];
                offset_++ >> dst[0];
#else
#error unsupported long double type and no __float128 available
#endif // FASTCDR_SIZEOF_LONG_DOUBLE == 8
#endif // FASTCDR_HAVE_FLOAT128 || FASTCDR_SIZEOF_LONG_DOUBLE == 16
            }
            else
            {
#if FASTCDR_HAVE_FLOAT128 && FASTCDR_SIZEOF_LONG_DOUBLE < 16
                __float128 tmp;
                offset_ >> tmp;
                offset_ += 16;
                ldouble_t = static_cast<long double>(tmp);
#else
#if FASTCDR_SIZEOF_LONG_DOUBLE == 8 || FASTCDR_SIZEOF_LONG_DOUBLE == 16
#if FASTCDR_SIZEOF_LONG_DOUBLE == 8
                offset_ += 8;
#endif // FASTCDR_SIZEOF_LONG_DOUBLE == 8
                offset_ >> ldouble_t;
                offset_ += sizeof(ldouble_t);
#endif // FASTCDR_SIZEOF_LONG_DOUBLE == 8 || FASTCDR_SIZEOF_LONG_DOUBLE == 16
#endif // FASTCDR_HAVE_FLOAT128 && FASTCDR_SIZEOF_LONG_DOUBLE < 16
            }
        }
        else
        {
#if FASTCDR_HAVE_FLOAT128 && FASTCDR_SIZEOF_LONG_DOUBLE < 16
            offset_ += 16;
#else
#if FASTCDR_SIZEOF_LONG_DOUBLE == 8 || FASTCDR_SIZEOF_LONG_DOUBLE == 16
#if FASTCDR_SIZEOF_LONG_DOUBLE == 8
            offset_ += 8;
#endif // FASTCDR_SIZEOF_LONG_DOUBLE == 8
            offset_ += sizeof(ldouble_t);
#endif // FASTCDR_SIZEOF_LONG_DOUBLE == 8 || FASTCDR_SIZEOF_LONG_DOUBLE == 16
#endif // FASTCDR_HAVE_FLOAT128 && FASTCDR_SIZEOF_LONG_DOUBLE < 16
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::deserialize(
        bool& bool_t)
{
    std::uint8_t value = 0;

    if ((end_ - offset_) >= sizeof(std::uint8_t))
    {
        // Save last datasize.
        last_data_size_ = sizeof(std::uint8_t);

        if (!fake_mode_)
        {
            offset_++ >> value;

            if (value == 1)
            {
                bool_t = true;
                return *this;
            }
            else if (value == 0)
            {
                bool_t = false;
                return *this;
            }
        }
        else
        {
            offset_++;
            return *this;
        }

        throw BadParamException("Unexpected byte value in Cdr::deserialize(bool), expected 0 or 1");
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::deserialize(
        char*& string_t)
{
    std::uint32_t length = 0;
    Cdr::state state_before_error(*this);

    deserialize_framing(length);

    if (length == 0)
    {
        string_t = nullptr;
        return *this;
    }
    else if ((end_ - offset_) >= length)
    {
        // Save last datasize.
        last_data_size_ = sizeof(std::uint8_t);

        // Allocate memory.
        if (!fake_mode_)
        {
            string_t =
                    reinterpret_cast<char*>(std::calloc(length + ((&offset_)[length - 1] == '\0' ? 0 : 1),
                    sizeof(char)));
            std::memcpy(string_t, &offset_, length);
        }
        offset_ += length;
        return *this;
    }

    set_state(state_before_error);
    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

#if !FASTCDR_DISABLE_WSTRINGS
Cdr& Cdr::deserialize(
        wchar_t*& string_t)
{
    std::uint32_t length = 0;
    Cdr::state state_before_error(*this);

    deserialize_framing(length);

    if (length == 0)
    {
        string_t = nullptr;
        return *this;
    }
    else if ((end_ - offset_) / 2 >= length)
    {
        // Save last datasize.
        last_data_size_ = sizeof(std::uint16_t);

        if (!fake_mode_)
        {
            // Allocate memory.
            string_t = reinterpret_cast<wchar_t*>(std::calloc(length + 1, sizeof(wchar_t))); // WStrings never serialize terminating zero

            deserialize_array(string_t, length);
        }
        else
        {
            offset_ += static_cast<std::size_t>(length) * 2;
        }

        return *this;
    }

    set_state(state_before_error);
    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

#endif // if !FASTCDR_DISABLE_WSTRINGS

Cdr& Cdr::deserialize(
        char*& string_t,
        CdrTryConstructFlag consistency_flag,
        std::uint32_t max_length)
{
    std::uint32_t length {0};
    Cdr::state state_before_error(*this);

    deserialize_framing(length);

    if (length == 0)
    {
        string_t = nullptr;
        return *this;
    }
    if ((end_ - offset_) >= length)
    {
        // Number of visible characters, i.e. excluding the terminating null character when the
        // encoder serialized one. The consistency policy is applied to this value because
        // `max_length` bounds the characters the destination type can hold.
        std::uint32_t visible_length {length};

        if ((&offset_)[length - 1] == '\0')
        {
            --visible_length;
        }

        std::uint32_t length_to_read {visible_length};

        if (visible_length > max_length)
        {
            switch (consistency_flag)
            {
                case CdrTryConstructFlag::FAIL:
                    set_state(state_before_error);
                    throw BadParamException(
                              "Deserialized string length exceeds the maximum length allowed by the destination type");
                case CdrTryConstructFlag::DEFAULT_VALUE:
                    length_to_read = 0;
                    break;
                case CdrTryConstructFlag::TRIM:
                    length_to_read = max_length;
                    break;
            }
        }

        // Save last datasize.
        last_data_size_ = sizeof(std::uint8_t);

        if (!fake_mode_)
        {
            // Allocate memory. The extra byte always reserved for the terminating null character
            // is zeroed by calloc, so the result is null-terminated whether or not the stream
            // carried a terminator and whether or not the string was trimmed. A string with no
            // characters to keep becomes an empty string, as with the std::string overload.
            string_t = reinterpret_cast<char*>(std::calloc(length_to_read + 1, sizeof(char)));
            std::memcpy(string_t, &offset_, length_to_read);
        }
        offset_ += length;
        return *this;
    }

    set_state(state_before_error);
    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

#if !FASTCDR_DISABLE_WSTRINGS
Cdr& Cdr::deserialize(
        wchar_t*& string_t,
        CdrTryConstructFlag consistency_flag,
        std::uint32_t max_length)
{

    std::uint32_t length = 0;
    Cdr::state state_before_error(*this);

    deserialize_framing(length);

    if (length == 0)
    {
        string_t = nullptr;
        return *this;
    }
    else if ((end_ - offset_) / 2 >= length)
    {
        std::uint32_t length_to_read {length};

        if (length > max_length)
        {
            switch (consistency_flag)
            {
                case CdrTryConstructFlag::FAIL:
                    set_state(state_before_error);
                    throw BadParamException(
                              "Deserialized wide string length exceeds the maximum length allowed by the destination type");
                case CdrTryConstructFlag::DEFAULT_VALUE:
                    length_to_read = 0;
                    break;
                case CdrTryConstructFlag::TRIM:
                    length_to_read = max_length;
                    break;
            }
        }

        // Save last datasize.
        last_data_size_ = sizeof(std::uint16_t);

        if (!fake_mode_)
        {
            // Allocate memory. WStrings never serialize the terminating zero, so the extra
            // character zeroed by calloc terminates the result. A string with no characters to
            // keep becomes an empty string, as with the std::wstring overload.
            string_t = reinterpret_cast<wchar_t*>(std::calloc(length_to_read + 1, sizeof(wchar_t)));

            deserialize_array(string_t, length_to_read);

            offset_ += static_cast<std::size_t>(length - length_to_read) * 2;
        }
        else
        {
            offset_ += static_cast<std::size_t>(length) * 2;
        }

        return *this;
    }

    set_state(state_before_error);
    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

#endif // if !FASTCDR_DISABLE_WSTRINGS

const char* Cdr::read_string(
        std::uint32_t& length)
{
    length = (std::numeric_limits<std::uint32_t>::max)();
    return read_string(length, CdrTryConstructFlag::FAIL);
}

#if !FASTCDR_DISABLE_WSTRINGS
const std::wstring Cdr::read_wstring(
        std::uint32_t& length)
{
    length = (std::numeric_limits<std::uint32_t>::max)();
    return read_wstring(length, CdrTryConstructFlag::FAIL);
}

#endif // if !FASTCDR_DISABLE_WSTRINGS

const char* Cdr::read_string(
        std::uint32_t& length,
        CdrTryConstructFlag consistency_flag)
{
    const char* ret_value = "";
    std::uint32_t read_length {0};
    state state_before_error(*this);

    deserialize_framing(read_length);

    if (read_length == 0)
    {
        length = 0;
        return ret_value;
    }
    else if ((end_ - offset_) >= read_length)
    {
        // Number of visible characters, i.e. excluding the terminating null character when the
        // encoder serialized one. The consistency policy is applied to this value because
        // `length` bounds the characters the destination type can hold.
        std::uint32_t visible_length {read_length};

        if ((&offset_)[read_length - 1] == '\0')
        {
            --visible_length;
        }

        std::uint32_t length_to_read {visible_length};

        if (visible_length > length)
        {
            switch (consistency_flag)
            {
                case CdrTryConstructFlag::FAIL:
                    set_state(state_before_error);
                    throw BadParamException(
                              "Deserialized string length exceeds the maximum length allowed by the destination type");
                case CdrTryConstructFlag::DEFAULT_VALUE:
                    length_to_read = 0;
                    break;
                case CdrTryConstructFlag::TRIM:
                    length_to_read = length;
                    break;
            }
        }

        // Save last datasize.
        last_data_size_ = sizeof(std::uint8_t);

        // In fake mode the stream is only consumed, so the returned pointer is left empty and the
        // reported length must be zero to stay consistent with it.
        length = fake_mode_ ? 0 : length_to_read;

        if (length > 0)
        {
            ret_value = &offset_;
        }

        offset_ += read_length;
        return ret_value;
    }

    set_state(state_before_error);
    throw exception::NotEnoughMemoryException(
              exception::NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

#if !FASTCDR_DISABLE_WSTRINGS
const std::wstring Cdr::read_wstring(
        std::uint32_t& length,
        CdrTryConstructFlag consistency_flag)
{
    std::wstring ret_value = L"";
    std::uint32_t read_length {0};
    state state_(*this);

    deserialize_framing(read_length);

    // Use read_length instead of the bytes length to avoid overflow.
    if (read_length == 0)
    {
        return ret_value;
    }
    else if (read_length <= (end_ - offset_) / 2)
    {
        std::uint32_t length_to_read {read_length};

        if (read_length > length)
        {
            switch (consistency_flag)
            {
                case CdrTryConstructFlag::FAIL:
                    set_state(state_);
                    throw BadParamException(
                              "Deserialized wstring length exceeds the maximum length allowed by the destination type");
                case CdrTryConstructFlag::DEFAULT_VALUE:
                    length_to_read = 0;
                    break;
                case CdrTryConstructFlag::TRIM:
                    length_to_read = length;
                    break;
            }
        }

        // Save last datasize.
        last_data_size_ = sizeof(std::uint16_t);

        // In fake mode the stream is only consumed, so the returned string is left empty and the
        // reported length must be zero to stay consistent with it.
        length = fake_mode_ ? 0 : length_to_read;

        if (!fake_mode_)
        {
            if (length_to_read > 0)
            {
                ret_value.resize(length);
                deserialize_array(const_cast<wchar_t*>(ret_value.c_str()), length);
                if (ret_value[length - 1] == L'\0')
                {
                    --length;
                    ret_value.erase(length);
                }
            }
            offset_ += static_cast<std::size_t>(read_length - length_to_read) * 2;
        }
        else
        {
            offset_ += static_cast<std::size_t>(read_length) * 2;
        }
        return ret_value;
    }

    set_state(state_);
    throw exception::NotEnoughMemoryException(
              exception::NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

#endif // if !FASTCDR_DISABLE_WSTRINGS

Cdr& Cdr::deserialize_array(
        bool* bool_t,
        std::size_t num_elements)
{
    std::size_t total_size = sizeof(*bool_t) * num_elements;

    if ((end_ - offset_) >= total_size)
    {
        // Save last datasize.
        last_data_size_ = sizeof(*bool_t);

        if (!fake_mode_)
        {
            for (std::size_t count = 0; count < num_elements; ++count)
            {
                std::uint8_t value = 0;
                offset_++ >> value;

                if (value == 1)
                {
                    bool_t[count] = true;
                }
                else if (value == 0)
                {
                    bool_t[count] = false;
                }
            }
        }
        else
        {
            offset_ += num_elements;
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::deserialize_array(
        char* char_t,
        std::size_t num_elements)
{
    std::size_t total_size = sizeof(*char_t) * num_elements;

    if ((end_ - offset_) >= total_size)
    {
        // Save last datasize.
        last_data_size_ = sizeof(*char_t);

        if (!fake_mode_)
        {
            offset_.rmemcopy(char_t, total_size);
        }
        offset_ += total_size;
        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::deserialize_array(
        std::int16_t* short_t,
        std::size_t num_elements)
{
    if (num_elements == 0)
    {
        return *this;
    }

    std::size_t align = alignment(sizeof(*short_t));
    std::size_t total_size = sizeof(*short_t) * num_elements;
    std::size_t size_aligned = total_size + align;

    if ((end_ - offset_) >= size_aligned)
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = sizeof(*short_t);

        if (!fake_mode_)
        {
            if (swap_bytes_)
            {
                char* dst = reinterpret_cast<char*>(short_t);
                char* end = dst + total_size;

                for (; dst < end; dst += sizeof(*short_t))
                {
                    offset_++ >> dst[1];
                    offset_++ >> dst[0];
                }
            }
            else
            {
                offset_.rmemcopy(short_t, total_size);
                offset_ += total_size;
            }
        }
        else
        {
            offset_ += total_size;
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::deserialize_array(
        std::int32_t* long_t,
        std::size_t num_elements)
{
    if (num_elements == 0)
    {
        return *this;
    }

    std::size_t align = alignment(sizeof(*long_t));
    std::size_t total_size = sizeof(*long_t) * num_elements;
    std::size_t size_aligned = total_size + align;

    if ((end_ - offset_) >= size_aligned)
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = sizeof(*long_t);

        if (!fake_mode_)
        {
            if (swap_bytes_)
            {
                char* dst = reinterpret_cast<char*>(long_t);
                char* end = dst + total_size;

                for (; dst < end; dst += sizeof(*long_t))
                {
                    offset_++ >> dst[3];
                    offset_++ >> dst[2];
                    offset_++ >> dst[1];
                    offset_++ >> dst[0];
                }
            }
            else
            {
                offset_.rmemcopy(long_t, total_size);
                offset_ += total_size;
            }
        }
        else
        {
            offset_ += total_size;
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

#if !FASTCDR_DISABLE_WSTRINGS
Cdr& Cdr::deserialize_array(
        wchar_t* wchar,
        std::size_t num_elements)
{
    if (num_elements == 0)
    {
        return *this;
    }

    std::uint16_t value;
    for (std::size_t count = 0; count < num_elements; ++count)
    {
        deserialize(value);
        wchar[count] = static_cast<wchar_t>(value);
    }
    return *this;
}

#endif // if !FASTCDR_DISABLE_WSTRINGS

Cdr& Cdr::deserialize_array(
        std::int64_t* longlong_t,
        std::size_t num_elements)
{
    if (num_elements == 0)
    {
        return *this;
    }

    std::size_t align = alignment(align64_);
    std::size_t total_size = sizeof(*longlong_t) * num_elements;
    std::size_t size_aligned = total_size + align;

    if ((end_ - offset_) >= size_aligned)
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = align64_;

        if (!fake_mode_)
        {
            if (swap_bytes_)
            {
                char* dst = reinterpret_cast<char*>(longlong_t);
                char* end = dst + total_size;

                for (; dst < end; dst += sizeof(*longlong_t))
                {
                    offset_++ >> dst[7];
                    offset_++ >> dst[6];
                    offset_++ >> dst[5];
                    offset_++ >> dst[4];
                    offset_++ >> dst[3];
                    offset_++ >> dst[2];
                    offset_++ >> dst[1];
                    offset_++ >> dst[0];
                }
            }
            else
            {
                offset_.rmemcopy(longlong_t, total_size);
                offset_ += total_size;
            }
        }
        else
        {
            offset_ += total_size;
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::deserialize_array(
        float* float_t,
        std::size_t num_elements)
{
    if (num_elements == 0)
    {
        return *this;
    }

    std::size_t align = alignment(sizeof(*float_t));
    std::size_t total_size = sizeof(*float_t) * num_elements;
    std::size_t size_aligned = total_size + align;

    if ((end_ - offset_) >= size_aligned)
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = sizeof(*float_t);

        if (!fake_mode_)
        {
            if (swap_bytes_)
            {
                char* dst = reinterpret_cast<char*>(float_t);
                char* end = dst + total_size;

                for (; dst < end; dst += sizeof(*float_t))
                {
                    offset_++ >> dst[3];
                    offset_++ >> dst[2];
                    offset_++ >> dst[1];
                    offset_++ >> dst[0];
                }
            }
            else
            {
                offset_.rmemcopy(float_t, total_size);
                offset_ += total_size;
            }
        }
        else
        {
            offset_ += total_size;
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::deserialize_array(
        double* double_t,
        std::size_t num_elements)
{
    if (num_elements == 0)
    {
        return *this;
    }

    std::size_t align = alignment(align64_);
    std::size_t total_size = sizeof(*double_t) * num_elements;
    std::size_t size_aligned = total_size + align;

    if ((end_ - offset_) >= size_aligned)
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = align64_;

        if (!fake_mode_)
        {
            if (swap_bytes_)
            {
                char* dst = reinterpret_cast<char*>(double_t);
                char* end = dst + total_size;

                for (; dst < end; dst += sizeof(*double_t))
                {
                    offset_++ >> dst[7];
                    offset_++ >> dst[6];
                    offset_++ >> dst[5];
                    offset_++ >> dst[4];
                    offset_++ >> dst[3];
                    offset_++ >> dst[2];
                    offset_++ >> dst[1];
                    offset_++ >> dst[0];
                }
            }
            else
            {
                offset_.rmemcopy(double_t, total_size);
                offset_ += total_size;
            }
        }
        else
        {
            offset_ += total_size;
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::deserialize_array(
        long double* ldouble_t,
        std::size_t num_elements)
{
    if (num_elements == 0)
    {
        return *this;
    }

    std::size_t align = alignment(align64_);
    // Fix for Windows ( long doubles only store 8 bytes )
    std::size_t total_size = 16 * num_elements;
    std::size_t size_aligned = total_size + align;

    if ((end_ - offset_) >= size_aligned)
    {
        // Align and save last datasize.
        make_alignment(align);
        last_data_size_ = align64_;

        if (!fake_mode_)
        {
#if FASTCDR_HAVE_FLOAT128 && FASTCDR_SIZEOF_LONG_DOUBLE < 16
            if (swap_bytes_)
            {
                for (std::size_t i = 0; i < num_elements; ++i)
                {
                    __float128 tmp;
                    char* dst = reinterpret_cast<char*>(&tmp);
                    offset_++ >> dst[15];
                    offset_++ >> dst[14];
                    offset_++ >> dst[13];
                    offset_++ >> dst[12];
                    offset_++ >> dst[11];
                    offset_++ >> dst[10];
                    offset_++ >> dst[9];
                    offset_++ >> dst[8];
                    offset_++ >> dst[7];
                    offset_++ >> dst[6];
                    offset_++ >> dst[5];
                    offset_++ >> dst[4];
                    offset_++ >> dst[3];
                    offset_++ >> dst[2];
                    offset_++ >> dst[1];
                    offset_++ >> dst[0];
                    ldouble_t[i] = static_cast<long double>(tmp);
                }
            }
            else
            {
                for (std::size_t i = 0; i < num_elements; ++i)
                {
                    __float128 tmp;
                    offset_ >> tmp;
                    offset_ += 16;
                    ldouble_t[i] = static_cast<long double>(tmp);
                }
            }
#else
#if FASTCDR_SIZEOF_LONG_DOUBLE == 8 || FASTCDR_SIZEOF_LONG_DOUBLE == 16
            if (swap_bytes_)
            {
                char* dst = reinterpret_cast<char*>(ldouble_t);
                char* end = dst + num_elements * sizeof(*ldouble_t);

                for (; dst < end; dst += sizeof(*ldouble_t))
                {
#if FASTCDR_SIZEOF_LONG_DOUBLE == 16
                    offset_++ >> dst[15];
                    offset_++ >> dst[14];
                    offset_++ >> dst[13];
                    offset_++ >> dst[12];
                    offset_++ >> dst[11];
                    offset_++ >> dst[10];
                    offset_++ >> dst[9];
                    offset_++ >> dst[8];
#else
                    offset_ += 8;
#endif // FASTCDR_SIZEOF_LONG_DOUBLE == 16
                    offset_++ >> dst[7];
                    offset_++ >> dst[6];
                    offset_++ >> dst[5];
                    offset_++ >> dst[4];
                    offset_++ >> dst[3];
                    offset_++ >> dst[2];
                    offset_++ >> dst[1];
                    offset_++ >> dst[0];
                }
            }
            else
            {
#if FASTCDR_SIZEOF_LONG_DOUBLE == 16
                offset_.rmemcopy(ldouble_t, total_size);
                offset_ += total_size;
#else
                for (std::size_t i = 0; i < num_elements; ++i)
                {
                    offset_ += 8; // ignore first 8 bytes
                    offset_ >> ldouble_t[i];
                    offset_ += 8;
                }
#endif // FASTCDR_SIZEOF_LONG_DOUBLE == 16
            }
#endif // FASTCDR_SIZEOF_LONG_DOUBLE == 8 || FASTCDR_SIZEOF_LONG_DOUBLE == 16
#endif // FASTCDR_HAVE_FLOAT128 && FASTCDR_SIZEOF_LONG_DOUBLE < 16
        }
        else
        {
            // Long doubles always occupy 16 bytes on the wire, regardless of the platform's
            // sizeof(long double), so the whole array is skipped with a single jump.
            offset_ += total_size;
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

Cdr& Cdr::begin_serialize_type(
        Cdr::state& current_state,
        EncodingAlgorithmFlag type_encoding)
{
    return (this->*begin_serialize_type_)(current_state, type_encoding);
}

Cdr& Cdr::end_serialize_type(
        Cdr::state& current_state)
{
    return (this->*end_serialize_type_)(current_state);
}

namespace {

// Number of nested deserialize_type() calls on this thread, across all Cdr objects.
// Each call compares it with the limit of the Cdr object doing the deserialization,
// so remote input cannot nest types until the stack overflows.
thread_local std::uint32_t deserialization_depth = 0;

struct DeserializationDepthGuard
{
    explicit DeserializationDepthGuard(
            std::uint32_t max_depth)
    {
        if (deserialization_depth >= max_depth)
        {
            throw eprosima::fastcdr::exception::BadParamException("Maximum deserialization depth exceeded");
        }
        deserialization_depth++;
    }

    ~DeserializationDepthGuard()
    {
        deserialization_depth--;
    }

};

} // namespace

Cdr& Cdr::deserialize_type(
        EncodingAlgorithmFlag type_encoding,
        std::function<bool (Cdr&, const MemberId&)> functor)
{
    DeserializationDepthGuard guard(max_deserialization_depth_);
    return (this->*deserialize_type_)(type_encoding, functor);
}

Cdr& Cdr::operator <<(
        const MemberId& member_id)
{
    if (next_member_id_ != MEMBER_ID_INVALID)
    {
        throw exception::BadParamException("Member id already set and not encoded");
    }

    next_member_id_ = member_id;
    return *this;
}

inline void Cdr::serialize_bool(
        bool bool_t)
{
#if FASTCDR_STRICT_BOOL
    offset_++ <<  static_cast<std::uint8_t>(normalize_bool(bool_t));
#else
    offset_++ << (bool_t ? static_cast<std::uint8_t>(1) : static_cast<std::uint8_t>(0));
#endif // if FASTCDR_STRICT_BOOL
}

Cdr& Cdr::serialize_bool_array(
        const std::vector<bool>& vector_t)
{
    state state_before_error(*this);

    std::size_t total_size = vector_t.size() * sizeof(bool);

    if (((end_ - offset_) >= total_size) || resize(total_size))
    {
        // Save last datasize.
        last_data_size_ = sizeof(bool);

        for (std::size_t count = 0; count < vector_t.size(); ++count)
        {
            serialize_bool(vector_t[count]);
        }
    }
    else
    {
        set_state(state_before_error);
        throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
    }

    return *this;
}

Cdr& Cdr::serialize_bool_sequence(
        const std::vector<bool>& vector_t)
{
    state state_before_error(*this);

    *this << static_cast<std::int32_t>(vector_t.size());

    std::size_t total_size = vector_t.size() * sizeof(bool);

    if (((end_ - offset_) >= total_size) || resize(total_size))
    {
        // Save last datasize.
        last_data_size_ = sizeof(bool);

        for (std::size_t count = 0; count < vector_t.size(); ++count)
        {
            serialize_bool(vector_t[count]);
        }
    }
    else
    {
        set_state(state_before_error);
        throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
    }

    if (CdrVersion::XCDRv2 == cdr_version_)
    {
        serialized_member_size_ = SERIALIZED_MEMBER_SIZE;
    }

    return *this;
}

Cdr& Cdr::deserialize_bool_array(
        std::vector<bool>& vector_t)
{
    state state_before_error(*this);

    std::size_t total_size = vector_t.size() * sizeof(bool);

    if ((end_ - offset_) >= total_size)
    {
        // Save last datasize.
        last_data_size_ = sizeof(bool);

        for (std::uint32_t count = 0; count < vector_t.size(); ++count)
        {
            std::uint8_t value = 0;
            offset_++ >> value;

            if (value == 1)
            {
                vector_t[count] = true;
            }
            else if (value == 0)
            {
                vector_t[count] = false;
            }
            else
            {
                throw BadParamException("Unexpected byte value in Cdr::deserialize_bool_sequence, expected 0 or 1");
            }
        }
    }
    else
    {
        set_state(state_before_error);
        throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
    }

    return *this;
}

Cdr& Cdr::deserialize_bool_sequence(
        std::vector<bool>& vector_t)
{
    return deserialize_bool_sequence(vector_t, CdrTryConstructFlag::FAIL,
                   (std::numeric_limits<std::uint32_t>::max)());
}

Cdr& Cdr::deserialize_bool_sequence(
        std::vector<bool>& vector_t,
        CdrTryConstructFlag consistency_flag,
        std::uint32_t max_length)
{
    std::uint32_t sequence_length {0};
    state state_before_error(*this);

    deserialize_framing(sequence_length);

    vector_t.clear();

    std::size_t total_size = sequence_length * sizeof(bool);

    if ((end_ - offset_) >= total_size)
    {
        std::uint32_t length_to_read {sequence_length};

        if (sequence_length > max_length)
        {
            switch (consistency_flag)
            {
                case CdrTryConstructFlag::FAIL:
                    set_state(state_before_error);
                    throw exception::BadParamException(
                              "Serialized vector contains more elements than the destination array can hold");
                case CdrTryConstructFlag::DEFAULT_VALUE:
                    length_to_read = 0;
                    break;
                case CdrTryConstructFlag::TRIM:
                    length_to_read = max_length;
                    vector_t.resize(length_to_read);
                    break;
            }
        }
        else
        {
            vector_t.resize(sequence_length);
        }

        // Save last datasize.
        last_data_size_ = sizeof(bool);

        for (std::uint32_t count = 0; count < length_to_read; ++count)
        {
            std::uint8_t value = 0;
            offset_++ >> value;

            if (value == 1)
            {
                vector_t[count] = true;
            }
            else if (value == 0)
            {
                vector_t[count] = false;
            }
            else
            {
                set_state(state_before_error);
                throw BadParamException("Unexpected byte value in Cdr::deserialize_bool_sequence, expected 0 or 1");
            }
        }

        offset_ += sequence_length - length_to_read;
    }
    else
    {
        set_state(state_before_error);
        throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
    }

    return *this;
}

Cdr& Cdr::deserialize_string_sequence(
        std::string*& sequence_t,
        std::size_t& num_elements)
{
    std::uint32_t sequence_length {0};

    if (CdrVersion::XCDRv2 == cdr_version_)
    {
        std::uint32_t dheader {0};
        deserialize_framing(dheader);

        auto offset = offset_;

        deserialize_framing(sequence_length);

        sequence_t = nullptr;

        try
        {
            sequence_t = new std::string[sequence_length];

            std::uint32_t count {0};
            while (offset_ - offset < dheader && count < sequence_length)
            {
                deserialize(sequence_t[count]);
                ++count;
            }

            if (offset_ - offset != dheader)
            {
                throw BadParamException("Member size greater than size specified by DHEADER");
            }
        }
        catch (exception::Exception& ex)
        {
            delete [] sequence_t;
            sequence_t = nullptr;
            ex.raise();
        }
        catch (...)
        {
            delete [] sequence_t;
            sequence_t = nullptr;
            throw NotEnoughMemoryException("Unexpected exception while accessing the buffer stream");
        }
    }
    else
    {
        state state_before_error(*this);

        deserialize_framing(sequence_length);

        sequence_t = nullptr;

        try
        {
            sequence_t = new std::string[sequence_length];
            deserialize_array(sequence_t, sequence_length);
        }
        catch (exception::Exception& ex)
        {
            delete [] sequence_t;
            sequence_t = nullptr;
            set_state(state_before_error);
            ex.raise();
        }
        catch (...)
        {
            delete [] sequence_t;
            sequence_t = nullptr;
            set_state(state_before_error);
            throw NotEnoughMemoryException("Unexpected exception while accessing the buffer stream");
        }
    }

    num_elements = sequence_length;
    return *this;
}

#if !FASTCDR_DISABLE_WSTRINGS
Cdr& Cdr::deserialize_wstring_sequence(
        std::wstring*& sequence_t,
        std::size_t& num_elements)
{
    std::uint32_t sequence_length {0};

    if (CdrVersion::XCDRv2 == cdr_version_)
    {
        std::uint32_t dheader {0};
        deserialize_framing(dheader);

        auto offset = offset_;

        deserialize_framing(sequence_length);

        sequence_t = nullptr;

        try
        {
            sequence_t = new std::wstring[sequence_length];

            std::uint32_t count {0};
            while (offset_ - offset < dheader && count < sequence_length)
            {
                deserialize(sequence_t[count]);
                ++count;
            }

            if (offset_ - offset != dheader)
            {
                throw BadParamException("Member size greater than size specified by DHEADER");
            }
        }
        catch (exception::Exception& ex)
        {
            delete [] sequence_t;
            sequence_t = nullptr;
            ex.raise();
        }
        catch (...)
        {
            delete [] sequence_t;
            sequence_t = nullptr;
            throw NotEnoughMemoryException("Unexpected exception while accessing the buffer stream");
        }
    }
    else
    {
        state state_before_error(*this);

        deserialize_framing(sequence_length);

        sequence_t = nullptr;

        try
        {
            sequence_t = new std::wstring[sequence_length];
            deserialize_array(sequence_t, sequence_length);
        }
        catch (exception::Exception& ex)
        {
            delete [] sequence_t;
            sequence_t = nullptr;
            set_state(state_before_error);
            ex.raise();
        }
        catch (...)
        {
            delete [] sequence_t;
            sequence_t = nullptr;
            set_state(state_before_error);
            throw NotEnoughMemoryException("Unexpected exception while accessing the buffer stream");
        }
    }

    num_elements = sequence_length;
    return *this;
}

#endif // if !FASTCDR_DISABLE_WSTRINGS

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
/// XCDR extensions
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
void Cdr::xcdr1_serialize_short_member_header(
        const MemberId& member_id)
{
    assert(0x3F00 >= member_id.id);

    make_alignment(alignment(4));

    std::uint16_t flags_and_member_id = static_cast<std::uint16_t>(member_id.must_understand ? 0x4000 : 0x0) |
            static_cast<std::uint16_t>(member_id.id);
    serialize(flags_and_member_id);
    std::uint16_t size = 0;
    serialize(size);
    reset_alignment();
}

void Cdr::xcdr1_end_short_member_header(
        const MemberId& member_id,
        std::size_t member_serialized_size)
{
    static_cast<void>(member_id);
    assert(0x3F00 >= member_id.id);
    assert(std::numeric_limits<std::uint16_t>::max() >= member_serialized_size );
    make_alignment(alignment(4));
    jump(sizeof(std::uint16_t));
    std::uint16_t size = static_cast<std::uint16_t>(member_serialized_size);
    serialize(size);
}

void Cdr::xcdr1_serialize_long_member_header(
        const MemberId& member_id)
{
    make_alignment(alignment(4));

    std::uint16_t flags_and_extended_pid = static_cast<std::uint16_t>(member_id.must_understand ? 0x4000 : 0x0) |
            static_cast<std::uint16_t>(PID_EXTENDED);
    serialize(flags_and_extended_pid);
    std::uint16_t size = PID_EXTENDED_LENGTH;
    serialize(size);
    std::uint32_t id = member_id.id;
    serialize(id);
    std::uint32_t msize = 0;
    serialize(msize);
    reset_alignment();
}

void Cdr::xcdr1_end_long_member_header(
        const MemberId&,
        std::size_t member_serialized_size)
{
    jump(sizeof(std::uint16_t) + sizeof(std::uint16_t) + sizeof(std::uint32_t));
    std::uint32_t msize = static_cast<std::uint32_t>(member_serialized_size);
    serialize(msize);
}

void Cdr::xcdr1_change_to_short_member_header(
        const MemberId& member_id,
        std::size_t member_serialized_size)
{
    assert(0x3F00 >= member_id.id);
    assert(std::numeric_limits<std::uint16_t>::max() >= member_serialized_size );

    std::uint16_t flags_and_member_id = static_cast<std::uint16_t>(member_id.must_understand ? 0x4000 : 0x0) |
            static_cast<std::uint16_t>(member_id.id);
    serialize(flags_and_member_id);
    std::uint16_t size = static_cast<std::uint16_t>(member_serialized_size);
    serialize(size);
    std::memmove(&offset_, &offset_ + 8, member_serialized_size);
}

void Cdr::xcdr1_change_to_long_member_header(
        const MemberId& member_id,
        std::size_t member_serialized_size)
{
    if (0 < (end_ - offset_ - member_serialized_size - 11))
    {
        std::memmove(&offset_ + 12, &offset_ + 4, member_serialized_size);
    }
    else
    {
        throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
    }
    std::uint16_t flags_and_extended_pid = static_cast<std::uint16_t>(member_id.must_understand ? 0x4000 : 0x0) |
            static_cast<std::uint16_t>(PID_EXTENDED);
    serialize(flags_and_extended_pid);
    std::uint16_t size = PID_EXTENDED_LENGTH;
    serialize(size);
    std::uint32_t id = member_id.id;
    serialize(id);
    std::uint32_t msize = static_cast<std::uint32_t>(member_serialized_size);
    serialize(msize);
}

bool Cdr::xcdr1_deserialize_member_header(
        MemberId& member_id,
        Cdr::state& current_state)
{
    bool ret_value = true;
    std::uint16_t id = 0;

    // Parameters with PID_IGNORE must be skipped
    do
    {
        // The alignment bytes must be in the buffer
        const std::size_t align = alignment(4);
        if ((end_ - offset_) < align)
        {
            throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
        }
        make_alignment(align);
        std::uint16_t flags_and_member_id = 0;
        deserialize_framing(flags_and_member_id);
        member_id.must_understand = (flags_and_member_id & 0x4000);
        id = (flags_and_member_id & 0x3FFF);

        if (PID_IGNORE == id)
        {
            std::uint16_t size = 0;
            deserialize_framing(size);
            if (!skip(size))
            {
                throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
            }
        }
    }
    while (PID_IGNORE == id);

    if (PID_EXTENDED > id)
    {
        member_id.id = id;
        std::uint16_t size = 0;
        deserialize_framing(size);
        current_state.member_size_ = size;
        current_state.header_serialized_ = XCdrHeaderSelection::SHORT_HEADER;
        reset_alignment();
    }
    else if (PID_EXTENDED == id) // PID_EXTENDED
    {
        std::uint16_t size = 0;
        deserialize_framing(size);
        if (PID_EXTENDED_LENGTH != size)
        {
            throw BadParamException("PID_EXTENDED comes with a size different than 8");
        }
        std::uint32_t mid = 0;
        deserialize_framing(mid);
        member_id.id = mid;
        deserialize_framing(current_state.member_size_);
        current_state.header_serialized_ = XCdrHeaderSelection::LONG_HEADER;
        reset_alignment();
    }
    else if (PID_SENTINEL == id) // PID_SENTINEL
    {
        std::uint16_t size = 0;
        deserialize_framing(size);
        if (0 != size)
        {
            throw BadParamException("PID_SENTINEL comes with a size different than 0");
        }
        current_state.member_size_ = size;
        ret_value = false;
    }
    else
    {
        // Member identifiers from 0x3F04 to 0x3FFF are reserved for future use
        throw BadParamException("Reserved member identifier");
    }

    return ret_value;
}

void Cdr::xcdr2_serialize_short_member_header(
        const MemberId& member_id)
{
    assert(0x10000000 > member_id.id);

    std::uint32_t flags_and_member_id = (member_id.must_understand ? 0x80000000 : 0x0) | member_id.id;
    serialize(flags_and_member_id);
}

void Cdr::xcdr2_end_short_member_header(
        const MemberId& member_id,
        std::size_t member_serialized_size)
{
    assert(0x10000000 > member_id.id);
    assert(8 >= member_serialized_size);

    std::uint32_t lc = get_short_lc(member_serialized_size);
    std::uint32_t flags_and_member_id = (member_id.must_understand ? 0x80000000 : 0x0) | lc | member_id.id;
    serialize(flags_and_member_id);
}

void Cdr::xcdr2_serialize_long_member_header(
        const MemberId& member_id)
{
    assert(0x10000000 > member_id.id);

    std::uint32_t flags_and_member_id = (member_id.must_understand ? 0x80000000 : 0x0) | member_id.id;
    serialize(flags_and_member_id);
    std::uint32_t size = 0;
    serialize(size);
}

void Cdr::xcdr2_end_long_member_header(
        const MemberId& member_id,
        std::size_t member_serialized_size)
{
    assert(0x10000000 > member_id.id);

    std::uint32_t lc = 0 == member_serialized_size ? get_long_lc(serialized_member_size_) : 0x40000000;
    std::uint32_t flags_and_member_id = (member_id.must_understand ? 0x80000000 : 0x0) | lc | member_id.id;
    serialize(flags_and_member_id);
    if (0 < member_serialized_size)
    {
        std::uint32_t size = static_cast<std::uint32_t>(member_serialized_size);
        serialize(size);
    }
}

void Cdr::xcdr2_change_to_short_member_header(
        const MemberId& member_id,
        std::size_t member_serialized_size)
{
    assert(0x10000000 > member_id.id);
    assert(8 >= member_serialized_size);

    std::uint32_t lc = get_short_lc(member_serialized_size);
    std::uint32_t flags_and_member_id = (member_id.must_understand ? 0x80000000 : 0x0) | lc | member_id.id;
    serialize(flags_and_member_id);
    std::memmove(&offset_, &offset_ + 4, member_serialized_size);
}

void Cdr::xcdr2_change_to_long_member_header(
        const MemberId& member_id,
        std::size_t member_serialized_size)
{
    assert(0x10000000 > member_id.id);

    if (0 < (end_ - offset_ - member_serialized_size - 7))
    {
        std::memmove(&offset_ + 8, &offset_ + 4, member_serialized_size);
    }
    else
    {
        throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
    }
    std::uint32_t lc = get_long_lc(serialized_member_size_);
    std::uint32_t flags_and_member_id = (member_id.must_understand ? 0x80000000 : 0x0) | lc | member_id.id;
    serialize(flags_and_member_id);
    std::uint32_t size = static_cast<std::uint32_t>(member_serialized_size);
    serialize(size);
}

void Cdr::xcdr2_shrink_to_long_member_header(
        const MemberId& member_id,
        const FastBuffer::iterator& offset)
{
    assert(0x10000000 > member_id.id);

    std::memmove(&offset_ + 4, &offset_ + 8, offset - offset_ - 8);
    std::uint32_t lc = get_long_lc(serialized_member_size_);
    std::uint32_t flags_and_member_id = (member_id.must_understand ? 0x80000000 : 0x0) | lc | member_id.id;
    serialize(flags_and_member_id);
}

Cdr& Cdr::xcdr1_begin_serialize_member(
        const MemberId& member_id,
        bool is_present,
        Cdr::state& current_state,
        Cdr::XCdrHeaderSelection header_selection)
{
    static_cast<void>(is_present);
    assert(is_present);
    assert(MEMBER_ID_INVALID != member_id);
    assert(MEMBER_ID_INVALID == next_member_id_ || member_id == next_member_id_);
    assert(current_state == Cdr::state(*this));
    assert(EncodingAlgorithmFlag::PLAIN_CDR == current_encoding_ ||
            EncodingAlgorithmFlag::PL_CDR == current_encoding_);

    if (EncodingAlgorithmFlag::PL_CDR == current_encoding_)
    {
        if (0x3F00 >= member_id.id)
        {
            switch (header_selection)
            {
                case XCdrHeaderSelection::AUTO_WITH_SHORT_HEADER_BY_DEFAULT:
                case XCdrHeaderSelection::SHORT_HEADER:
                    xcdr1_serialize_short_member_header(member_id);
                    current_state.header_serialized_ = XCdrHeaderSelection::SHORT_HEADER;
                    break;
                case XCdrHeaderSelection::AUTO_WITH_LONG_HEADER_BY_DEFAULT:
                case XCdrHeaderSelection::LONG_HEADER:
                    xcdr1_serialize_long_member_header(member_id);
                    current_state.header_serialized_ = XCdrHeaderSelection::LONG_HEADER;
                    break;
            }
        }
        else
        {
            switch (header_selection)
            {
                case XCdrHeaderSelection::AUTO_WITH_SHORT_HEADER_BY_DEFAULT:
                case XCdrHeaderSelection::AUTO_WITH_LONG_HEADER_BY_DEFAULT:
                case XCdrHeaderSelection::LONG_HEADER:
                    xcdr1_serialize_long_member_header(member_id);
                    current_state.header_serialized_ = XCdrHeaderSelection::LONG_HEADER;
                    break;
                default:
                    throw BadParamException(
                              "Cannot encode XCDRv1 ShortMemberHeader when member_id is bigger than 0x3F00");
            }
        }
        current_state.header_selection_ = header_selection;
    }
    current_state.next_member_id_ = member_id;
    next_member_id_ = MEMBER_ID_INVALID;

    return *this;
}

Cdr& Cdr::xcdr1_end_serialize_member(
        const Cdr::state& current_state)
{
    assert(MEMBER_ID_INVALID != current_state.next_member_id_);
    assert(EncodingAlgorithmFlag::PLAIN_CDR == current_encoding_ ||
            EncodingAlgorithmFlag::PL_CDR == current_encoding_);

    if (EncodingAlgorithmFlag::PL_CDR == current_encoding_)
    {
        auto last_offset = offset_;
        auto member_origin = origin_;
        set_state(current_state);
        make_alignment(alignment(4));
        const std::size_t member_serialized_size = last_offset - offset_ -
                (current_state.header_serialized_ == XCdrHeaderSelection::SHORT_HEADER ? 4 : 12);
        if (member_serialized_size > std::numeric_limits<std::uint16_t>::max())
        {
            switch (current_state.header_serialized_)
            {
                case XCdrHeaderSelection::SHORT_HEADER:
                    if (AUTO_WITH_SHORT_HEADER_BY_DEFAULT == current_state.header_selection_)
                    {
                        xcdr1_change_to_long_member_header(current_state.next_member_id_, member_serialized_size);
                        member_origin += 8;
                    }
                    else
                    {
                        throw BadParamException(
                                  "Cannot encode XCDRv1 ShortMemberHeader when serialized member size is greater than 0xFFFF");
                    }
                    break;
                case XCdrHeaderSelection::LONG_HEADER:
                    xcdr1_end_long_member_header(current_state.next_member_id_, member_serialized_size);
                    break;
                default:
                    assert(false); // header_serialized_ must have only SHORT_HEADER or LONG_HEADER
            }
        }
        else
        {
            switch (current_state.header_serialized_)
            {
                case XCdrHeaderSelection::SHORT_HEADER:
                    xcdr1_end_short_member_header(current_state.next_member_id_, member_serialized_size);
                    break;
                case XCdrHeaderSelection::LONG_HEADER:
                    if (LONG_HEADER == current_state.header_selection_ ||
                            0x3F00 < current_state.next_member_id_.id)
                    {
                        xcdr1_end_long_member_header(current_state.next_member_id_, member_serialized_size);
                    }
                    else if (AUTO_WITH_LONG_HEADER_BY_DEFAULT == current_state.header_selection_)
                    {
                        xcdr1_change_to_short_member_header(current_state.next_member_id_, member_serialized_size);
                        member_origin -= 8;
                    }
                    break;
                default:
                    assert(false); // header_serialized_ must have only SHORT_HEADER or LONG_HEADER
            }
        }
        origin_ = member_origin; // Don't POP(origin)
        jump(member_serialized_size);
    }

    next_member_id_ = MEMBER_ID_INVALID;

    return *this;
}

Cdr& Cdr::xcdr1_begin_serialize_opt_member(
        const MemberId& member_id,
        bool is_present,
        Cdr::state& current_state,
        Cdr::XCdrHeaderSelection header_selection)
{
    assert(MEMBER_ID_INVALID != member_id);
    assert(MEMBER_ID_INVALID == next_member_id_ || member_id == next_member_id_);
    assert(current_state == Cdr::state(*this));
    assert(EncodingAlgorithmFlag::PLAIN_CDR == current_encoding_ ||
            EncodingAlgorithmFlag::PL_CDR == current_encoding_);

    if (is_present || EncodingAlgorithmFlag::PL_CDR != current_encoding_)
    {
        if (0x3F00 >= member_id.id)
        {
            switch (header_selection)
            {
                case XCdrHeaderSelection::AUTO_WITH_SHORT_HEADER_BY_DEFAULT:
                case XCdrHeaderSelection::SHORT_HEADER:
                    xcdr1_serialize_short_member_header(member_id);
                    current_state.header_serialized_ = XCdrHeaderSelection::SHORT_HEADER;
                    break;
                case XCdrHeaderSelection::AUTO_WITH_LONG_HEADER_BY_DEFAULT:
                case XCdrHeaderSelection::LONG_HEADER:
                    xcdr1_serialize_long_member_header(member_id);
                    current_state.header_serialized_ = XCdrHeaderSelection::LONG_HEADER;
                    break;
            }
        }
        else
        {
            switch (header_selection)
            {
                case XCdrHeaderSelection::AUTO_WITH_SHORT_HEADER_BY_DEFAULT:
                case XCdrHeaderSelection::AUTO_WITH_LONG_HEADER_BY_DEFAULT:
                case XCdrHeaderSelection::LONG_HEADER:
                    xcdr1_serialize_long_member_header(member_id);
                    current_state.header_serialized_ = XCdrHeaderSelection::LONG_HEADER;
                    break;
                default:
                    throw BadParamException(
                              "Cannot encode XCDRv1 ShortMemberHeader when member_id is bigger than 0x3F00");
            }
        }
        current_state.header_selection_ = header_selection;
    }
    current_state.member_size_ = is_present ? 1 : 0;
    current_state.next_member_id_ = member_id;
    next_member_id_ = MEMBER_ID_INVALID;

    return *this;
}

Cdr& Cdr::xcdr1_end_serialize_opt_member(
        const Cdr::state& current_state)
{
    assert(MEMBER_ID_INVALID != current_state.next_member_id_);
    assert(EncodingAlgorithmFlag::PLAIN_CDR == current_encoding_ ||
            EncodingAlgorithmFlag::PL_CDR == current_encoding_);

    if (0 < current_state.member_size_)
    {
        auto last_offset = offset_;
        auto member_origin = origin_;
        set_state(current_state);
        make_alignment(alignment(4));
        const std::size_t member_serialized_size = last_offset - offset_ -
                (current_state.header_serialized_ == XCdrHeaderSelection::SHORT_HEADER ? 4 : 12);
        if (member_serialized_size > std::numeric_limits<std::uint16_t>::max())
        {
            switch (current_state.header_serialized_)
            {
                case XCdrHeaderSelection::SHORT_HEADER:
                    if (AUTO_WITH_SHORT_HEADER_BY_DEFAULT == current_state.header_selection_)
                    {
                        xcdr1_change_to_long_member_header(current_state.next_member_id_, member_serialized_size);
                        member_origin += 8;
                    }
                    else
                    {
                        throw BadParamException(
                                  "Cannot encode XCDRv1 ShortMemberHeader when serialized member size is greater than 0xFFFF");
                    }
                    break;
                case XCdrHeaderSelection::LONG_HEADER:
                    xcdr1_end_long_member_header(current_state.next_member_id_, member_serialized_size);
                    break;
                default:
                    assert(false); // header_serialized_ must have only SHORT_HEADER or LONG_HEADER
            }
        }
        else
        {
            switch (current_state.header_serialized_)
            {
                case XCdrHeaderSelection::SHORT_HEADER:
                    xcdr1_end_short_member_header(current_state.next_member_id_, member_serialized_size);
                    break;
                case XCdrHeaderSelection::LONG_HEADER:
                    if (LONG_HEADER == current_state.header_selection_ ||
                            0x3F00 < current_state.next_member_id_.id)
                    {
                        xcdr1_end_long_member_header(current_state.next_member_id_, member_serialized_size);
                    }
                    else if (AUTO_WITH_LONG_HEADER_BY_DEFAULT == current_state.header_selection_)
                    {
                        xcdr1_change_to_short_member_header(current_state.next_member_id_, member_serialized_size);
                        member_origin -= 8;
                    }
                    break;
                default:
                    assert(false); // header_serialized_ must have only SHORT_HEADER or LONG_HEADER
            }
        }
        origin_ = member_origin; // Don't POP(origin)
        jump(member_serialized_size);
    }

    next_member_id_ = MEMBER_ID_INVALID;

    return *this;
}

Cdr& Cdr::xcdr2_begin_serialize_member(
        const MemberId& member_id,
        bool is_present,
        Cdr::state& current_state,
        XCdrHeaderSelection header_selection)
{
    assert(MEMBER_ID_INVALID != member_id);
    assert(MEMBER_ID_INVALID == next_member_id_ || member_id == next_member_id_);
    assert(current_state == Cdr::state(*this));
    assert(EncodingAlgorithmFlag::PLAIN_CDR2 == current_encoding_ ||
            EncodingAlgorithmFlag::DELIMIT_CDR2 == current_encoding_ ||
            EncodingAlgorithmFlag::PL_CDR2 == current_encoding_);

    if (is_present && EncodingAlgorithmFlag::PL_CDR2 == current_encoding_)
    {
        if (0x10000000 <= member_id.id)
        {
            throw BadParamException("Cannot serialize a member identifier equal or greater than 0x10000000");
        }

        switch (header_selection)
        {
            case XCdrHeaderSelection::SHORT_HEADER:
            case XCdrHeaderSelection::AUTO_WITH_SHORT_HEADER_BY_DEFAULT:
                xcdr2_serialize_short_member_header(member_id);
                current_state.header_serialized_ = XCdrHeaderSelection::SHORT_HEADER;
                break;
            case XCdrHeaderSelection::LONG_HEADER:
            case XCdrHeaderSelection::AUTO_WITH_LONG_HEADER_BY_DEFAULT:
                xcdr2_serialize_long_member_header(member_id);
                current_state.header_serialized_ = XCdrHeaderSelection::LONG_HEADER;
                break;
        }
        current_state.header_selection_ = header_selection;
    }

    current_state.member_size_ = is_present ? 1 : 0;
    current_state.next_member_id_ = member_id;
    next_member_id_ = MEMBER_ID_INVALID;

    return *this;
}

Cdr& Cdr::xcdr2_end_serialize_member(
        const Cdr::state& current_state)
{
    assert(MEMBER_ID_INVALID != current_state.next_member_id_);
    assert(EncodingAlgorithmFlag::PLAIN_CDR2 == current_encoding_ ||
            EncodingAlgorithmFlag::DELIMIT_CDR2 == current_encoding_ ||
            EncodingAlgorithmFlag::PL_CDR2 == current_encoding_);

    if (0 < current_state.member_size_ && EncodingAlgorithmFlag::PL_CDR2 == current_encoding_)
    {
        auto last_offset = offset_;
        set_state(current_state);
        make_alignment(alignment(sizeof(std::uint32_t)));
        if (NO_SERIALIZED_MEMBER_SIZE == serialized_member_size_)
        {
            const std::size_t member_serialized_size = last_offset - offset_ -
                    (current_state.header_serialized_ == XCdrHeaderSelection::SHORT_HEADER ? 4 : 8);
            if (8 < member_serialized_size || 0xFFFFFFFFu == get_short_lc(member_serialized_size))
            {
                switch (current_state.header_serialized_)
                {
                    case XCdrHeaderSelection::SHORT_HEADER:
                        if (AUTO_WITH_SHORT_HEADER_BY_DEFAULT == current_state.header_selection_)
                        {
                            xcdr2_change_to_long_member_header(current_state.next_member_id_, member_serialized_size);
                        }
                        else
                        {
                            throw BadParamException("Cannot encode XCDRv2 LongMemberHeader");
                        }
                        break;
                    case XCdrHeaderSelection::LONG_HEADER:
                        xcdr2_end_long_member_header(current_state.next_member_id_, member_serialized_size);
                        break;
                    default:
                        assert(false); // header_serialized_ must have only SHORT_HEADER or LONG_HEADER
                }
            }
            else
            {
                switch (current_state.header_serialized_)
                {
                    case XCdrHeaderSelection::SHORT_HEADER:
                        xcdr2_end_short_member_header(current_state.next_member_id_, member_serialized_size);
                        break;
                    case XCdrHeaderSelection::LONG_HEADER:
                        if (AUTO_WITH_LONG_HEADER_BY_DEFAULT == current_state.header_selection_)
                        {
                            xcdr2_change_to_short_member_header(current_state.next_member_id_, member_serialized_size);
                        }
                        else
                        {
                            xcdr2_end_long_member_header(current_state.next_member_id_, member_serialized_size);
                        }
                        break;
                    default:
                        assert(false); // header_serialized_ must have only SHORT_HEADER or LONG_HEADER
                }
            }

            jump(member_serialized_size);
        }
        else
        {
            // Use inner type DHEADER as NEXTINT
            switch (current_state.header_serialized_)
            {
                case XCdrHeaderSelection::SHORT_HEADER:
                    if (AUTO_WITH_SHORT_HEADER_BY_DEFAULT == current_state.header_selection_)
                    {
                        xcdr2_end_long_member_header(current_state.next_member_id_, 0);
                        offset_ = last_offset;
                    }
                    else
                    {
                        throw BadParamException("Cannot encode XCDRv2 LongMemberHeader");
                    }
                    break;
                case XCdrHeaderSelection::LONG_HEADER:
                    xcdr2_shrink_to_long_member_header(current_state.next_member_id_, last_offset);
                    offset_ = last_offset;
                    offset_ -= sizeof(std::uint32_t);
                    break;
                default:
                    assert(false); // header_serialized_ must have only SHORT_HEADER or LONG_HEADER
            }

            last_data_size_ = 0;
        }
    }

    next_member_id_ = MEMBER_ID_INVALID;
    serialized_member_size_ = NO_SERIALIZED_MEMBER_SIZE;

    return *this;
}

void Cdr::xcdr2_deserialize_member_header(
        MemberId& member_id,
        Cdr::state& current_state)
{
    std::uint32_t flags_and_member_id = 0;
    deserialize_framing(flags_and_member_id);
    member_id.must_understand = (flags_and_member_id & 0x80000000);
    std::uint32_t mid = (flags_and_member_id & 0x0FFFFFFF);
    std::uint32_t lc = (flags_and_member_id & 0x70000000) >> 28;

    member_id.id = mid;

    if (4 > lc)
    {
        switch (lc)
        {
            case 0:
                current_state.member_size_ = 1;
                break;
            case 1:
                current_state.member_size_ = 2;
                break;
            case 2:
                current_state.member_size_ = 4;
                break;
            case 3:
                current_state.member_size_ = 8;
                break;
            default:
                break;
        }
        current_state.header_serialized_ = XCdrHeaderSelection::SHORT_HEADER;
    }
    else if (4 == lc)
    {
        std::uint32_t size = 0;
        deserialize_framing(size);
        current_state.member_size_ = size;
        current_state.header_serialized_ = XCdrHeaderSelection::LONG_HEADER;
    }
    else
    {
        std::uint32_t size = 0;
        deserialize_framing(size);
        const std::uint32_t multiplier {5 == lc ? 1u : (6 == lc ? 4u : 8u)};
        // The elements must be in the buffer
        if ((end_ - offset_) / multiplier < size)
        {
            throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
        }
        current_state.member_size_ = 4 + (size * multiplier);
        current_state.header_serialized_ = XCdrHeaderSelection::SHORT_HEADER; // Avoid take into account DHEADER after.
        offset_ -= sizeof(std::uint32_t);
    }
}

Cdr& Cdr::xcdr1_begin_serialize_type(
        Cdr::state& current_state,
        EncodingAlgorithmFlag type_encoding) noexcept
{
    assert(current_state == Cdr::state(*this));
    assert(EncodingAlgorithmFlag::PLAIN_CDR == current_encoding_ ||
            EncodingAlgorithmFlag::PL_CDR == current_encoding_);
    assert(EncodingAlgorithmFlag::PLAIN_CDR == type_encoding ||
            EncodingAlgorithmFlag::PL_CDR == type_encoding);
    current_state.previous_encoding_ = current_encoding_;
    current_encoding_ = type_encoding;
    return *this;
}

Cdr& Cdr::xcdr1_end_serialize_type(
        const Cdr::state& current_state)
{
    assert(EncodingAlgorithmFlag::PLAIN_CDR == current_encoding_ ||
            EncodingAlgorithmFlag::PL_CDR == current_encoding_);

    if (EncodingAlgorithmFlag::PL_CDR == current_encoding_)
    {
        make_alignment(alignment(4));
        serialize(PID_SENTINEL);
        serialize(PID_SENTINEL_LENGTH);
    }

    current_encoding_ = current_state.previous_encoding_;

    return *this;
}

Cdr& Cdr::xcdr2_begin_serialize_type(
        Cdr::state& current_state,
        EncodingAlgorithmFlag type_encoding)
{
    assert(current_state == Cdr::state(*this));
    assert(EncodingAlgorithmFlag::PLAIN_CDR2 == current_encoding_ ||
            EncodingAlgorithmFlag::DELIMIT_CDR2 == current_encoding_ ||
            EncodingAlgorithmFlag::PL_CDR2 == current_encoding_);
    assert(EncodingAlgorithmFlag::PLAIN_CDR2 == type_encoding ||
            EncodingAlgorithmFlag::DELIMIT_CDR2 == type_encoding ||
            EncodingAlgorithmFlag::PL_CDR2 == type_encoding);
    if (EncodingAlgorithmFlag::PLAIN_CDR2 != type_encoding)
    {
        std::uint32_t dheader {0};
        serialize(dheader);
    }
    serialized_member_size_ = NO_SERIALIZED_MEMBER_SIZE; // Avoid error when serializing arrays, sequences, etc..
    current_state.previous_encoding_ = current_encoding_;
    current_encoding_ = type_encoding;
    return *this;
}

Cdr& Cdr::xcdr2_end_serialize_type(
        const Cdr::state& current_state)
{
    assert(EncodingAlgorithmFlag::PLAIN_CDR2 == current_encoding_ ||
            EncodingAlgorithmFlag::DELIMIT_CDR2 == current_encoding_ ||
            EncodingAlgorithmFlag::PL_CDR2 == current_encoding_);
    if (EncodingAlgorithmFlag::PLAIN_CDR2 != current_encoding_)
    {
        auto last_offset = offset_;
        set_state(current_state);
        const std::size_t member_serialized_size = last_offset - offset_ /*DHEADER ->*/ - 4 - alignment(4);
        serialize(static_cast<std::uint32_t>(member_serialized_size));
        jump(member_serialized_size);
        serialized_member_size_ = SERIALIZED_MEMBER_SIZE;
    }
    current_encoding_ = current_state.previous_encoding_;
    return *this;
}

Cdr& Cdr::xcdr1_deserialize_type(
        EncodingAlgorithmFlag type_encoding,
        std::function<bool (Cdr&, const MemberId&)> functor)
{
    assert(EncodingAlgorithmFlag::PLAIN_CDR == type_encoding ||
            EncodingAlgorithmFlag::PL_CDR == type_encoding);
    Cdr::state current_state(*this);
    current_encoding_ = type_encoding;

    if (EncodingAlgorithmFlag::PL_CDR == current_encoding_)
    {
        while (xcdr1_deserialize_member_header(next_member_id_, current_state))
        {
            auto prev_offset = offset_;
            bool deser_value = functor(*this, next_member_id_);

            if (!deser_value)
            {
                if (next_member_id_.must_understand)
                {
                    throw BadParamException("Cannot deserialize a member with flag must_understand");
                }
                else
                {
                    if (!skip(current_state.member_size_))
                    {
                        throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
                    }
                }
            }

            std::size_t member_size {current_state.member_size_};
            std::size_t diff {offset_ - prev_offset};
            if (member_size < diff)
            {
                throw exception::BadParamException(
                          "Member size provided by member header is lower than real decoded member size");
            }

            // Skip unused bytes, which must be in the buffer
            if (!skip(member_size - diff))
            {
                throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
            }
        }
    }
    else
    {
        next_member_id_ = MemberId(0);

        while (offset_ != end_ && functor(*this, next_member_id_))
        {
            ++next_member_id_.id;
        }
    }

    next_member_id_ = current_state.next_member_id_;
    current_encoding_ = current_state.previous_encoding_;

    return *this;
}

Cdr& Cdr::xcdr2_deserialize_type(
        EncodingAlgorithmFlag type_encoding,
        std::function<bool (Cdr&, const MemberId&)> functor)
{
    assert(EncodingAlgorithmFlag::PLAIN_CDR2 == type_encoding ||
            EncodingAlgorithmFlag::DELIMIT_CDR2 == type_encoding ||
            EncodingAlgorithmFlag::PL_CDR2 == type_encoding);


    if (EncodingAlgorithmFlag::PLAIN_CDR2 != type_encoding)
    {
        std::uint32_t dheader {0};
        deserialize_framing(dheader);

        Cdr::state current_state(*this);
        current_encoding_ = type_encoding;

        if (EncodingAlgorithmFlag::PL_CDR2 == current_encoding_)
        {
            while (offset_ - current_state.offset_ != dheader)
            {
                if (offset_ - current_state.offset_ > dheader)
                {
                    throw BadParamException("Member size greater than size specified by DHEADER");
                }

                auto offset = offset_;

                xcdr2_deserialize_member_header(next_member_id_, current_state);
                bool deser_value = functor(*this, next_member_id_);
                if (!deser_value)
                {
                    if (next_member_id_.must_understand)
                    {
                        throw BadParamException("Cannot deserialize a member with flag must_understand");
                    }
                    else
                    {
                        if (!skip(current_state.member_size_))
                        {
                            throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
                        }
                    }
                }

                if (!(0 == current_state.member_size_ &&
                        0 == offset_ - offset) &&
                        !(0 < current_state.member_size_ &&
                        current_state.member_size_ == offset_ - offset -
                        alignment_on_state(current_state.origin_, offset, sizeof(std::uint32_t)) -
                        (XCdrHeaderSelection::SHORT_HEADER == current_state.header_serialized_ ? 4 : 8)))
                {
                    throw BadParamException(
                              "Member size provided by member header is not equal to the real decoded size");
                }
            }

            next_member_id_ = current_state.next_member_id_;
        }
        else
        {
            next_member_id_ = MemberId(0);

            while (offset_ - current_state.offset_ < dheader && functor(*this, next_member_id_))
            {
                ++next_member_id_.id;
            }
            if (offset_ - current_state.offset_ > dheader)
            {
                throw BadParamException("Member size greater than size specified by DHEADER");
            }
            std::size_t jump_size = dheader - (offset_ - current_state.offset_);
            if (!skip(jump_size))
            {
                throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
            }

            next_member_id_ = current_state.next_member_id_;
        }

        current_encoding_ = current_state.previous_encoding_;
    }
    else
    {
        Cdr::state current_state(*this);
        current_encoding_ = type_encoding;
        next_member_id_ = MemberId(0);

        while (offset_ != end_ && functor(*this, next_member_id_))
        {
            ++next_member_id_.id;
        }

        next_member_id_ = current_state.next_member_id_;
        current_encoding_ = current_state.previous_encoding_;
    }

    return *this;
}

Cdr& Cdr::cdr_begin_serialize_member(
        const MemberId&,
        bool,
        Cdr::state&,
        XCdrHeaderSelection )
{
    next_member_id_ = MEMBER_ID_INVALID;
    return *this;
}

Cdr& Cdr::cdr_end_serialize_member(
        const Cdr::state&)
{
    next_member_id_ = MEMBER_ID_INVALID;
    return *this;
}

Cdr& Cdr::cdr_begin_serialize_type(
        Cdr::state& current_state,
        EncodingAlgorithmFlag type_encoding)
{
    static_cast<void>(type_encoding);
    assert(EncodingAlgorithmFlag::PLAIN_CDR == type_encoding);
    current_state.previous_encoding_ = current_encoding_;
    current_encoding_ = type_encoding;
    return *this;
}

Cdr& Cdr::cdr_end_serialize_type(
        const Cdr::state& current_state)
{
    current_encoding_ = current_state.previous_encoding_;
    return *this;
}

Cdr& Cdr::cdr_deserialize_type(
        EncodingAlgorithmFlag type_encoding,
        std::function<bool (Cdr&, const MemberId&)> functor)
{
    static_cast<void>(type_encoding);
    assert(EncodingAlgorithmFlag::PLAIN_CDR == type_encoding);

    Cdr::state current_state(*this);
    next_member_id_ = MemberId(0);

    while (offset_ != end_ && functor(*this, next_member_id_))
    {
        ++next_member_id_.id;
    }

    next_member_id_ = current_state.next_member_id_;
    return *this;
}

Cdr::state Cdr::allocate_xcdrv2_dheader()
{
    Cdr::state dheader_state(*this);

    if (CdrVersion::XCDRv2 == cdr_version_)
    {
        // Serialize DHEADER
        std::uint32_t dheader {0};
        serialize(dheader);
    }

    return dheader_state;
}

void Cdr::set_xcdrv2_dheader(
        const Cdr::state& dheader_state)
{
    if (CdrVersion::XCDRv2 == cdr_version_)
    {
        auto offset = offset_;
        Cdr::state state_after(*this);
        set_state(dheader_state);
        std::size_t dheader = offset - offset_ - (4 + alignment(sizeof(std::uint32_t)));    /* DHEADER */
        serialize(static_cast<std::uint32_t>(dheader));
        set_state(state_after);
        serialized_member_size_ = SERIALIZED_MEMBER_SIZE;
    }
}

} // namespace fastcdr
} // namespace eprosima
