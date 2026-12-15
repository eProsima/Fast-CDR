// Copyright 2023 Proyectos y Sistemas de Mantenimiento SL (eProsima).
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

#include <gtest/gtest.h>

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <fastcdr/Cdr.h>
#include <fastcdr/CdrSizeCalculator.hpp>

using namespace eprosima::fastcdr;

using XCdrStreamValues =
        std::array<std::vector<unsigned char>,
                1 + EncodingAlgorithmFlag::PL_CDR + Cdr::Endianness::LITTLE_ENDIANNESS>;

using XCdrPlStreamValues =
        std::array<std::vector<unsigned char>,
                1 + Cdr::XCdrHeaderSelection::AUTO_WITH_LONG_HEADER_BY_DEFAULT>;

class XCdrv1Test : public ::testing::TestWithParam<std::tuple<EncodingAlgorithmFlag, CdrVersion>>
{
};

class XCdrv1PLTest : public ::testing::TestWithParam<Cdr::XCdrHeaderSelection>
{
};

template<class _T>
void xcdrv1_serialize_the_value(
        const XCdrPlStreamValues& expected_streams,
        Cdr::XCdrHeaderSelection header_selection,
        _T value)
{
    //{ Prepare buffer
    EncodingAlgorithmFlag encoding = EncodingAlgorithmFlag::PL_CDR;
    Cdr::Endianness endianness = Cdr::Endianness::LITTLE_ENDIANNESS;
    uint8_t tested_stream = 0 + static_cast<uint8_t>(header_selection);
    size_t total_size = expected_streams[tested_stream].size() + 4; // Extra needed space for temp LongMemberHeader
    auto buffer =
            std::unique_ptr<char, void (*)(
        void*)>{reinterpret_cast<char*>(calloc(total_size, sizeof(char))), free};
    FastBuffer fast_buffer(buffer.get(), total_size);
    Cdr cdr(fast_buffer, endianness, CdrVersion::XCDRv1);
    //}

    //{
    cdr.set_encoding_flag(encoding);
    cdr.serialize_encapsulation();
    Cdr::state enc_state(cdr);
    cdr.begin_serialize_type(enc_state, encoding);
    cdr.serialize_member(MemberId(1), value, header_selection);
    cdr.end_serialize_type(enc_state);
    cdr.set_dds_cdr_options({0, 0});
    Cdr::state enc_state_end(cdr);
    //}

    //{ Test encoded content
    ASSERT_EQ(cdr.get_serialized_data_length(), expected_streams[tested_stream].size());
    ASSERT_EQ(0, memcmp(buffer.get(), expected_streams[tested_stream].data(), expected_streams[tested_stream].size()));
    //}

    //{ Decoding optional not present
    _T dec_value {0};
    cdr.reset();
    cdr.read_encapsulation();
    ASSERT_EQ(cdr.get_encoding_flag(), encoding);
    ASSERT_EQ(cdr.endianness(), endianness);
    cdr.deserialize_type(encoding, [&dec_value](Cdr& cdr_inner, const MemberId& mid) -> bool
            {
                bool ret_value = true;
                switch (mid.id)
                {
                    case 1:
                        cdr_inner.deserialize_member(dec_value);
                        break;
                    default:
                        ret_value = false;
                        break;
                }

                return ret_value;
            });
    ASSERT_EQ(value, dec_value);
    Cdr::state dec_state_end(cdr);
    ASSERT_EQ(enc_state_end, dec_state_end);
    //}
}

/*!
 * @test Test the decoder can get the XCDR version from the encapsulation.
 * @code{.idl}
 * struct AutoSelectStruct
 * {
 *     @id(0)
 *     unsigned short value1;
 *     @id(1)
 *     unsigned long value2;
 * };
 * @endcode
 */
TEST_P(XCdrv1Test, auto_selection_on_decode)
{
    EncodingAlgorithmFlag encoding = std::get<0>(GetParam());
    Cdr::Endianness endianness = Cdr::Endianness::LITTLE_ENDIANNESS;
    auto buffer =
            std::unique_ptr<char, void (*)(
        void*)>{reinterpret_cast<char*>(calloc(100, sizeof(char))), free};
    FastBuffer fast_buffer(buffer.get(), 100);

    //{ Encode an ushort and an ulong.
    Cdr cdr(fast_buffer, endianness, CdrVersion::XCDRv1);
    const uint16_t us {0x01FC};
    const uint32_t ul {0x01FC1FCD};
    cdr.set_encoding_flag(encoding);
    cdr.serialize_encapsulation();
    Cdr::state enc_state(cdr);
    cdr.begin_serialize_type(enc_state, encoding);
    cdr << MemberId(0) << us;
    cdr << MemberId(1) << ul;
    cdr.end_serialize_type(enc_state);
    cdr.set_dds_cdr_options({0, 0});
    //}

    //{ Decode an ushort and an ulong.
    Cdr dcdr(fast_buffer, endianness, std::get<1>(GetParam()));
    uint16_t dus{0};
    uint32_t dul{0};
    dcdr.read_encapsulation();
    ASSERT_EQ(dcdr.get_encoding_flag(), encoding);
    ASSERT_EQ(dcdr.endianness(), endianness);
    dcdr.deserialize_type(encoding, [&](Cdr& dcdr_inner, const MemberId& mid) -> bool
            {
                bool ret_value = true;
                switch (mid.id)
                {
                    case 0:
                        dcdr_inner >> dus;
                        break;
                    case 1:
                        dcdr_inner >> dul;
                        break;
                    default:
                        ret_value = false;
                        break;
                }

                return ret_value;
            });
    ASSERT_EQ(us, dus);
    ASSERT_EQ(ul, dul);
}

/*!
 * @test Test the encoder doesn't execute a POP(origin=0) when serializing a MMEMBER
 * @code{.idl}
 * struct AutoSelectStruct
 * {
 *     @id(0)
 *     @optional
 *     octet value1;
 *     @id(1)
 *     long long value2;
 * };
 * @endcode
 */
