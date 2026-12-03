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

#include <fastcdr/FastCdr.h>
#include <fastcdr/exceptions/BadParamException.h>
#include <cstring>
#if !FASTCDR_DISABLE_WSTRINGS
#include <cwchar>
#endif // if !FASTCDR_DISABLE_WSTRINGS
#include "helpers/memory_helpers.hpp"

using namespace eprosima::fastcdr;
using namespace ::exception;

FastCdr::state::state(
        const FastCdr& fastcdr)
    : current_position_(fastcdr.current_position_)
{
}

FastCdr::state::state(
        const state& current_state)
    : current_position_(current_state.current_position_)
{
}

FastCdr::FastCdr(
        FastBuffer& cdr_buffer)
    : cdr_buffer_(cdr_buffer)
    , current_position_(cdr_buffer.begin())
    , last_position_(cdr_buffer.end())
{
}

bool FastCdr::jump(
        std::size_t num_bytes)
{
    bool ret_value = false;

    if (((last_position_ - current_position_) >= num_bytes) || resize(num_bytes))
    {
        current_position_ += num_bytes;
        ret_value = true;
    }

    return ret_value;
}

char* FastCdr::get_current_position()
{
    return &current_position_;
}

FastCdr::state FastCdr::get_state()
{
    return FastCdr::state(*this);
}

void FastCdr::set_state(
        FastCdr::state& current_state)
{
    current_position_ >> current_state.current_position_;
}

void FastCdr::reset()
{
    current_position_ = cdr_buffer_.begin();
}

bool FastCdr::resize(
        std::size_t min_size_inc)
{
    if (cdr_buffer_.resize(min_size_inc))
    {
        current_position_ << cdr_buffer_.begin();
        last_position_ = cdr_buffer_.end();
        return true;
    }

    return false;
}

FastCdr& FastCdr::serialize(
        const bool bool_t)
{
    if (((last_position_ - current_position_) >= sizeof(std::uint8_t)) || resize(sizeof(std::uint8_t)))
    {
        serialize_bool(bool_t);

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

FastCdr& FastCdr::serialize(
        const char* string_t)
{
    std::uint32_t length = 0;

    if (string_t != nullptr)
    {
        length = size_to_uint32(std::strlen(string_t)) + 1;
    }

    if (length > 0)
    {
        FastCdr::state state_before_error(*this);
        serialize(length);

        if (((last_position_ - current_position_) >= length) || resize(length))
        {
            current_position_.memcopy(string_t, length);
            current_position_ += length;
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

    return *this;
}

#if !FASTCDR_DISABLE_WSTRINGS
FastCdr& FastCdr::serialize(
        const wchar_t* string_t)
{
    std::uint32_t bytes_length = 0;
    std::size_t wstrlen = 0;

    if (string_t != nullptr)
    {
        wstrlen = std::wcslen(string_t);
        bytes_length = size_to_uint32(wstrlen * 4);
    }

    if (bytes_length > 0)
    {
        FastCdr::state state_(*this);
        serialize(size_to_uint32(wstrlen));

        if (((last_position_ - current_position_) >= bytes_length) || resize(bytes_length))
        {
#if defined(_WIN32)
            serialize_array(string_t, wstrlen);
#else
            current_position_.memcopy(string_t, bytes_length);
            current_position_ += bytes_length; // size on bytes
#endif // if defined(_WIN32)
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

FastCdr& FastCdr::serialize_array(
        const bool* bool_t,
        std::size_t num_elements)
{
    std::size_t total_size = sizeof(*bool_t) * num_elements;

    if (((last_position_ - current_position_) >= total_size) || resize(total_size))
    {
        for (std::size_t count = 0; count < num_elements; ++count)
        {
            serialize_bool(bool_t[count]);
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

FastCdr& FastCdr::serialize_array(
        const char* char_t,
        std::size_t num_elements)
{
    std::size_t total_size = sizeof(*char_t) * num_elements;

    if (((last_position_ - current_position_) >= total_size) || resize(total_size))
    {
        current_position_.memcopy(char_t, total_size);
        current_position_ += total_size;
        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

FastCdr& FastCdr::serialize_array(
        const std::int16_t* short_t,
        std::size_t num_elements)
{
    std::size_t total_size = sizeof(*short_t) * num_elements;

    if (((last_position_ - current_position_) >= total_size) || resize(total_size))
    {
        current_position_.memcopy(short_t, total_size);
        current_position_ += total_size;

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

FastCdr& FastCdr::serialize_array(
        const std::int32_t* long_t,
        std::size_t num_elements)
{
    std::size_t total_size = sizeof(*long_t) * num_elements;

    if (((last_position_ - current_position_) >= total_size) || resize(total_size))
    {
        current_position_.memcopy(long_t, total_size);
        current_position_ += total_size;

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

#if !FASTCDR_DISABLE_WSTRINGS
FastCdr& FastCdr::serialize_array(
        const wchar_t* wchar,
        std::size_t num_elements)
{
    for (std::size_t count = 0; count < num_elements; ++count)
    {
        serialize(wchar[count]);
    }
    return *this;
}

#endif // if !FASTCDR_DISABLE_WSTRINGS

FastCdr& FastCdr::serialize_array(
        const std::int64_t* longlong_t,
        std::size_t num_elements)
{
    std::size_t total_size = sizeof(*longlong_t) * num_elements;

    if (((last_position_ - current_position_) >= total_size) || resize(total_size))
    {
        current_position_.memcopy(longlong_t, total_size);
        current_position_ += total_size;

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

FastCdr& FastCdr::serialize_array(
        const float* float_t,
        std::size_t num_elements)
{
    std::size_t total_size = sizeof(*float_t) * num_elements;

    if (((last_position_ - current_position_) >= total_size) || resize(total_size))
    {
        current_position_.memcopy(float_t, total_size);
        current_position_ += total_size;

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

FastCdr& FastCdr::serialize_array(
        const double* double_t,
        std::size_t num_elements)
{
    std::size_t total_size = sizeof(*double_t) * num_elements;

    if (((last_position_ - current_position_) >= total_size) || resize(total_size))
    {
        current_position_.memcopy(double_t, total_size);
        current_position_ += total_size;

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

FastCdr& FastCdr::serialize_array(
        const long double* ldouble_t,
        std::size_t num_elements)
{
    std::size_t total_size = 16 * num_elements;

    if (((last_position_ - current_position_) >= total_size) || resize(total_size))
    {
#if FASTCDR_HAVE_FLOAT128 && FASTCDR_SIZEOF_LONG_DOUBLE < 16
        for (std::size_t idx = 0; idx < num_elements; ++idx)
        {
            __float128 tmp = ldouble_t[idx];
            current_position_ << tmp;
            current_position_ += 16;
        }
#else
#if FASTCDR_SIZEOF_LONG_DOUBLE == 16
        current_position_.memcopy(ldouble_t, total_size);
        current_position_ += total_size;
#else
#if FASTCDR_SIZEOF_LONG_DOUBLE == 8
        for (std::size_t idx = 0; idx < num_elements; ++idx)
        {
            current_position_ << static_cast<long double>(0);
            current_position_ += 8;
            current_position_ << ldouble_t[idx];
            current_position_ += 8;
        }
#else
#error unsupported long double type and no __float128 available
#endif // FASTCDR_SIZEOF_LONG_DOUBLE == 8
#endif // FASTCDR_SIZEOF_LONG_DOUBLE == 16
#endif // FASTCDR_HAVE_FLOAT128 && FASTCDR_SIZEOF_LONG_DOUBLE < 16

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

FastCdr& FastCdr::deserialize(
        bool& bool_t)
{
    std::uint8_t value = 0;

    if ((last_position_ - current_position_) >= sizeof(std::uint8_t))
    {
        current_position_++ >> value;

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

        throw BadParamException("Got unexpected byte value in deserialize for bool (expected 0 or 1)");
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

FastCdr& FastCdr::deserialize(
        char*& string_t)
{
    std::uint32_t length = 0;
    FastCdr::state state_before_error(*this);

    deserialize(length);

    if (length == 0)
    {
        string_t = NULL;
        return *this;
    }
    else if ((last_position_ - current_position_) >= length)
    {
        // Allocate memory.
        string_t =
                reinterpret_cast<char*>(std::calloc(length + ((&current_position_)[length - 1] == '\0' ? 0 : 1),
                sizeof(char)));
        std::memcpy(string_t, &current_position_, length);
        current_position_ += length;
        return *this;
    }

    set_state(state_before_error);
    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

#if !FASTCDR_DISABLE_WSTRINGS
FastCdr& FastCdr::deserialize(
        wchar_t*& string_t)
{
    std::uint32_t length = 0;
    FastCdr::state state_before_error(*this);

    deserialize(length);

    if (length == 0)
    {
        string_t = NULL;
        return *this;
    }
    else if ((last_position_ - current_position_) >= length)
    {
        // Allocate memory.
        string_t = reinterpret_cast<wchar_t*>(std::calloc(length + 1, sizeof(wchar_t))); // WStrings never serialize terminating zero

#if defined(_WIN32)
        for (std::size_t idx = 0; idx < length; ++idx)
        {
            std::uint32_t temp;
            current_position_ >> temp;
            string_t[idx] = static_cast<wchar_t>(temp);
            current_position_ += 4;
        }
#else
        std::memcpy(string_t, &current_position_, length * sizeof(wchar_t));
        current_position_ += length * sizeof(wchar_t);
#endif // if defined(_WIN32)

        return *this;
    }

    set_state(state_before_error);
    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

#endif // if !FASTCDR_DISABLE_WSTRINGS

const char* FastCdr::read_string(
        std::uint32_t& length)
{
    const char* ret_value = "";
    state state_before_error(*this);

    *this >> length;

    if (length == 0)
    {
        return ret_value;
    }
    else if ((last_position_ - current_position_) >= length)
    {
        ret_value = &current_position_;
        current_position_ += length;
        if (ret_value[length - 1] == '\0')
        {
            --length;
        }
        return ret_value;
    }

    set_state(state_before_error);
    throw eprosima::fastcdr::exception::NotEnoughMemoryException(
              eprosima::fastcdr::exception::NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

#if !FASTCDR_DISABLE_WSTRINGS
std::wstring FastCdr::read_wstring(
        std::uint32_t& length)
{
    std::wstring ret_value = L"";
    state state_(*this);

    *this >> length;
    std::uint32_t bytes_length = length * 4;

    if (bytes_length == 0)
    {
        return ret_value;
    }
    else if ((last_position_ - current_position_) >= bytes_length)
    {

        ret_value.resize(length);
        deserialize_array(const_cast<wchar_t*>(ret_value.c_str()), length);
        if (ret_value[length - 1] == L'\0')
        {
            --length;
            ret_value.erase(length);
        }
        return ret_value;
    }

    set_state(state_);
    throw eprosima::fastcdr::exception::NotEnoughMemoryException(
              eprosima::fastcdr::exception::NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

#endif // if !FASTCDR_DISABLE_WSTRINGS

FastCdr& FastCdr::deserialize_array(
        bool* bool_t,
        std::size_t num_elements)
{
    std::size_t total_size = sizeof(*bool_t) * num_elements;

    if ((last_position_ - current_position_) >= total_size)
    {
        for (std::size_t count = 0; count < num_elements; ++count)
        {
            std::uint8_t value = 0;
            current_position_++ >> value;

            if (value == 1)
            {
                bool_t[count] = true;
            }
            else if (value == 0)
            {
                bool_t[count] = false;
            }
        }

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

FastCdr& FastCdr::deserialize_array(
        char* char_t,
        std::size_t num_elements)
{
    std::size_t total_size = sizeof(*char_t) * num_elements;

    if ((last_position_ - current_position_) >= total_size)
    {
        current_position_.rmemcopy(char_t, total_size);
        current_position_ += total_size;
        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

FastCdr& FastCdr::deserialize_array(
        std::int16_t* short_t,
        std::size_t num_elements)
{
    std::size_t total_size = sizeof(*short_t) * num_elements;

    if ((last_position_ - current_position_) >= total_size)
    {
        current_position_.rmemcopy(short_t, total_size);
        current_position_ += total_size;

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

FastCdr& FastCdr::deserialize_array(
        std::int32_t* long_t,
        std::size_t num_elements)
{
    std::size_t total_size = sizeof(*long_t) * num_elements;

    if ((last_position_ - current_position_) >= total_size)
    {
        current_position_.rmemcopy(long_t, total_size);
        current_position_ += total_size;

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

#if !FASTCDR_DISABLE_WSTRINGS
FastCdr& FastCdr::deserialize_array(
        wchar_t* wchar,
        std::size_t num_elements)
{
    std::uint32_t value = 0;
    for (std::size_t count = 0; count < num_elements; ++count)
    {
        deserialize(value);
        wchar[count] = static_cast<wchar_t>(value);
    }
    return *this;
}

#endif // if !FASTCDR_DISABLE_WSTRINGS

FastCdr& FastCdr::deserialize_array(
        std::int64_t* longlong_t,
        std::size_t num_elements)
{
    std::size_t total_size = sizeof(*longlong_t) * num_elements;

    if ((last_position_ - current_position_) >= total_size)
    {
        current_position_.rmemcopy(longlong_t, total_size);
        current_position_ += total_size;

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

FastCdr& FastCdr::deserialize_array(
        float* float_t,
        std::size_t num_elements)
{
    std::size_t total_size = sizeof(*float_t) * num_elements;

    if ((last_position_ - current_position_) >= total_size)
    {
        current_position_.rmemcopy(float_t, total_size);
        current_position_ += total_size;

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

FastCdr& FastCdr::deserialize_array(
        double* double_t,
        std::size_t num_elements)
{
    std::size_t total_size = sizeof(*double_t) * num_elements;

    if ((last_position_ - current_position_) >= total_size)
    {
        current_position_.rmemcopy(double_t, total_size);
        current_position_ += total_size;

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

FastCdr& FastCdr::deserialize_array(
        long double* ldouble_t,
        std::size_t num_elements)
{
    std::size_t total_size = 16 * num_elements;

    if ((last_position_ - current_position_) >= total_size)
    {
#if FASTCDR_HAVE_FLOAT128 && FASTCDR_SIZEOF_LONG_DOUBLE < 16
        for (std::size_t idx = 0; idx < num_elements; ++idx)
        {
            __float128 tmp;
            current_position_ >> tmp;
            current_position_ += 16;
            ldouble_t[idx] = static_cast<long double>(tmp);
        }
#else
#if FASTCDR_SIZEOF_LONG_DOUBLE == 16
        current_position_.rmemcopy(ldouble_t, total_size);
        current_position_ += total_size;
#else
#if FASTCDR_SIZEOF_LONG_DOUBLE == 8
        for (std::size_t idx = 0; idx < num_elements; ++idx)
        {
            current_position_ += 8;
            current_position_ >> ldouble_t[idx];
            current_position_ += 8;
        }
#else
#error unsupported long double type and no __float128 available
#endif // FASTCDR_SIZEOF_LONG_DOUBLE == 8
#endif // FASTCDR_SIZEOF_LONG_DOUBLE == 16
#endif // FASTCDR_HAVE_FLOAT128 && FASTCDR_SIZEOF_LONG_DOUBLE < 16

        return *this;
    }

    throw NotEnoughMemoryException(NotEnoughMemoryException::NOT_ENOUGH_MEMORY_MESSAGE_DEFAULT);
}

inline void FastCdr::serialize_bool(
        bool bool_t)
{
#if FASTCDR_STRICT_BOOL
    current_position_++ << static_cast<std::uint8_t>(normalize_bool(bool_t));
#else
    current_position_++ << (bool_t ? static_cast<std::uint8_t>(1) : static_cast<std::uint8_t>(0));
#endif // if FASTCDR_STRICT_BOOL
}

FastCdr& FastCdr::serialize_bool_sequence(
        const std::vector<bool>& vector_t)
{
    state state_before_error(*this);

    *this << static_cast<std::int32_t>(vector_t.size());

    std::size_t total_size = vector_t.size() * sizeof(bool);

    if (((last_position_ - current_position_) >= total_size) || resize(total_size))
    {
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

FastCdr& FastCdr::deserialize_bool_sequence(
        std::vector<bool>& vector_t)
{
    std::uint32_t sequence_length = 0;
    state state_before_error(*this);

    *this >> sequence_length;

    std::size_t total_size = sequence_length * sizeof(bool);

    if ((last_position_ - current_position_) >= total_size)
    {
        vector_t.resize(sequence_length);
        for (std::uint32_t count = 0; count < sequence_length; ++count)
        {
            std::uint8_t value = 0;
            current_position_++ >> value;

            if (value == 1)
            {
                vector_t[count] = true;
            }
            else if (value == 0)
            {
                vector_t[count] = false;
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

FastCdr& FastCdr::deserialize_string_sequence(
        std::string*& sequence_t,
        std::size_t& num_elements)
{
    std::uint32_t sequence_length = 0;
    state state_before_error(*this);

    deserialize(sequence_length);

    sequence_t = NULL;

    try
    {
        sequence_t = new std::string[sequence_length];
        deserialize_array(sequence_t, sequence_length);
    }
    catch (eprosima::fastcdr::exception::Exception& ex)
    {
        delete [] sequence_t;
        sequence_t = NULL;
        set_state(state_before_error);
        ex.raise();
    }
    catch (const std::exception& e)
    {
        delete [] sequence_t;
        sequence_t = NULL;
        set_state(state_before_error);
        std::string message("Unexpected exception while accessing the buffer stream: ");
        message += e.what();
        throw NotEnoughMemoryException(message.c_str());
    }
    catch (...)
    {
        delete [] sequence_t;
        sequence_t = NULL;
        set_state(state_before_error);
        throw NotEnoughMemoryException("Unexpected exception while accessing the buffer stream");
    }

    num_elements = sequence_length;
    return *this;
}

#if !FASTCDR_DISABLE_WSTRINGS
FastCdr& FastCdr::deserialize_wstring_sequence(
        std::wstring*& sequence_t,
        std::size_t& num_elements)
{
    std::uint32_t sequence_length = 0;
    state state_before_error(*this);

    deserialize(sequence_length);

    sequence_t = NULL;

    try
    {
        sequence_t = new std::wstring[sequence_length];
        deserialize_array(sequence_t, sequence_length);
    }
    catch (eprosima::fastcdr::exception::Exception& ex)
    {
        delete [] sequence_t;
        sequence_t = NULL;
        set_state(state_before_error);
        ex.raise();
    }
    catch (const std::exception& e)
    {
        delete [] sequence_t;
        sequence_t = NULL;
        set_state(state_before_error);
        std::string message("Unexpected exception while accessing the buffer stream: ");
        message += e.what();
        throw NotEnoughMemoryException(message.c_str());
    }
    catch (...)
    {
        delete [] sequence_t;
        sequence_t = NULL;
        set_state(state_before_error);
        throw NotEnoughMemoryException("Unexpected exception while accessing the buffer stream");
    }

    num_elements = sequence_length;
    return *this;
}

#endif // if !FASTCDR_DISABLE_WSTRINGS