TEST_P(XCdrv1Test, push_origin_zero)
{
    constexpr uint8_t cval {0x1C};
    const optional<uint8_t> uc {cval};
    constexpr int64_t longlong_value {static_cast<int64_t>(0xCDCDCDCDCDCDCDDCll)};
    constexpr uint8_t ival {0xCD};
    constexpr uint8_t fval {0xDC};

    //{ Defining expected XCDR streams
    XCdrStreamValues expected_streams;
    expected_streams[0 + EncodingAlgorithmFlag::PLAIN_CDR + Cdr::Endianness::BIG_ENDIANNESS] =
    {
        0x00, 0x00, 0x00, 0x00, // Encapsulation
        0x00, 0x00, 0x00, 0x01, // ShortMemberHeader
        cval,                   // Octet
        0x00, 0x00, 0x00,       // Alignment
        0x00, 0x00, 0x00, 0x00, // Alignment
        ival, ival, ival, ival, // LongLong
        ival, ival, ival, fval  // LongLong
    };
    expected_streams[0 + EncodingAlgorithmFlag::PLAIN_CDR + Cdr::Endianness::LITTLE_ENDIANNESS] =
    {
        0x00, 0x01, 0x00, 0x00, // Encapsulation
        0x00, 0x00, 0x01, 0x00, // ShortMemberHeader
        cval,                   // Octet
        0x00, 0x00, 0x00,       // Alignment
        0x00, 0x00, 0x00, 0x00, // Alignment
        fval, ival, ival, ival, // LongLong
        ival, ival, ival, ival  // LongLong
    };
    expected_streams[0 + EncodingAlgorithmFlag::PL_CDR + Cdr::Endianness::BIG_ENDIANNESS] =
    {
        0x00, 0x02, 0x00, 0x00, // Encapsulation
        0x00, 0x00, 0x00, 0x01, // ShortMemberHeader
        cval,                   // Octet
        0x00, 0x00, 0x00,       // Alignment
        0x00, 0x01, 0x00, 0x08, // ShortMemberHeader
        ival, ival, ival, ival, // LongLong
        ival, ival, ival, fval, // LongLong
        0x3F, 0x02, 0x00, 0x00  // Sentinel
    };
    expected_streams[0 + EncodingAlgorithmFlag::PL_CDR + Cdr::Endianness::LITTLE_ENDIANNESS] =
    {
        0x00, 0x03, 0x00, 0x00, // Encapsulation
        0x00, 0x00, 0x01, 0x00, // ShortMemberHeader
        cval,                   // Octet
        0x00, 0x00, 0x00,       // Alignment
        0x01, 0x00, 0x08, 0x00, // ShortMemberHeader
        fval, ival, ival, ival, // LongLong
        ival, ival, ival, ival, // LongLong
        0x02, 0x3F, 0x00, 0x00  // Sentinel
    };
    //}

    EncodingAlgorithmFlag encoding = std::get<0>(GetParam());
    Cdr::Endianness endianness = Cdr::Endianness::LITTLE_ENDIANNESS;
    uint8_t tested_stream = 0 + encoding + endianness;

    //{ Calculate encoded size.
    CdrSizeCalculator calculator(CdrVersion::XCDRv1);
    size_t current_alignment = 0;
    size_t calculated_size = calculator.begin_calculate_type_serialized_size(encoding, current_alignment);
    calculated_size += calculator.calculate_member_serialized_size(MemberId(0), uc, current_alignment);
    calculated_size += calculator.calculate_member_serialized_size(MemberId(1), longlong_value, current_alignment);
    calculated_size += calculator.end_calculate_type_serialized_size(encoding, current_alignment);
    calculated_size += 4; // Encapsulation
    //}

    auto buffer =
            std::unique_ptr<char, void (*)(
        void*)>{reinterpret_cast<char*>(calloc(100, sizeof(char))), free};
    FastBuffer fast_buffer(buffer.get(), 100);

    //{ Encode an ushort and an ulong.
    Cdr cdr(fast_buffer, endianness, CdrVersion::XCDRv1);
    cdr.set_encoding_flag(encoding);
    cdr.serialize_encapsulation();
    Cdr::state enc_state(cdr);
    cdr.begin_serialize_type(enc_state, encoding);
    cdr << MemberId(0) << uc;
    cdr << MemberId(1) << longlong_value;
    cdr.end_serialize_type(enc_state);
    cdr.set_dds_cdr_options({0, 0});
    //}

    //{ Test encoded content
    ASSERT_EQ(cdr.get_serialized_data_length(), expected_streams[tested_stream].size());
    ASSERT_EQ(cdr.get_serialized_data_length(), calculated_size);
    ASSERT_EQ(0, memcmp(buffer.get(), expected_streams[tested_stream].data(), expected_streams[tested_stream].size()));
    //}

    //{ Decode an optional octet and a long long.
    optional<uint8_t> duc{0};
    int64_t dlonglong_value{0};
    cdr.reset();
    cdr.read_encapsulation();
    ASSERT_EQ(cdr.get_encoding_flag(), encoding);
    ASSERT_EQ(cdr.endianness(), endianness);
    cdr.deserialize_type(encoding, [&](Cdr& cdr_inner, const MemberId& mid) -> bool
            {
                bool ret_value = true;
                switch (mid.id)
                {
                    case 0:
                        cdr_inner >> duc;
                        break;
                    case 1:
                        cdr_inner >> dlonglong_value;
                        break;
                    default:
                        ret_value = false;
                        break;
                }

                return ret_value;
            });
    ASSERT_EQ(uc, duc);
    ASSERT_EQ(longlong_value, dlonglong_value);
}

/*!
 * @test Test serialization of an octet member changing the XCdrHeaderSelection
 * @code{.idl}
 * struct PLOctetStruct
 * {
 *     @id(1)
 *     octet value1;
 * };
 * @endcode
 */
TEST_P(XCdrv1PLTest, pl_octet_member)
{
    constexpr unsigned char octet_value = 0xCD;

    //{ Defining expected XCDR streams
    XCdrPlStreamValues expected_streams;
    expected_streams[0 + Cdr::XCdrHeaderSelection::SHORT_HEADER] =
    {
        0x00, 0x03, 0x00, 0x00, // Encapsulation
        0x01, 0x00, 0x01, 0x00, // ShortMemberHeader
        octet_value,            // Octet
        0x00, 0x00, 0x00,       // Alignment
        0x02, 0x3F, 0x00, 0x00  // Sentinel
    };
    expected_streams[0 + Cdr::XCdrHeaderSelection::LONG_HEADER] =
    {
        0x00, 0x03, 0x00, 0x00, // Encapsulation
        0x01, 0x3F, 0x08, 0x00, // LongMemberHeader
        0x01, 0x00, 0x00, 0x00, // Member ID and flags
        0x01, 0x00, 0x00, 0x00, // Size
        octet_value,            // Octet
        0x00, 0x00, 0x00,       // Alignment
        0x02, 0x3F, 0x00, 0x00  // Sentinel
    };
    expected_streams[0 + Cdr::XCdrHeaderSelection::AUTO_WITH_SHORT_HEADER_BY_DEFAULT] =
    {
        0x00, 0x03, 0x00, 0x00, // Encapsulation
        0x01, 0x00, 0x01, 0x00, // ShortMemberHeader
        octet_value,            // Octet
        0x00, 0x00, 0x00,       // Alignment
        0x02, 0x3F, 0x00, 0x00  // Sentinel
    };
    expected_streams[0 + Cdr::XCdrHeaderSelection::AUTO_WITH_LONG_HEADER_BY_DEFAULT] =
    {
        0x00, 0x03, 0x00, 0x00, // Encapsulation
        0x01, 0x00, 0x01, 0x00, // ShortMemberHeader
        octet_value,            // Octet
        0x00, 0x00, 0x00,       // Alignment
        0x02, 0x3F, 0x00, 0x00  // Sentinel
    };
    //}

    Cdr::XCdrHeaderSelection header_selection {GetParam()};
    xcdrv1_serialize_the_value(expected_streams, header_selection, octet_value);
}

/*!
 * @test Test serialization of a long member changing the XCdrHeaderSelection
 * @code{.idl}
 * struct PLLongStruct
 * {
 *     @id(1)
 *     long value1;
 * };
 * @endcode
 */
TEST_P(XCdrv1PLTest, pl_long_member)
{
    constexpr int32_t long_value {static_cast<int32_t>(0xDCCDCDCD)};
    constexpr uint8_t ival {0xCD};
    constexpr uint8_t fval {0xDC};

    //{ Defining expected XCDR streams
    XCdrPlStreamValues expected_streams;
    expected_streams[0 + Cdr::XCdrHeaderSelection::SHORT_HEADER] =
    {
        0x00, 0x03, 0x00, 0x00, // Encapsulation
        0x01, 0x00, 0x04, 0x00, // ShortMemberHeader
        ival, ival, ival, fval, // Long
        0x02, 0x3F, 0x00, 0x00  // Sentinel
    };
    expected_streams[0 + Cdr::XCdrHeaderSelection::LONG_HEADER] =
    {
        0x00, 0x03, 0x00, 0x00, // Encapsulation
        0x01, 0x3F, 0x08, 0x00, // LongMemberHeader
        0x01, 0x00, 0x00, 0x00, // Member ID and flags
        0x04, 0x00, 0x00, 0x00, // Size
        ival, ival, ival, fval, // Long
        0x02, 0x3F, 0x00, 0x00  // Sentinel
    };
    expected_streams[0 + Cdr::XCdrHeaderSelection::AUTO_WITH_SHORT_HEADER_BY_DEFAULT] =
    {
        0x00, 0x03, 0x00, 0x00, // Encapsulation
        0x01, 0x00, 0x04, 0x00, // ShortMemberHeader
        ival, ival, ival, fval, // Long
        0x02, 0x3F, 0x00, 0x00  // Sentinel
    };
    expected_streams[0 + Cdr::XCdrHeaderSelection::AUTO_WITH_LONG_HEADER_BY_DEFAULT] =
    {
        0x00, 0x03, 0x00, 0x00, // Encapsulation
        0x01, 0x00, 0x04, 0x00, // ShortMemberHeader
        ival, ival, ival, fval, // Long
        0x02, 0x3F, 0x00, 0x00  // Sentinel
    };
    //}

    Cdr::XCdrHeaderSelection header_selection {GetParam()};
    xcdrv1_serialize_the_value(expected_streams, header_selection, long_value);
}

/*!
 * @test Test an exception is thrown when the user sets XCdrHeaderSelection::SHORT_HEADER but a long header is needed.
 * @code{.idl}
 * struct PLExceptionStruct
 * {
 *     @id(16383)
 *     long value;
 * };
 * @endcode
 */
TEST(XCdrv1PLTest, exception_long_header)
{
    //{ Prepare buffer
    EncodingAlgorithmFlag encoding = EncodingAlgorithmFlag::PL_CDR;
    Cdr::Endianness endianness = Cdr::Endianness::LITTLE_ENDIANNESS;
    auto buffer =
            std::unique_ptr<char, void (*)(
        void*)>{reinterpret_cast<char*>(calloc(10, sizeof(char))), free};
    FastBuffer fast_buffer(buffer.get(), 10);
    Cdr cdr(fast_buffer, endianness, CdrVersion::XCDRv1);
    //}

    //{
    cdr.set_encoding_flag(encoding);
    cdr.serialize_encapsulation();
    Cdr::state enc_state(cdr);
    cdr.begin_serialize_type(enc_state, encoding);
    int32_t value {1};
    EXPECT_THROW(cdr.serialize_member(MemberId(16383), value, Cdr::XCdrHeaderSelection::SHORT_HEADER),
            exception::BadParamException);
    //}
}

INSTANTIATE_TEST_SUITE_P(
    XCdrTest,
    XCdrv1Test,
    ::testing::Values(
        std::make_tuple(EncodingAlgorithmFlag::PLAIN_CDR, CdrVersion::XCDRv1),
        std::make_tuple(EncodingAlgorithmFlag::PLAIN_CDR, CdrVersion::XCDRv2),
        std::make_tuple(EncodingAlgorithmFlag::PL_CDR, CdrVersion::XCDRv1),
        std::make_tuple(EncodingAlgorithmFlag::PL_CDR, CdrVersion::XCDRv2)
        ));

INSTANTIATE_TEST_SUITE_P(
    XCdrTest,
    XCdrv1PLTest,
    ::testing::Values(
        Cdr::XCdrHeaderSelection::SHORT_HEADER,
        Cdr::XCdrHeaderSelection::LONG_HEADER,
        Cdr::XCdrHeaderSelection::AUTO_WITH_SHORT_HEADER_BY_DEFAULT,
        Cdr::XCdrHeaderSelection::AUTO_WITH_LONG_HEADER_BY_DEFAULT
        ));

/*!
 * @test Regression test for optional string with extra alignment sent by RTI (#23838)
 * @code{.idl}
 * struct OptinalStringWithExtraAlignment
 * {
 *     @optional string<100> str;
 *     unsigned short value;
 * };
 * @endcode
 */
TEST(XCdrTest, optional_string_with_extra_alignment)
{
    std::array<char, 18> fail_case_buffer {
        0x00, 0x01, 0x00, 0x00, // Encapsulation
        0x00, 0x00, 0x08, 0x00, // ShortMemberHeader
        0x03, 0x00, 0x00, 0x00, // String length
        0x41, 0x42, 0x00,       // String
        0x00,                   // Extra alignment byte
        0x30, 0x00              // Short
    };

    EncodingAlgorithmFlag encoding = EncodingAlgorithmFlag::PLAIN_CDR;
    Cdr::Endianness endianness = Cdr::Endianness::LITTLE_ENDIANNESS;
    FastBuffer fast_buffer(fail_case_buffer.data(), fail_case_buffer.size());
    Cdr cdr(fast_buffer, endianness, CdrVersion::XCDRv1);
    cdr.read_encapsulation();
    ASSERT_EQ(cdr.get_encoding_flag(), encoding);
    ASSERT_EQ(cdr.endianness(), endianness);

    optional<fixed_string<100>> dvalue;
    uint16_t short_dvalue {0};
    cdr.deserialize_type(encoding, [&](Cdr& cdr_inner, const MemberId& mid)->bool
            {
                bool ret_value = true;

                switch (mid.id)
                {
                    case 0:
                        cdr_inner >> dvalue;
                        break;
                    case 1:
                        cdr_inner >> short_dvalue;
                        break;
                    default:
                        ret_value = false;
                }

                return ret_value;
            });
    ASSERT_TRUE(dvalue.has_value());
    ASSERT_STREQ("AB", dvalue.value());
    ASSERT_EQ(0x30, short_dvalue);
}

/*!
 * @test Regression test for a member of a mutable structure with extra alignment bytes included in its member size.
 * Both ShortMemberHeader and LongMemberHeader are tested.
 * @code{.idl}
 * @mutable
 * struct MutableStringWithExtraAlignment
 * {
 *     string<100> str;
 *     unsigned short value;
 * };
 * @endcode
 */
TEST(XCdrTest, mutable_string_with_extra_alignment)
{
    std::vector<std::pair<Cdr::Endianness, std::vector<char>>> test_buffers {
        {
            Cdr::Endianness::BIG_ENDIANNESS,
            {
                0x00, 0x02, 0x00, 0x00, // Encapsulation
                0x00, 0x00, 0x00, 0x08, // ShortMemberHeader
                0x00, 0x00, 0x00, 0x03, // String length
                0x41, 0x42, 0x00,       // String
                0x00,                   // Extra alignment byte
                0x00, 0x01, 0x00, 0x02, // ShortMemberHeader
                0x00, 0x30,             // Short
                0x00, 0x00,             // Alignment
                0x3F, 0x02, 0x00, 0x00  // Sentinel
            }
        },
        {
            Cdr::Endianness::LITTLE_ENDIANNESS,
            {
                0x00, 0x03, 0x00, 0x00, // Encapsulation
                0x00, 0x00, 0x08, 0x00, // ShortMemberHeader
                0x03, 0x00, 0x00, 0x00, // String length
                0x41, 0x42, 0x00,       // String
                0x00,                   // Extra alignment byte
                0x01, 0x00, 0x02, 0x00, // ShortMemberHeader
                0x30, 0x00,             // Short
                0x00, 0x00,             // Alignment
                0x02, 0x3F, 0x00, 0x00  // Sentinel
            }
        },
        {
            Cdr::Endianness::BIG_ENDIANNESS,
            {
                0x00, 0x02, 0x00, 0x00, // Encapsulation
                0x3F, 0x01, 0x00, 0x08, // LongMemberHeader
                0x00, 0x00, 0x00, 0x00, // Member ID and flags
                0x00, 0x00, 0x00, 0x08, // Size
                0x00, 0x00, 0x00, 0x03, // String length
                0x41, 0x42, 0x00,       // String
                0x00,                   // Extra alignment byte
                0x00, 0x01, 0x00, 0x02, // ShortMemberHeader
                0x00, 0x30,             // Short
                0x00, 0x00,             // Alignment
                0x3F, 0x02, 0x00, 0x00  // Sentinel
            }
        },
        {
            Cdr::Endianness::LITTLE_ENDIANNESS,
            {
                0x00, 0x03, 0x00, 0x00, // Encapsulation
                0x01, 0x3F, 0x08, 0x00, // LongMemberHeader
                0x00, 0x00, 0x00, 0x00, // Member ID and flags
                0x08, 0x00, 0x00, 0x00, // Size
                0x03, 0x00, 0x00, 0x00, // String length
                0x41, 0x42, 0x00,       // String
                0x00,                   // Extra alignment byte
                0x01, 0x00, 0x02, 0x00, // ShortMemberHeader
                0x30, 0x00,             // Short
                0x00, 0x00,             // Alignment
                0x02, 0x3F, 0x00, 0x00  // Sentinel
            }
        }
    };

    for (auto& test_case : test_buffers)
    {
        EncodingAlgorithmFlag encoding = EncodingAlgorithmFlag::PL_CDR;
        Cdr::Endianness endianness = test_case.first;
        std::vector<char>& test_buffer = test_case.second;
        FastBuffer fast_buffer(test_buffer.data(), test_buffer.size());
        Cdr cdr(fast_buffer, endianness, CdrVersion::XCDRv1);
        cdr.read_encapsulation();
        ASSERT_EQ(cdr.get_encoding_flag(), encoding);
        ASSERT_EQ(cdr.endianness(), endianness);

        fixed_string<100> dvalue;
        uint16_t short_dvalue {0};
        cdr.deserialize_type(encoding, [&](Cdr& cdr_inner, const MemberId& mid)->bool
                {
                    bool ret_value = true;

                    switch (mid.id)
                    {
                        case 0:
                            cdr_inner >> dvalue;
                            break;
                        case 1:
                            cdr_inner >> short_dvalue;
                            break;
                        default:
                            ret_value = false;
                    }

                    return ret_value;
                });
        ASSERT_STREQ("AB", dvalue);
        ASSERT_EQ(0x30, short_dvalue);
        ASSERT_EQ(test_buffer.size(), cdr.get_serialized_data_length());
    }
}

/*!
 * @test Test an exception is thrown when the member size provided by the member header of a mutable structure is lower
 * than the real decoded member size.
 * Both ShortMemberHeader and LongMemberHeader are tested.
 * @code{.idl}
 * @mutable
 * struct MutableStringWithWrongMemberSize
 * {
 *     string<100> str;
 *     unsigned short value;
 * };
 * @endcode
 */
TEST(XCdrTest, mutable_string_with_lower_member_size)
{
    std::vector<std::pair<Cdr::Endianness, std::vector<char>>> fail_case_buffers {
        {
            Cdr::Endianness::BIG_ENDIANNESS,
            {
                0x00, 0x02, 0x00, 0x00, // Encapsulation
                0x00, 0x00, 0x00, 0x04, // ShortMemberHeader
                0x00, 0x00, 0x00, 0x03, // String length
                0x41, 0x42, 0x00,       // String
                0x00,                   // Alignment
                0x00, 0x01, 0x00, 0x02, // ShortMemberHeader
                0x00, 0x30,             // Short
                0x00, 0x00,             // Alignment
                0x3F, 0x02, 0x00, 0x00  // Sentinel
            }
        },
        {
            Cdr::Endianness::LITTLE_ENDIANNESS,
            {
                0x00, 0x03, 0x00, 0x00, // Encapsulation
                0x00, 0x00, 0x04, 0x00, // ShortMemberHeader
                0x03, 0x00, 0x00, 0x00, // String length
                0x41, 0x42, 0x00,       // String
                0x00,                   // Alignment
                0x01, 0x00, 0x02, 0x00, // ShortMemberHeader
                0x30, 0x00,             // Short
                0x00, 0x00,             // Alignment
                0x02, 0x3F, 0x00, 0x00  // Sentinel
            }
        },
        {
            Cdr::Endianness::BIG_ENDIANNESS,
            {
                0x00, 0x02, 0x00, 0x00, // Encapsulation
                0x3F, 0x01, 0x00, 0x08, // LongMemberHeader
                0x00, 0x00, 0x00, 0x00, // Member ID and flags
                0x00, 0x00, 0x00, 0x04, // Size
                0x00, 0x00, 0x00, 0x03, // String length
                0x41, 0x42, 0x00,       // String
                0x00,                   // Alignment
                0x00, 0x01, 0x00, 0x02, // ShortMemberHeader
                0x00, 0x30,             // Short
                0x00, 0x00,             // Alignment
                0x3F, 0x02, 0x00, 0x00  // Sentinel
            }
        },
        {
            Cdr::Endianness::LITTLE_ENDIANNESS,
            {
                0x00, 0x03, 0x00, 0x00, // Encapsulation
                0x01, 0x3F, 0x08, 0x00, // LongMemberHeader
                0x00, 0x00, 0x00, 0x00, // Member ID and flags
                0x04, 0x00, 0x00, 0x00, // Size
                0x03, 0x00, 0x00, 0x00, // String length
                0x41, 0x42, 0x00,       // String
                0x00,                   // Alignment
                0x01, 0x00, 0x02, 0x00, // ShortMemberHeader
                0x30, 0x00,             // Short
                0x00, 0x00,             // Alignment
                0x02, 0x3F, 0x00, 0x00  // Sentinel
            }
        }
    };

    for (auto& test_case : fail_case_buffers)
    {
        EncodingAlgorithmFlag encoding = EncodingAlgorithmFlag::PL_CDR;
        Cdr::Endianness endianness = test_case.first;
        std::vector<char>& fail_case_buffer = test_case.second;
        FastBuffer fast_buffer(fail_case_buffer.data(), fail_case_buffer.size());
        Cdr cdr(fast_buffer, endianness, CdrVersion::XCDRv1);
        cdr.read_encapsulation();
        ASSERT_EQ(cdr.get_encoding_flag(), encoding);
        ASSERT_EQ(cdr.endianness(), endianness);

        fixed_string<100> dvalue;
        uint16_t short_dvalue {0};
        EXPECT_THROW(cdr.deserialize_type(encoding, [&](Cdr& cdr_inner, const MemberId& mid)->bool
                {
                    bool ret_value = true;

                    switch (mid.id)
                    {
                        case 0:
                            cdr_inner >> dvalue;
                            break;
                        case 1:
                            cdr_inner >> short_dvalue;
                            break;
                        default:
                            ret_value = false;
                    }

                    return ret_value;
                }), exception::BadParamException);
    }
}

/*!
 * @test Test an exception is thrown when the last member of a mutable structure ends at the end of the buffer
 * in a position not aligned to 4. Decoding the next member header must not align the read cursor past the end of the
 * buffer.
 * The member is 1, 2 and 3 octets long, so 3, 2 and 1 alignment bytes are missing.
 * @code{.idl}
 * @mutable
 * struct MutableOctets
 * {
 *     octet values[N];
 * };
 * @endcode
 */
TEST(XCdrTest, mutable_member_ends_unaligned_at_buffer_end)
{
    struct TestCase
    {
        Cdr::Endianness endianness;
        uint8_t num_octets;
        std::vector<char> buffer;
    };

    std::vector<TestCase> fail_cases {
        {Cdr::Endianness::BIG_ENDIANNESS, 1, {
             0x00, 0x02, 0x00, 0x00, // Encapsulation
             0x00, 0x00, 0x00, 0x01, // ShortMemberHeader
             0x0A                    // Octets
         }},
        {Cdr::Endianness::BIG_ENDIANNESS, 2, {
             0x00, 0x02, 0x00, 0x00, // Encapsulation
             0x00, 0x00, 0x00, 0x02, // ShortMemberHeader
             0x0A, 0x0B              // Octets
         }},
        {Cdr::Endianness::BIG_ENDIANNESS, 3, {
             0x00, 0x02, 0x00, 0x00, // Encapsulation
             0x00, 0x00, 0x00, 0x03, // ShortMemberHeader
             0x0A, 0x0B, 0x0C        // Octets
         }},
        {Cdr::Endianness::LITTLE_ENDIANNESS, 1, {
             0x00, 0x03, 0x00, 0x00, // Encapsulation
             0x00, 0x00, 0x01, 0x00, // ShortMemberHeader
             0x0A                    // Octets
         }},
        {Cdr::Endianness::LITTLE_ENDIANNESS, 2, {
             0x00, 0x03, 0x00, 0x00, // Encapsulation
             0x00, 0x00, 0x02, 0x00, // ShortMemberHeader
             0x0A, 0x0B              // Octets
         }},
        {Cdr::Endianness::LITTLE_ENDIANNESS, 3, {
             0x00, 0x03, 0x00, 0x00, // Encapsulation
             0x00, 0x00, 0x03, 0x00, // ShortMemberHeader
             0x0A, 0x0B, 0x0C        // Octets
         }}
    };

    for (auto& test_case : fail_cases)
    {
        EncodingAlgorithmFlag encoding = EncodingAlgorithmFlag::PL_CDR;
        FastBuffer fast_buffer(test_case.buffer.data(), test_case.buffer.size());
        Cdr cdr(fast_buffer, test_case.endianness, CdrVersion::XCDRv1);
        cdr.read_encapsulation();
        ASSERT_EQ(cdr.get_encoding_flag(), encoding);
        ASSERT_EQ(cdr.endianness(), test_case.endianness);

        EXPECT_THROW(cdr.deserialize_type(encoding, [&](Cdr& cdr_inner, const MemberId& mid)->bool
                {
                    bool ret_value = true;

                    switch (mid.id)
                    {
                        case 0:
                            for (uint8_t i = 0; i < test_case.num_octets; ++i)
                            {
                                uint8_t octet {0};
                                cdr_inner >> octet;
                            }
                            break;
                        default:
                            ret_value = false;
                    }

                    return ret_value;
                }), exception::NotEnoughMemoryException);
    }
}

/*!
 * @test Test an exception is thrown when the buffer ends inside the alignment bytes that precede the member header of an
 * optional member of a final structure. Decoding the member header must not align the read cursor past the end of the
 * buffer.
 * The buffer holds 1 and 2 of the 3 alignment bytes, so 2 and 1 alignment bytes are missing.
 * @code{.idl}
 * @final
 * struct FinalOctetAndOptional
 * {
 *     octet value;
 *     @optional long opt_value;
 * };
 * @endcode
 */
TEST(XCdrTest, optional_member_header_beyond_buffer_end)
{
    std::vector<std::pair<Cdr::Endianness, std::vector<char>>> fail_case_buffers {
        {
            Cdr::Endianness::BIG_ENDIANNESS,
            {
                0x00, 0x00, 0x00, 0x00, // Encapsulation
                0x0A,                   // Octet
                0x00                    // Incomplete alignment
            }
        },
        {
            Cdr::Endianness::BIG_ENDIANNESS,
            {
                0x00, 0x00, 0x00, 0x00, // Encapsulation
                0x0A,                   // Octet
                0x00, 0x00              // Incomplete alignment
            }
        },
        {
            Cdr::Endianness::LITTLE_ENDIANNESS,
            {
                0x00, 0x01, 0x00, 0x00, // Encapsulation
                0x0A,                   // Octet
                0x00                    // Incomplete alignment
            }
        },
        {
            Cdr::Endianness::LITTLE_ENDIANNESS,
            {
                0x00, 0x01, 0x00, 0x00, // Encapsulation
                0x0A,                   // Octet
                0x00, 0x00              // Incomplete alignment
            }
        }
    };

    for (auto& test_case : fail_case_buffers)
    {
        EncodingAlgorithmFlag encoding = EncodingAlgorithmFlag::PLAIN_CDR;
        Cdr::Endianness endianness = test_case.first;
        std::vector<char>& fail_case_buffer = test_case.second;
        FastBuffer fast_buffer(fail_case_buffer.data(), fail_case_buffer.size());
        Cdr cdr(fast_buffer, endianness, CdrVersion::XCDRv1);
        cdr.read_encapsulation();
        ASSERT_EQ(cdr.get_encoding_flag(), encoding);
        ASSERT_EQ(cdr.endianness(), endianness);

        uint8_t octet_value {0};
        optional<int32_t> opt_value;
        EXPECT_THROW(cdr.deserialize_type(encoding, [&](Cdr& cdr_inner, const MemberId& mid)->bool
                {
                    bool ret_value = true;

                    switch (mid.id)
                    {
                        case 0:
                            cdr_inner >> octet_value;
                            break;
                        case 1:
                            cdr_inner >> opt_value;
                            break;
                        default:
                            ret_value = false;
                    }

                    return ret_value;
                }), exception::NotEnoughMemoryException);
    }
}

/*!
 * @test Test an exception is thrown when the member size provided by the member header of a mutable structure is
 * greater than the remaining bytes in the buffer. Skipping the unused bytes of the member must not move the read cursor
 * past the end of the buffer.
 * ShortMemberHeader is tested with a large size and with a size exceeding the buffer by just one byte.
 * LongMemberHeader is tested with a size that does not fit in a ShortMemberHeader.
 * @code{.idl}
 * @mutable
 * struct MutableLong
 * {
 *     long value;
 * };
 * @endcode
 */
TEST(XCdrTest, mutable_member_size_beyond_buffer_end)
{
    std::vector<std::pair<Cdr::Endianness, std::vector<char>>> fail_case_buffers {
        {
            Cdr::Endianness::BIG_ENDIANNESS,
            {
                0x00, 0x02, 0x00, 0x00, // Encapsulation
                0x00, 0x00, 0x10, 0x00, // ShortMemberHeader (size 0x1000)
                0x00, 0x00, 0x00, 0x2A, // Long
                0x3F, 0x02, 0x00, 0x00  // Sentinel
            }
        },
        {
            Cdr::Endianness::BIG_ENDIANNESS,
            {
                0x00, 0x02, 0x00, 0x00, // Encapsulation
                0x00, 0x00, 0x00, 0x09, // ShortMemberHeader (size 9, one byte beyond the buffer)
                0x00, 0x00, 0x00, 0x2A, // Long
                0x3F, 0x02, 0x00, 0x00  // Sentinel
            }
        },
        {
            Cdr::Endianness::BIG_ENDIANNESS,
            {
                0x00, 0x02, 0x00, 0x00, // Encapsulation
                0x3F, 0x01, 0x00, 0x08, // LongMemberHeader
                0x00, 0x00, 0x00, 0x00, // Member ID and flags
                0x00, 0x01, 0x00, 0x00, // Size (0x10000)
                0x00, 0x00, 0x00, 0x2A, // Long
                0x3F, 0x02, 0x00, 0x00  // Sentinel
            }
        },
        {
            Cdr::Endianness::LITTLE_ENDIANNESS,
            {
                0x00, 0x03, 0x00, 0x00, // Encapsulation
                0x00, 0x00, 0x00, 0x10, // ShortMemberHeader (size 0x1000)
                0x2A, 0x00, 0x00, 0x00, // Long
                0x02, 0x3F, 0x00, 0x00  // Sentinel
            }
        },
        {
            Cdr::Endianness::LITTLE_ENDIANNESS,
            {
                0x00, 0x03, 0x00, 0x00, // Encapsulation
                0x00, 0x00, 0x09, 0x00, // ShortMemberHeader (size 9, one byte beyond the buffer)
                0x2A, 0x00, 0x00, 0x00, // Long
                0x02, 0x3F, 0x00, 0x00  // Sentinel
            }
        },
        {
            Cdr::Endianness::LITTLE_ENDIANNESS,
            {
                0x00, 0x03, 0x00, 0x00, // Encapsulation
                0x01, 0x3F, 0x08, 0x00, // LongMemberHeader
                0x00, 0x00, 0x00, 0x00, // Member ID and flags
                0x00, 0x00, 0x01, 0x00, // Size (0x10000)
                0x2A, 0x00, 0x00, 0x00, // Long
                0x02, 0x3F, 0x00, 0x00  // Sentinel
            }
        }
    };

    for (auto& test_case : fail_case_buffers)
    {
        EncodingAlgorithmFlag encoding = EncodingAlgorithmFlag::PL_CDR;
        Cdr::Endianness endianness = test_case.first;
        std::vector<char>& fail_case_buffer = test_case.second;
        FastBuffer fast_buffer(fail_case_buffer.data(), fail_case_buffer.size());
        Cdr cdr(fast_buffer, endianness, CdrVersion::XCDRv1);
        cdr.read_encapsulation();
        ASSERT_EQ(cdr.get_encoding_flag(), encoding);
        ASSERT_EQ(cdr.endianness(), endianness);

        int32_t long_value {0};
        EXPECT_THROW(cdr.deserialize_type(encoding, [&](Cdr& cdr_inner, const MemberId& mid)->bool
                {
                    bool ret_value = true;
                    switch (mid.id)
                    {
                        case 0:
                            cdr_inner >> long_value;
                            break;
                        default:
                            ret_value = false;

                    }

                    return ret_value;
                }), exception::NotEnoughMemoryException);
    }
}

/*!
 * @test Test an exception is thrown when the member size provided by the member header of an unknown member of a
 * mutable structure is greater than the remaining bytes in the buffer. Skipping the unknown member must not move the
 * read cursor past the end of the buffer.
 * The stream contains member 1, which the decoding type does not know.
 * ShortMemberHeader is tested with a large size and with a size exceeding the buffer by just one byte.
 * LongMemberHeader is tested with a size that does not fit in a ShortMemberHeader.
 * @code{.idl}
 * @mutable
 * struct MutableLong
 * {
 *     long value;
 * };
 * @endcode
 */
TEST(XCdrTest, mutable_unknown_member_size_beyond_buffer_end)
{
    std::vector<std::pair<Cdr::Endianness, std::vector<char>>> fail_case_buffers {
        {
            Cdr::Endianness::BIG_ENDIANNESS,
            {
                0x00, 0x02, 0x00, 0x00, // Encapsulation
                0x00, 0x01, 0x10, 0x00, // ShortMemberHeader (unknown id 1, size 0x1000)
                0x00, 0x00, 0x00, 0x2A, // Unknown member data
                0x3F, 0x02, 0x00, 0x00  // Sentinel
            }
        },
        {
            Cdr::Endianness::BIG_ENDIANNESS,
            {
                0x00, 0x02, 0x00, 0x00, // Encapsulation
                0x00, 0x01, 0x00, 0x09, // ShortMemberHeader (unknown id 1, size 9, one byte beyond the buffer)
                0x00, 0x00, 0x00, 0x2A, // Unknown member data
                0x3F, 0x02, 0x00, 0x00  // Sentinel
            }
        },
        {
            Cdr::Endianness::BIG_ENDIANNESS,
            {
                0x00, 0x02, 0x00, 0x00, // Encapsulation
                0x3F, 0x01, 0x00, 0x08, // LongMemberHeader
                0x00, 0x00, 0x00, 0x01, // Member ID and flags (unknown id 1)
                0x00, 0x01, 0x00, 0x00, // Size (0x10000)
                0x00, 0x00, 0x00, 0x2A, // Unknown member data
                0x3F, 0x02, 0x00, 0x00  // Sentinel
            }
        },
        {
            Cdr::Endianness::LITTLE_ENDIANNESS,
            {
                0x00, 0x03, 0x00, 0x00, // Encapsulation
                0x01, 0x00, 0x00, 0x10, // ShortMemberHeader (unknown id 1, size 0x1000)
                0x2A, 0x00, 0x00, 0x00, // Unknown member data
                0x02, 0x3F, 0x00, 0x00  // Sentinel
            }
        },
        {
            Cdr::Endianness::LITTLE_ENDIANNESS,
            {
                0x00, 0x03, 0x00, 0x00, // Encapsulation
                0x01, 0x00, 0x09, 0x00, // ShortMemberHeader (unknown id 1, size 9, one byte beyond the buffer)
                0x2A, 0x00, 0x00, 0x00, // Unknown member data
                0x02, 0x3F, 0x00, 0x00  // Sentinel
            }
        },
        {
            Cdr::Endianness::LITTLE_ENDIANNESS,
            {
                0x00, 0x03, 0x00, 0x00, // Encapsulation
                0x01, 0x3F, 0x08, 0x00, // LongMemberHeader
                0x01, 0x00, 0x00, 0x00, // Member ID and flags (unknown id 1)
                0x00, 0x00, 0x01, 0x00, // Size (0x10000)
                0x2A, 0x00, 0x00, 0x00, // Unknown member data
                0x02, 0x3F, 0x00, 0x00  // Sentinel
            }
        }
    };

    for (auto& test_case : fail_case_buffers)
    {
        EncodingAlgorithmFlag encoding = EncodingAlgorithmFlag::PL_CDR;
        Cdr::Endianness endianness = test_case.first;
        std::vector<char>& fail_case_buffer = test_case.second;
        FastBuffer fast_buffer(fail_case_buffer.data(), fail_case_buffer.size());
        Cdr cdr(fast_buffer, endianness, CdrVersion::XCDRv1);
        cdr.read_encapsulation();
        ASSERT_EQ(cdr.get_encoding_flag(), encoding);
        ASSERT_EQ(cdr.endianness(), endianness);

        int32_t long_value {0};
        EXPECT_THROW(cdr.deserialize_type(encoding, [&](Cdr& cdr_inner, const MemberId& mid)->bool
                {
                    bool ret_value = true;

                    switch (mid.id)
                    {
                        case 0:
                            cdr_inner >> long_value;
                            break;
                        default:
                            ret_value = false;
                    }

                    return ret_value;
                }), exception::NotEnoughMemoryException);
    }
}

/*!
 * @test Test an exception is thrown when a member header of a mutable structure uses a reserved member identifier.
 * Member identifiers from 0x3F01 to 0x3FFF are reserved. PID_EXTENDED (0x3F01), PID_SENTINEL (0x3F02) and PID_IGNORE
 * (0x3F03) are valid, and the rest are reserved for future use.
 * @code{.idl}
 * @mutable
 * struct MutableLong
 * {
 *     long value;
 * };
 * @endcode
 */
TEST(XCdrTest, mutable_reserved_member_id)
{
    for (uint8_t lowerByteID : {uint8_t{0x04}, uint8_t{0xFF}})
    {
        char buffer[] {
            0x00, 0x03, 0x00, 0x00, // Encapsulation (PL_CDR, little endian)
            static_cast<char>(lowerByteID), 0x3F, 0x04, 0x00, // ShortMemberHeader (ID 0x3F04 or 0x3FFF, size 4)
            0x2A, 0x00, 0x00, 0x00, // Member data
            0x02, 0x3F, 0x00, 0x00  // Sentinel
        };
        FastBuffer fast_buffer(buffer, sizeof(buffer));
        Cdr cdr(fast_buffer, Cdr::DEFAULT_ENDIAN, CdrVersion::XCDRv1);
        cdr.read_encapsulation();
        int32_t value {0};
        EXPECT_THROW(cdr.deserialize_type(EncodingAlgorithmFlag::PL_CDR,
                [&](Cdr& cdr_inner, const MemberId& mid) -> bool
                {
                    if (0 != mid.id)
                    {
                        return false;
                    }
                    cdr_inner >> value;
                    return true;
                }), exception::BadParamException);
    }
}

/*!
 * @test Test a parameter with PID_IGNORE (0x3F03) inside a mutable structure is skipped.
 * The ignored parameter contains bytes that would be decoded as member 0 if it were not skipped.
 * @code{.idl}
 * @mutable
 * struct MutableLong
 * {
 *     long value;
 * };
 * @endcode
 */
TEST(XCdrTest, mutable_ignored_member)
{
    char buffer[] {
        0x00, 0x03, 0x00, 0x00, // Encapsulation (PL_CDR, little endian)
        0x00, 0x00, 0x04, 0x00, // ShortMemberHeader (id 0, size 4)
        0x2A, 0x00, 0x00, 0x00, // Member data
        0x03, 0x3F, 0x08, 0x00, // ShortMemberHeader (PID_IGNORE, size 8)
        0x00, 0x00, 0x04, 0x00, // Ignored data
        0x07, 0x00, 0x00, 0x00, // Ignored data
        0x02, 0x3F, 0x00, 0x00  // Sentinel
    };
    FastBuffer fast_buffer(buffer, sizeof(buffer));
    Cdr cdr(fast_buffer, Cdr::DEFAULT_ENDIAN, CdrVersion::XCDRv1);
    cdr.read_encapsulation();
    int32_t value {0};
    EXPECT_NO_THROW(cdr.deserialize_type(EncodingAlgorithmFlag::PL_CDR,
            [&](Cdr& cdr_inner, const MemberId& mid) -> bool
            {
                if (0 != mid.id)
                {
                    return false;
                }
                cdr_inner >> value;
                return true;
            }));
    EXPECT_EQ(value, 42);
    EXPECT_EQ(cdr.get_serialized_data_length(), sizeof(buffer));
}

/*!
 * @test Test an exception is thrown when the member size provided by the member header of an optional member of a
 * final structure is greater than the remaining bytes in the buffer. Skipping the unused bytes of the optional member
 * must not move the read cursor past the end of the buffer.
 * Every decoding function of optional members is tested: optional, optional external, and their try-construct
 * versions.
 * The member size is tested with a large value and with a value exceeding the buffer by just one byte.
 * @code{.idl}
 * struct OptionalStringWithWrongMemberSize
 * {
 *     @optional string<100> str;
 *     unsigned short value;
 * };
 * @endcode
 */
TEST(XCdrTest, optional_member_size_beyond_buffer_end)
{
    std::vector<std::pair<Cdr::Endianness, std::vector<char>>> fail_case_buffers {
        {
            Cdr::Endianness::BIG_ENDIANNESS,
            {
                0x00, 0x00, 0x00, 0x00, // Encapsulation
                0x00, 0x00, 0x10, 0x00, // ShortMemberHeader (size 0x1000)
                0x00, 0x00, 0x00, 0x03, // String length
                0x41, 0x42, 0x00,       // String
                0x00,                   // Alignment
                0x00, 0x30              // Short
            }
        },
        {
            Cdr::Endianness::BIG_ENDIANNESS,
            {
                0x00, 0x00, 0x00, 0x00, // Encapsulation
                0x00, 0x00, 0x00, 0x0B, // ShortMemberHeader (size 11, one byte beyond the buffer)
                0x00, 0x00, 0x00, 0x03, // String length
                0x41, 0x42, 0x00,       // String
                0x00,                   // Alignment
                0x00, 0x30              // Short
            }
        },
        {
            Cdr::Endianness::LITTLE_ENDIANNESS,
            {
                0x00, 0x01, 0x00, 0x00, // Encapsulation
                0x00, 0x00, 0x00, 0x10, // ShortMemberHeader (size 0x1000)
                0x03, 0x00, 0x00, 0x00, // String length
                0x41, 0x42, 0x00,       // String
                0x00,                   // Alignment
                0x30, 0x00              // Short
            }
        },
        {
            Cdr::Endianness::LITTLE_ENDIANNESS,
            {
                0x00, 0x01, 0x00, 0x00, // Encapsulation
                0x00, 0x00, 0x0B, 0x00, // ShortMemberHeader (size 11, one byte beyond the buffer)
                0x03, 0x00, 0x00, 0x00, // String length
                0x41, 0x42, 0x00,       // String
                0x00,                   // Alignment
                0x30, 0x00              // Short
            }
        }
    };

    // Decodes the structure, using decode_optional to decode the optional member.
    auto decode = [](std::vector<char>& buffer, Cdr::Endianness endianness,
                    const std::function<void(Cdr&)>& decode_optional)
            {
                EncodingAlgorithmFlag encoding = EncodingAlgorithmFlag::PLAIN_CDR;
                FastBuffer fast_buffer(buffer.data(), buffer.size());
                Cdr cdr(fast_buffer, endianness, CdrVersion::XCDRv1);
                cdr.read_encapsulation();
                ASSERT_EQ(cdr.get_encoding_flag(), encoding);
                ASSERT_EQ(cdr.endianness(), endianness);

                uint16_t short_value {0};
                cdr.deserialize_type(encoding, [&](Cdr& cdr_inner, const MemberId& mid)->bool
                        {
                            bool ret_value = true;

                            switch (mid.id)
                            {
                                case 0:
                                    decode_optional(cdr_inner);
                                    break;
                                case 1:
                                    cdr_inner >> short_value;
                                    break;
                                default:
                                    ret_value = false;
                            }

                            return ret_value;
                        });
            };

    for (auto& test_case : fail_case_buffers)
    {
        Cdr::Endianness endianness = test_case.first;
        std::vector<char>& fail_case_buffer = test_case.second;

        // optional<T>
        EXPECT_THROW(decode(fail_case_buffer, endianness, [](Cdr& cdr)
                {
                    optional<std::string> str_value;
                    cdr >> str_value;
                }), exception::NotEnoughMemoryException);

        // optional<external<T>>
        EXPECT_THROW(decode(fail_case_buffer, endianness, [](Cdr& cdr)
                {
                    optional<external<std::string>> str_value;
                    cdr >> str_value;
                }), exception::NotEnoughMemoryException);

        // optional<T> with try-construct
        EXPECT_THROW(decode(fail_case_buffer, endianness, [](Cdr& cdr)
                {
                    optional<std::string> str_value;
                    cdr.deserialize_member(str_value, CdrTryConstructFlag::FAIL, 100);
                }), exception::NotEnoughMemoryException);

        // optional<external<T>> with try-construct
        EXPECT_THROW(decode(fail_case_buffer, endianness, [](Cdr& cdr)
                {
                    optional<external<std::string>> str_value;
                    cdr.deserialize_member(str_value, CdrTryConstructFlag::FAIL, 100);
                }), exception::NotEnoughMemoryException);
    }
}

/*!
 * @test Test an optional member of a final structure is decoded when the member size provided by its member header
 * includes extra alignment bytes that reach exactly the end of the buffer. Skipping the unused bytes up to the end of
 * the buffer is valid and must not be refused.
 * Every decoding function of optional members is tested: optional, optional external, and their try-construct
 * versions.
 * @code{.idl}
 * struct OptionalStringWithExtraAlignmentAtEnd
 * {
 *     @optional string<100> str;
 * };
 * @endcode
 */
TEST(XCdrTest, optional_member_extra_bytes_reach_buffer_end)
{
    std::vector<std::pair<Cdr::Endianness, std::vector<char>>> test_buffers {
        {
            Cdr::Endianness::BIG_ENDIANNESS,
            {
                0x00, 0x00, 0x00, 0x00, // Encapsulation
                0x00, 0x00, 0x00, 0x08, // ShortMemberHeader (size 8, includes the extra alignment byte)
                0x00, 0x00, 0x00, 0x03, // String length
                0x41, 0x42, 0x00,       // String
                0x00                    // Extra alignment byte
            }
        },
        {
            Cdr::Endianness::LITTLE_ENDIANNESS,
            {
                0x00, 0x01, 0x00, 0x00, // Encapsulation
                0x00, 0x00, 0x08, 0x00, // ShortMemberHeader (size 8, includes the extra alignment byte)
                0x03, 0x00, 0x00, 0x00, // String length
                0x41, 0x42, 0x00,       // String
                0x00                    // Extra alignment byte
            }
        }
    };

    // Decodes the structure, using decode_optional to decode the optional member, and checks the whole buffer was
    // consumed.
    auto decode = [](std::vector<char>& buffer, Cdr::Endianness endianness,
                    const std::function<void(Cdr&)>& decode_optional)
            {
                EncodingAlgorithmFlag encoding = EncodingAlgorithmFlag::PLAIN_CDR;
                FastBuffer fast_buffer(buffer.data(), buffer.size());
                Cdr cdr(fast_buffer, endianness, CdrVersion::XCDRv1);
                cdr.read_encapsulation();
                ASSERT_EQ(cdr.get_encoding_flag(), encoding);
                ASSERT_EQ(cdr.endianness(), endianness);

                EXPECT_NO_THROW(cdr.deserialize_type(encoding, [&](Cdr& cdr_inner, const MemberId& mid)->bool
                        {
                            bool ret_value = true;

                            switch (mid.id)
                            {
                                case 0:
                                    decode_optional(cdr_inner);
                                    break;
                                default:
                                    ret_value = false;
                            }

                            return ret_value;
                        }));
                EXPECT_EQ(buffer.size(), cdr.get_serialized_data_length());
            };

    for (auto& test_case : test_buffers)
    {
        Cdr::Endianness endianness = test_case.first;
        std::vector<char>& test_buffer = test_case.second;

        // optional<T>
        {
            optional<std::string> str_value;
            decode(test_buffer, endianness, [&](Cdr& cdr)
                    {
                        cdr >> str_value;
                    });
            ASSERT_TRUE(str_value.has_value());
            EXPECT_EQ("AB", str_value.value());
        }

        // optional<external<T>>
        {
            optional<external<std::string>> str_value;
            decode(test_buffer, endianness, [&](Cdr& cdr)
                    {
                        cdr >> str_value;
                    });
            ASSERT_TRUE(str_value.has_value());
            EXPECT_EQ("AB", *str_value.value());
        }

        // optional<T> with try-construct
        {
            optional<std::string> str_value;
            decode(test_buffer, endianness, [&](Cdr& cdr)
                    {
                        cdr.deserialize_member(str_value, CdrTryConstructFlag::FAIL, 100);
                    });
            ASSERT_TRUE(str_value.has_value());
            EXPECT_EQ("AB", str_value.value());
        }

        // optional<external<T>> with try-construct
        {
            optional<external<std::string>> str_value;
            decode(test_buffer, endianness, [&](Cdr& cdr)
                    {
                        cdr.deserialize_member(str_value, CdrTryConstructFlag::FAIL, 100);
                    });
            ASSERT_TRUE(str_value.has_value());
            EXPECT_EQ("AB", *str_value.value());
        }
    }
}

