#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "packeteer.hpp"

// ---------------------------------------------------------------------------
// Test harness
// ---------------------------------------------------------------------------

#define CHECK(cond, msg)                                                       \
  do {                                                                         \
    if (!(cond)) {                                                             \
      std::printf("  FAIL: %s\n", msg);                                        \
      return false;                                                            \
    }                                                                          \
  } while (0)

// Helper: serialize then deserialize, return validity bool
template <typename P> bool roundtrip(P &src, P &dst) {
  std::vector<uint8_t> buf;
  (void)packeteer::serialize(src, buf);
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  return packeteer::deserialize(dst, ptr, end);
}

// ---------------------------------------------------------------------------
// 1. Single field roundtrip
// ---------------------------------------------------------------------------
bool test_single_field_roundtrip() {
  using Pkt = packeteer::Packet<packeteer::Field<uint32_t, "value">>;
  Pkt pkt;
  pkt.get<"value">() = 0xDEADBEEF;

  std::vector<uint8_t> buf;
  (void)packeteer::serialize(pkt, buf);
  CHECK(buf.size() == 4, "buffer should be 4 bytes");

  Pkt pkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool ok = packeteer::deserialize(pkt2, ptr, end);
  CHECK(ok, "deserialize should succeed");
  CHECK(pkt2.get<"value">() == 0xDEADBEEF, "value should roundtrip");
  return true;
}

// ---------------------------------------------------------------------------
// 2. Multiple fields of different types
// ---------------------------------------------------------------------------
bool test_multiple_fields_roundtrip() {
  using Pkt = packeteer::Packet<packeteer::Field<uint8_t, "a">,
                                packeteer::Field<uint16_t, "b">,
                                packeteer::Field<uint32_t, "c">>;
  Pkt pkt;
  pkt.get<"a">() = 0x42;
  pkt.get<"b">() = 0x1234;
  pkt.get<"c">() = 0xCAFEBABE;

  std::vector<uint8_t> buf;
  (void)packeteer::serialize(pkt, buf);
  CHECK(buf.size() == 7, "buffer should be 1+2+4 = 7 bytes");

  Pkt pkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool ok = packeteer::deserialize(pkt2, ptr, end);
  CHECK(ok, "deserialize should succeed");
  CHECK(pkt2.get<"a">() == 0x42, "a roundtrip");
  CHECK(pkt2.get<"b">() == 0x1234, "b roundtrip");
  CHECK(pkt2.get<"c">() == 0xCAFEBABE, "c roundtrip");
  return true;
}

// ---------------------------------------------------------------------------
// 3. Field with Count > 1 (array)
// ---------------------------------------------------------------------------
bool test_field_array_count() {
  using Pkt = packeteer::Packet<packeteer::Field<uint16_t, "arr", 4>>;
  Pkt pkt;
  auto &arr = pkt.get<"arr">();
  arr[0] = 100;
  arr[1] = 200;
  arr[2] = 300;
  arr[3] = 400;

  std::vector<uint8_t> buf;
  (void)packeteer::serialize(pkt, buf);
  CHECK(buf.size() == 8, "buffer should be 4*2 = 8 bytes");

  Pkt pkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool ok = packeteer::deserialize(pkt2, ptr, end);
  CHECK(ok, "deserialize should succeed");
  auto &arr2 = pkt2.get<"arr">();
  CHECK(arr2[0] == 100 && arr2[1] == 200 && arr2[2] == 300 && arr2[3] == 400,
        "array values should roundtrip");
  return true;
}

// ---------------------------------------------------------------------------
// 4. BigEndian byte order
// ---------------------------------------------------------------------------
bool test_big_endian() {
  using Pkt = packeteer::Packet<packeteer::BigEndian,
                                packeteer::Field<uint16_t, "val">>;
  Pkt pkt;
  pkt.get<"val">() = 0x0102;

  std::vector<uint8_t> buf;
  (void)packeteer::serialize(pkt, buf);
  CHECK(buf.size() == 2, "buffer should be 2 bytes");
  CHECK(buf[0] == 0x01 && buf[1] == 0x02, "big-endian: MSB first");

  Pkt pkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool ok = packeteer::deserialize(pkt2, ptr, end);
  CHECK(ok, "deserialize should succeed");
  CHECK(pkt2.get<"val">() == 0x0102, "value should roundtrip");
  return true;
}

// ---------------------------------------------------------------------------
// 5. LittleEndian byte order
// ---------------------------------------------------------------------------
bool test_little_endian() {
  using Pkt = packeteer::Packet<packeteer::LittleEndian,
                                packeteer::Field<uint16_t, "val">>;
  Pkt pkt;
  pkt.get<"val">() = 0x0102;

  std::vector<uint8_t> buf;
  (void)packeteer::serialize(pkt, buf);
  CHECK(buf.size() == 2, "buffer should be 2 bytes");
  CHECK(buf[0] == 0x02 && buf[1] == 0x01, "little-endian: LSB first");

  Pkt pkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool ok = packeteer::deserialize(pkt2, ptr, end);
  CHECK(ok, "deserialize should succeed");
  CHECK(pkt2.get<"val">() == 0x0102, "value should roundtrip");
  return true;
}

// ---------------------------------------------------------------------------
// 6. VarField roundtrip
// ---------------------------------------------------------------------------
bool test_varfield_roundtrip() {
  using Pkt = packeteer::Packet<packeteer::Length<uint16_t, "data">,
                                packeteer::VarField<uint8_t, "data">>;
  Pkt pkt;
  auto &v = pkt.get<"data">();
  v.push_back(0x10);
  v.push_back(0x20);
  v.push_back(0x30);

  std::vector<uint8_t> buf;
  (void)packeteer::serialize(pkt, buf);
  // 2 bytes length + 3 bytes data = 5
  CHECK(buf.size() == 5, "buffer should be 5 bytes");

  Pkt pkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool ok = packeteer::deserialize(pkt2, ptr, end);
  CHECK(ok, "deserialize should succeed");
  auto &v2 = pkt2.get<"data">();
  CHECK(v2.size() == 3, "should have 3 elements");
  CHECK(v2[0] == 0x10 && v2[1] == 0x20 && v2[2] == 0x30,
        "varfield values should roundtrip");
  return true;
}

// ---------------------------------------------------------------------------
// 7. StringField roundtrip
// ---------------------------------------------------------------------------
bool test_stringfield_roundtrip() {
  using Pkt = packeteer::Packet<packeteer::Length<uint8_t, "msg">,
                                packeteer::StringField<"msg">>;
  Pkt pkt;
  pkt.get<"msg">().set("hello");

  std::vector<uint8_t> buf;
  (void)packeteer::serialize(pkt, buf);
  // 1 byte length + 5 bytes "hello" = 6
  CHECK(buf.size() == 6, "buffer should be 6 bytes");

  Pkt pkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool ok = packeteer::deserialize(pkt2, ptr, end);
  CHECK(ok, "deserialize should succeed");
  CHECK(pkt2.get<"msg">().str() == "hello", "string should roundtrip");
  return true;
}

// ---------------------------------------------------------------------------
// 8. Sync pass
// ---------------------------------------------------------------------------
bool test_sync_pass() {
  using Pkt = packeteer::Packet<packeteer::Sync<uint8_t, 0xAA>,
                                packeteer::Field<uint8_t, "x">>;
  Pkt pkt;
  pkt.get<"x">() = 42;

  Pkt pkt2;
  bool ok = roundtrip(pkt, pkt2);
  CHECK(ok, "deserialize should succeed with correct sync");
  CHECK(pkt2.get<"x">() == 42, "field should roundtrip");
  return true;
}

// ---------------------------------------------------------------------------
// 9. Sync fail
// ---------------------------------------------------------------------------
bool test_sync_fail() {
  using Pkt = packeteer::Packet<packeteer::Sync<uint8_t, 0xAA>,
                                packeteer::Field<uint8_t, "x">>;
  Pkt pkt;
  pkt.get<"x">() = 42;

  std::vector<uint8_t> buf;
  (void)packeteer::serialize(pkt, buf);
  buf[0] = 0xBB; // corrupt sync byte

  Pkt pkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool ok = packeteer::deserialize(pkt2, ptr, end);
  CHECK(!ok, "deserialize should fail with wrong sync byte");
  return true;
}

// ---------------------------------------------------------------------------
// 10. CRC pass (DefaultCRC = CRC-32, truncated to uint8_t)
// ---------------------------------------------------------------------------
bool test_crc_pass() {
  using Pkt = packeteer::Packet<packeteer::Field<uint8_t, "a">,
                                packeteer::Field<uint8_t, "b">,
                                packeteer::CRC<uint8_t>>;
  Pkt pkt;
  pkt.get<"a">() = 0x10;
  pkt.get<"b">() = 0x20;

  std::vector<uint8_t> buf;
  (void)packeteer::serialize(pkt, buf);
  CHECK(buf.size() == 3, "2 data + 1 CRC = 3 bytes");

  // Verify CRC matches truncated CRC-32 of the data bytes
  uint8_t expected =
      static_cast<uint8_t>(packeteer::CRC32::compute(buf.data(), 2));
  CHECK(buf[2] == expected, "CRC should be truncated CRC-32 of data bytes");

  Pkt pkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool ok = packeteer::deserialize(pkt2, ptr, end);
  CHECK(ok, "deserialize should succeed with valid CRC");
  return true;
}

// ---------------------------------------------------------------------------
// 11. CRC fail
// ---------------------------------------------------------------------------
bool test_crc_fail() {
  using Pkt = packeteer::Packet<packeteer::Field<uint8_t, "a">,
                                packeteer::Field<uint8_t, "b">,
                                packeteer::CRC<uint8_t>>;
  Pkt pkt;
  pkt.get<"a">() = 0x10;
  pkt.get<"b">() = 0x20;

  std::vector<uint8_t> buf;
  (void)packeteer::serialize(pkt, buf);
  buf[0] = 0xFF; // corrupt first data byte

  Pkt pkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool ok = packeteer::deserialize(pkt2, ptr, end);
  CHECK(!ok, "deserialize should fail with corrupted data");
  return true;
}

// ---------------------------------------------------------------------------
// 12. ChkByte pass and fail
// ---------------------------------------------------------------------------
bool test_chkbyte_pass_and_fail() {
  using Pkt = packeteer::Packet<packeteer::Field<uint8_t, "a">,
                                packeteer::Field<uint8_t, "b">,
                                packeteer::ChkByte<uint8_t>>;
  Pkt pkt;
  pkt.get<"a">() = 0x10;
  pkt.get<"b">() = 0x20;

  std::vector<uint8_t> buf;
  (void)packeteer::serialize(pkt, buf);
  CHECK(buf.size() == 3, "2 data + 1 checksum = 3 bytes");
  CHECK(buf[2] == uint8_t(0x10 + 0x20), "checksum should be sum of data bytes");

  // Valid
  Pkt pkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool ok = packeteer::deserialize(pkt2, ptr, end);
  CHECK(ok, "deserialize should succeed with valid checksum");

  // Corrupt and retry
  buf[1] = 0xFF;
  Pkt pkt3;
  ptr = buf.data();
  ok = packeteer::deserialize(pkt3, ptr, end);
  CHECK(!ok, "deserialize should fail with corrupted data");
  return true;
}

// ---------------------------------------------------------------------------
// 13. Bitfield roundtrip
// ---------------------------------------------------------------------------
bool test_bitfield_roundtrip() {
  using Pkt = packeteer::Packet<packeteer::Bitfield<
      uint8_t, "bf", packeteer::Bits<"low", 3>, packeteer::Bits<"high", 5>>>;
  Pkt pkt;
  auto &bf = pkt.get<"bf">();
  bf.set<"low">(5);   // 101 in lower 3 bits
  bf.set<"high">(19); // 10011 in upper 5 bits

  CHECK(bf.get<"low">() == 5, "low bits should read back 5");
  CHECK(bf.get<"high">() == 19, "high bits should read back 19");

  std::vector<uint8_t> buf;
  (void)packeteer::serialize(pkt, buf);
  CHECK(buf.size() == 1, "bitfield should be 1 byte");
  // Expected: low=5(101) in bits[2:0], high=19(10011) in bits[7:3]
  CHECK(buf[0] == (5 | (19 << 3)), "packed byte value");

  Pkt pkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool ok = packeteer::deserialize(pkt2, ptr, end);
  CHECK(ok, "deserialize should succeed");
  auto &bf2 = pkt2.get<"bf">();
  CHECK(bf2.get<"low">() == 5, "low bits roundtrip");
  CHECK(bf2.get<"high">() == 19, "high bits roundtrip");
  return true;
}

// ---------------------------------------------------------------------------
// 14. Pad
// ---------------------------------------------------------------------------
bool test_pad() {
  using Pkt =
      packeteer::Packet<packeteer::Field<uint8_t, "before">, packeteer::Pad<3>,
                        packeteer::Field<uint8_t, "after">>;
  Pkt pkt;
  pkt.get<"before">() = 0xAA;
  pkt.get<"after">() = 0xBB;

  std::vector<uint8_t> buf;
  (void)packeteer::serialize(pkt, buf);
  CHECK(buf.size() == 5, "1 + 3 pad + 1 = 5 bytes");
  CHECK(buf[1] == 0 && buf[2] == 0 && buf[3] == 0, "padding should be zeros");

  Pkt pkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool ok = packeteer::deserialize(pkt2, ptr, end);
  CHECK(ok, "deserialize should succeed");
  CHECK(pkt2.get<"before">() == 0xAA, "before roundtrip");
  CHECK(pkt2.get<"after">() == 0xBB, "after roundtrip");
  return true;
}

// ---------------------------------------------------------------------------
// 15. SubPacket roundtrip
// ---------------------------------------------------------------------------
bool test_subpacket_roundtrip() {
  using Inner = packeteer::Packet<packeteer::Field<uint16_t, "x">,
                                  packeteer::Field<uint16_t, "y">>;
  using Outer = packeteer::Packet<packeteer::Field<uint8_t, "header">,
                                  packeteer::SubPacket<Inner>,
                                  packeteer::Field<uint8_t, "footer">>;

  Outer pkt;
  pkt.get<"header">() = 0x01;
  pkt.get<"footer">() = 0xFF;
  auto &inner = std::get<1>(pkt.entries).value;
  inner.get<"x">() = 1000;
  inner.get<"y">() = 2000;

  std::vector<uint8_t> buf;
  (void)packeteer::serialize(pkt, buf);
  CHECK(buf.size() == 6, "1 + 2 + 2 + 1 = 6 bytes");

  Outer pkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool ok = packeteer::deserialize(pkt2, ptr, end);
  CHECK(ok, "deserialize should succeed");
  CHECK(pkt2.get<"header">() == 0x01, "header roundtrip");
  CHECK(pkt2.get<"footer">() == 0xFF, "footer roundtrip");
  auto &inner2 = std::get<1>(pkt2.entries).value;
  CHECK(inner2.get<"x">() == 1000, "inner x roundtrip");
  CHECK(inner2.get<"y">() == 2000, "inner y roundtrip");
  return true;
}

// ---------------------------------------------------------------------------
// 16. packet_size (compile-time)
// ---------------------------------------------------------------------------
bool test_packet_size() {
  using namespace packeteer;

  static_assert(packet_size<Packet<Field<uint32_t, "a">>> == 4);
  static_assert(
      packet_size<Packet<Field<uint8_t, "a">, Field<uint16_t, "b">, Pad<3>>> ==
      6);
  static_assert(
      packet_size<
          Packet<Sync<uint8_t, 0xAA>, Field<uint16_t, "x">, CRC<uint8_t>>> ==
      4);
  static_assert(
      packet_size<Packet<Length<uint16_t, "d">, VarField<uint8_t, "d">>> == 2);
  static_assert(
      packet_size<
          Packet<Bitfield<uint16_t, "bits", Bits<"a", 8>, Bits<"b", 8>>>> == 2);

  return true; // if it compiles, the static_asserts passed
}

// ---------------------------------------------------------------------------
// 17. Named access for all field types
// ---------------------------------------------------------------------------
bool test_named_access() {
  using Pkt = packeteer::Packet<packeteer::Field<uint8_t, "scalar">,
                                packeteer::Field<uint16_t, "array", 2>,
                                packeteer::Length<uint8_t, "var">,
                                packeteer::VarField<uint8_t, "var">>;

  Pkt pkt;

  // Scalar field: get returns T&
  pkt.get<"scalar">() = 42;
  CHECK(pkt.get<"scalar">() == 42, "scalar access");

  // Array field: get returns T(&)[Count]
  auto &arr = pkt.get<"array">();
  arr[0] = 10;
  arr[1] = 20;
  CHECK(pkt.get<"array">()[0] == 10, "array[0] access");
  CHECK(pkt.get<"array">()[1] == 20, "array[1] access");

  // VarField: get returns vector&
  auto &vec = pkt.get<"var">();
  vec.push_back(99);
  CHECK(pkt.get<"var">().size() == 1, "varfield size");
  CHECK(pkt.get<"var">()[0] == 99, "varfield element access");

  return true;
}

// ---------------------------------------------------------------------------
// 18. Empty VarField roundtrip
// ---------------------------------------------------------------------------
bool test_empty_varfield() {
  using Pkt = packeteer::Packet<packeteer::Length<uint8_t, "data">,
                                packeteer::VarField<uint8_t, "data">>;
  Pkt pkt;
  // Leave varfield empty

  std::vector<uint8_t> buf;
  (void)packeteer::serialize(pkt, buf);
  CHECK(buf.size() == 1, "just the length byte");
  CHECK(buf[0] == 0, "length should be 0");

  Pkt pkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool ok = packeteer::deserialize(pkt2, ptr, end);
  CHECK(ok, "deserialize should succeed");
  CHECK(pkt2.get<"data">().empty(), "vector should be empty");
  return true;
}

// ---------------------------------------------------------------------------
// 19. Multiple VarFields
// ---------------------------------------------------------------------------
bool test_multiple_varfields() {
  using Pkt = packeteer::Packet<
      packeteer::Length<uint8_t, "a">, packeteer::Length<uint8_t, "b">,
      packeteer::VarField<uint8_t, "a">, packeteer::VarField<uint8_t, "b">>;
  Pkt pkt;
  pkt.get<"a">() = {1, 2, 3};
  pkt.get<"b">() = {4, 5};

  std::vector<uint8_t> buf;
  (void)packeteer::serialize(pkt, buf);
  // 2 length bytes + 3 + 2 data bytes = 7
  CHECK(buf.size() == 7, "buffer should be 7 bytes");

  Pkt pkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool ok = packeteer::deserialize(pkt2, ptr, end);
  CHECK(ok, "deserialize should succeed");
  auto &a = pkt2.get<"a">();
  auto &b = pkt2.get<"b">();
  CHECK(a.size() == 3, "a should have 3 elements");
  CHECK(b.size() == 2, "b should have 2 elements");
  CHECK(a[0] == 1 && a[1] == 2 && a[2] == 3, "a values roundtrip");
  CHECK(b[0] == 4 && b[1] == 5, "b values roundtrip");
  return true;
}

// ---------------------------------------------------------------------------
// 20. Complex protocol packet (many features combined)
// ---------------------------------------------------------------------------

bool test_complex_protocol() {
  using Pkt = packeteer::Packet<
      packeteer::BigEndian, packeteer::Sync<uint8_t, 0xAA>,
      packeteer::Bitfield<uint8_t, "bf", packeteer::Bits<"version", 3>,
                          packeteer::Bits<"flags", 5>>,
      packeteer::Field<uint16_t, "id">, packeteer::Pad<2>,
      packeteer::Length<uint16_t, "payload">, packeteer::StringField<"payload">,
      packeteer::CRC<uint32_t, packeteer::CRC32>>;

  Pkt pkt;
  auto &bf = pkt.get<"bf">();
  bf.set<"version">(4);
  bf.set<"flags">(0x1F);
  pkt.get<"id">() = 1337;
  pkt.get<"payload">().set("Hello, World!");

  std::vector<uint8_t> buf;
  (void)packeteer::serialize(pkt, buf);

  // Check BigEndian byte order on the id field (0x0539 = 1337)
  // sync(1) + bitfield(1) + id(2) + pad(2) + length(2) + "Hello, World!"(13) +
  // crc(4) = 25
  CHECK(buf.size() == 25, "complex packet should be 25 bytes");
  CHECK(buf[0] == 0xAA, "sync byte");
  // id is at offset 2 (after sync + bitfield), big-endian
  CHECK(buf[2] == 0x05 && buf[3] == 0x39, "id in big-endian");

  // Deserialize and verify
  Pkt pkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool ok = packeteer::deserialize(pkt2, ptr, end);
  CHECK(ok, "deserialize should succeed");
  auto &bf2 = pkt2.get<"bf">();
  CHECK(bf2.get<"version">() == 4, "version roundtrip");
  CHECK(bf2.get<"flags">() == 0x1F, "flags roundtrip");
  CHECK(pkt2.get<"id">() == 1337, "id roundtrip");
  CHECK(pkt2.get<"payload">().str() == "Hello, World!", "payload roundtrip");

  // Corrupt a payload byte and verify CRC fails
  buf[10] ^= 0xFF;
  Pkt pkt3;
  ptr = buf.data();
  ok = packeteer::deserialize(pkt3, ptr, end);
  CHECK(!ok, "deserialize should fail with corrupted payload");
  return true;
}

// ---------------------------------------------------------------------------
// 21. Truncated buffer (bounds checking)
// ---------------------------------------------------------------------------
bool test_truncated_buffer() {
  using Pkt = packeteer::Packet<packeteer::Field<uint8_t, "a">,
                                packeteer::Field<uint32_t, "b">,
                                packeteer::Field<uint16_t, "c">>;
  Pkt pkt;
  pkt.get<"a">() = 0x42;
  pkt.get<"b">() = 0xDEADBEEF;
  pkt.get<"c">() = 0x1234;

  std::vector<uint8_t> buf;
  (void)packeteer::serialize(pkt, buf);
  CHECK(buf.size() == 7, "full buffer should be 7 bytes");

  // Truncate to 3 bytes -- enough for "a" but not "b"
  Pkt pkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + 3;
  bool ok = packeteer::deserialize(pkt2, ptr, end);
  CHECK(!ok, "deserialize should fail on truncated buffer");

  // Truncate to 0 bytes
  Pkt pkt3;
  ptr = buf.data();
  end = buf.data();
  ok = packeteer::deserialize(pkt3, ptr, end);
  CHECK(!ok, "deserialize should fail on empty buffer");

  return true;
}

// ---------------------------------------------------------------------------
// 22. Corrupted length overflow (bounds checking for VarField)
// ---------------------------------------------------------------------------
bool test_corrupted_length_overflow() {
  using Pkt = packeteer::Packet<packeteer::Length<uint16_t, "data">,
                                packeteer::VarField<uint8_t, "data">>;
  Pkt pkt;
  pkt.get<"data">() = {1, 2, 3};

  std::vector<uint8_t> buf;
  (void)packeteer::serialize(pkt, buf);
  CHECK(buf.size() == 5, "2 length + 3 data = 5 bytes");

  // Corrupt length to 0xFFFF (65535 bytes) -- way beyond buffer
  buf[0] = 0xFF;
  buf[1] = 0xFF;

  Pkt pkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool ok = packeteer::deserialize(pkt2, ptr, end);
  CHECK(!ok, "deserialize should fail when length exceeds buffer");
  return true;
}

// ---------------------------------------------------------------------------
// 23. Bitfield full width (single field spanning entire type)
// ---------------------------------------------------------------------------
bool test_bitfield_full_width() {
  using Pkt = packeteer::Packet<
      packeteer::Bitfield<uint8_t, "bf", packeteer::Bits<"all", 8>>>;
  Pkt pkt;
  auto &bf = pkt.get<"bf">();

  // Set to max value
  bf.set<"all">(0xFF);
  CHECK(bf.get<"all">() == 0xFF, "full-width field should hold 0xFF");

  // Set to 0
  bf.set<"all">(0);
  CHECK(bf.get<"all">() == 0, "full-width field should hold 0");

  // Set to arbitrary value and roundtrip
  bf.set<"all">(0xA5);

  std::vector<uint8_t> buf;
  (void)packeteer::serialize(pkt, buf);
  CHECK(buf.size() == 1, "bitfield should be 1 byte");
  CHECK(buf[0] == 0xA5, "raw byte should be 0xA5");

  Pkt pkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool ok = packeteer::deserialize(pkt2, ptr, end);
  CHECK(ok, "deserialize should succeed");
  CHECK(pkt2.get<"bf">().get<"all">() == 0xA5,
        "full-width bitfield should roundtrip");
  return true;
}

// ---------------------------------------------------------------------------
// 24. Float/double field roundtrip with endian swap
// ---------------------------------------------------------------------------
bool test_float_roundtrip() {
  // Float with big-endian (forces byte swap on little-endian hosts)
  using FloatPkt =
      packeteer::Packet<packeteer::BigEndian, packeteer::Field<float, "f">>;
  FloatPkt fpkt;
  fpkt.get<"f">() = 3.14159f;

  std::vector<uint8_t> buf;
  (void)packeteer::serialize(fpkt, buf);
  CHECK(buf.size() == 4, "float should be 4 bytes");

  FloatPkt fpkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool ok = packeteer::deserialize(fpkt2, ptr, end);
  CHECK(ok, "float deserialize should succeed");
  // Compare with small epsilon for floating point
  float diff = fpkt2.get<"f">() - 3.14159f;
  CHECK(diff < 1e-6f && diff > -1e-6f, "float value should roundtrip");

  // Double with big-endian
  using DoublePkt =
      packeteer::Packet<packeteer::BigEndian, packeteer::Field<double, "d">>;
  DoublePkt dpkt;
  dpkt.get<"d">() = 2.718281828459045;

  std::vector<uint8_t> buf2;
  (void)packeteer::serialize(dpkt, buf2);
  CHECK(buf2.size() == 8, "double should be 8 bytes");

  DoublePkt dpkt2;
  ptr = buf2.data();
  end = buf2.data() + buf2.size();
  ok = packeteer::deserialize(dpkt2, ptr, end);
  CHECK(ok, "double deserialize should succeed");
  double ddiff = dpkt2.get<"d">() - 2.718281828459045;
  CHECK(ddiff < 1e-12 && ddiff > -1e-12, "double value should roundtrip");

  // Verify the wire bytes are actually big-endian (not native)
  // On a little-endian host, the bytes should be reversed
  if (packeteer::host_endian() == packeteer::Endian::Little) {
    float native_f = 3.14159f;
    uint8_t native_bytes[4];
    std::memcpy(native_bytes, &native_f, 4);
    // Big-endian wire should be reversed relative to native LE
    CHECK(buf[0] == native_bytes[3] && buf[1] == native_bytes[2] &&
              buf[2] == native_bytes[1] && buf[3] == native_bytes[0],
          "float wire bytes should be big-endian");
  }

  return true;
}

// ---------------------------------------------------------------------------
// 25. Named SubPacket access
// ---------------------------------------------------------------------------
bool test_named_subpacket() {
  using Inner = packeteer::Packet<packeteer::Field<uint16_t, "x">,
                                  packeteer::Field<uint16_t, "y">>;
  using Outer = packeteer::Packet<packeteer::Field<uint8_t, "header">,
                                  packeteer::SubPacket<Inner, "body">,
                                  packeteer::Field<uint8_t, "footer">>;

  Outer pkt;
  pkt.get<"header">() = 0x01;
  pkt.get<"footer">() = 0xFF;
  // Access inner packet via named get<>
  pkt.get<"body">().get<"x">() = 1000;
  pkt.get<"body">().get<"y">() = 2000;

  std::vector<uint8_t> buf;
  (void)packeteer::serialize(pkt, buf);
  CHECK(buf.size() == 6, "1 + 2 + 2 + 1 = 6 bytes");

  Outer pkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool ok = packeteer::deserialize(pkt2, ptr, end);
  CHECK(ok, "deserialize should succeed");
  CHECK(pkt2.get<"header">() == 0x01, "header roundtrip");
  CHECK(pkt2.get<"footer">() == 0xFF, "footer roundtrip");
  CHECK(pkt2.get<"body">().get<"x">() == 1000, "inner x via named access");
  CHECK(pkt2.get<"body">().get<"y">() == 2000, "inner y via named access");
  return true;
}

// ---------------------------------------------------------------------------
// 26. VarField length divisibility check
// ---------------------------------------------------------------------------
bool test_varfield_length_divisibility() {
  using Pkt = packeteer::Packet<packeteer::Length<uint16_t, "data">,
                                packeteer::VarField<uint32_t, "data">>;
  Pkt pkt;
  pkt.get<"data">() = {0x12345678, 0xDEADBEEF};

  std::vector<uint8_t> buf;
  (void)packeteer::serialize(pkt, buf);
  // 2 bytes length + 8 bytes data = 10
  CHECK(buf.size() == 10, "buffer should be 10 bytes");

  // Corrupt length to 7 (not divisible by sizeof(uint32_t) = 4)
  buf[0] = 0;
  buf[1] = 7;

  Pkt pkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool ok = packeteer::deserialize(pkt2, ptr, end);
  CHECK(!ok,
        "deserialize should fail when length not divisible by element size");
  return true;
}

// ---------------------------------------------------------------------------
// 27. Const packet serialization
// ---------------------------------------------------------------------------
bool test_const_serialize() {
  using Pkt = packeteer::Packet<packeteer::Field<uint8_t, "a">,
                                packeteer::Field<uint16_t, "b">,
                                packeteer::CRC<uint8_t>>;
  Pkt pkt;
  pkt.get<"a">() = 0x42;
  pkt.get<"b">() = 0x1234;

  // Serialize via const reference
  const Pkt &cpkt = pkt;
  std::vector<uint8_t> buf;
  (void)packeteer::serialize(cpkt, buf);
  CHECK(buf.size() == 4, "1 + 2 + 1 CRC = 4 bytes");

  Pkt pkt2;
  const uint8_t *ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool ok = packeteer::deserialize(pkt2, ptr, end);
  CHECK(ok, "deserialize should succeed");
  CHECK(pkt2.get<"a">() == 0x42, "a roundtrip");
  CHECK(pkt2.get<"b">() == 0x1234, "b roundtrip");
  return true;
}

// ---------------------------------------------------------------------------
// 28. Dump to FILE* (non-stdout)
// ---------------------------------------------------------------------------
bool test_dump_to_file() {
  using Pkt = packeteer::Packet<packeteer::Field<uint8_t, "x">,
                                packeteer::Field<uint16_t, "y">>;
  Pkt pkt;
  pkt.get<"x">() = 0x42;
  pkt.get<"y">() = 1000;

  // Dump to /dev/null to verify it doesn't crash
  FILE *f = std::fopen("/dev/null", "w");
  CHECK(f != nullptr, "should open /dev/null");
  packeteer::dump(pkt, f);
  std::fclose(f);

  // Also verify default dump (stdout) still works by dumping to /dev/null
  FILE *f2 = std::fopen("/dev/null", "w");
  CHECK(f2 != nullptr, "should open /dev/null again");
  packeteer::dump(pkt, f2);
  std::fclose(f2);

  return true;
}

// ---------------------------------------------------------------------------
// 29. Serialize returns false on length overflow
// ---------------------------------------------------------------------------
bool test_serialize_length_overflow() {
  // Use a uint8_t Length (max 255 bytes) but put 256+ bytes in the VarField
  using Pkt = packeteer::Packet<packeteer::Length<uint8_t, "data">,
                                packeteer::VarField<uint8_t, "data">>;
  Pkt pkt;
  pkt.get<"data">().resize(300, 0x42); // 300 > 255

  std::vector<uint8_t> buf;
  bool ok = packeteer::serialize(pkt, buf);
  CHECK(!ok,
        "serialize should return false when VarField exceeds Length capacity");
  CHECK(buf.empty(),
        "buffer should be empty after failed serialize (rollback)");
  return true;
}

// ---------------------------------------------------------------------------
// 30. PacketError reports specific failure reasons
// ---------------------------------------------------------------------------
bool test_packet_error_reporting() {
  // Sync mismatch should report SyncMismatch
  {
    using Pkt = packeteer::Packet<packeteer::Sync<uint8_t, 0xAA>,
                                  packeteer::Field<uint8_t, "x">>;
    Pkt pkt;
    pkt.get<"x">() = 42;
    std::vector<uint8_t> buf;
    (void)packeteer::serialize(pkt, buf);
    buf[0] = 0xBB; // corrupt sync

    Pkt pkt2;
    const uint8_t *ptr = buf.data();
    const uint8_t *end = buf.data() + buf.size();
    packeteer::PacketError err;
    (void)packeteer::deserialize(pkt2, ptr, end, &err);
    CHECK(err == packeteer::PacketError::SyncMismatch,
          "should report SyncMismatch");
  }

  // CRC mismatch should report CrcMismatch
  {
    using Pkt = packeteer::Packet<
        packeteer::Field<uint8_t, "a">,
        packeteer::CRC<uint8_t, packeteer::DefaultCRC<uint8_t>>>;
    Pkt pkt;
    pkt.get<"a">() = 1;
    std::vector<uint8_t> buf;
    (void)packeteer::serialize(pkt, buf);
    buf[0] = 99; // corrupt data, CRC won't match

    Pkt pkt2;
    const uint8_t *ptr = buf.data();
    const uint8_t *end = buf.data() + buf.size();
    packeteer::PacketError err;
    (void)packeteer::deserialize(pkt2, ptr, end, &err);
    CHECK(err == packeteer::PacketError::CrcMismatch,
          "should report CrcMismatch");
  }

  // Truncated buffer should report BufferOverflow
  {
    using Pkt = packeteer::Packet<packeteer::Field<uint32_t, "x">>;
    Pkt pkt2;
    uint8_t short_buf[] = {0x01, 0x02};
    const uint8_t *ptr = short_buf;
    const uint8_t *end = short_buf + sizeof(short_buf);
    packeteer::PacketError err;
    (void)packeteer::deserialize(pkt2, ptr, end, &err);
    CHECK(err == packeteer::PacketError::BufferOverflow,
          "should report BufferOverflow");
  }

  // Serialize length overflow should report LengthOverflow
  {
    using Pkt = packeteer::Packet<packeteer::Length<uint8_t, "data">,
                                  packeteer::VarField<uint8_t, "data">>;
    Pkt pkt;
    pkt.get<"data">().resize(300, 0x42);
    std::vector<uint8_t> buf;
    packeteer::PacketError err;
    (void)packeteer::serialize(pkt, buf, &err);
    CHECK(err == packeteer::PacketError::LengthOverflow,
          "should report LengthOverflow");
  }

  return true;
}

// ---------------------------------------------------------------------------
// 31. Bitfield::set returns false on overflow
// ---------------------------------------------------------------------------
bool test_bitfield_set_overflow_returns_false() {
  using BF = packeteer::Bitfield<uint8_t, "bf", packeteer::Bits<"lo", 3>,
                                 packeteer::Bits<"hi", 5>>;
  BF bf;
  CHECK(bf.set<"lo">(7), "max value should succeed"); // max for 3 bits
  CHECK(bf.get<"lo">() == 7, "max value should read back");

  CHECK(!bf.set<"lo">(8),
        "set with value exceeding bit width should return false");
  CHECK(bf.get<"lo">() == 7, "value should be unchanged after failed set");
  return true;
}

// ---------------------------------------------------------------------------
// Test runner
// ---------------------------------------------------------------------------
int main() {
  struct Test {
    const char *name;
    bool (*fn)();
  };

  Test tests[] = {
      {"test_single_field_roundtrip", test_single_field_roundtrip},
      {"test_multiple_fields_roundtrip", test_multiple_fields_roundtrip},
      {"test_field_array_count", test_field_array_count},
      {"test_big_endian", test_big_endian},
      {"test_little_endian", test_little_endian},
      {"test_varfield_roundtrip", test_varfield_roundtrip},
      {"test_stringfield_roundtrip", test_stringfield_roundtrip},
      {"test_sync_pass", test_sync_pass},
      {"test_sync_fail", test_sync_fail},
      {"test_crc_pass", test_crc_pass},
      {"test_crc_fail", test_crc_fail},
      {"test_chkbyte_pass_and_fail", test_chkbyte_pass_and_fail},
      {"test_bitfield_roundtrip", test_bitfield_roundtrip},
      {"test_pad", test_pad},
      {"test_subpacket_roundtrip", test_subpacket_roundtrip},
      {"test_packet_size", test_packet_size},
      {"test_named_access", test_named_access},
      {"test_empty_varfield", test_empty_varfield},
      {"test_multiple_varfields", test_multiple_varfields},
      {"test_complex_protocol", test_complex_protocol},
      {"test_truncated_buffer", test_truncated_buffer},
      {"test_corrupted_length_overflow", test_corrupted_length_overflow},
      {"test_bitfield_full_width", test_bitfield_full_width},
      {"test_float_roundtrip", test_float_roundtrip},
      {"test_named_subpacket", test_named_subpacket},
      {"test_varfield_length_divisibility", test_varfield_length_divisibility},
      {"test_const_serialize", test_const_serialize},
      {"test_dump_to_file", test_dump_to_file},
      {"test_serialize_length_overflow", test_serialize_length_overflow},
      {"test_packet_error_reporting", test_packet_error_reporting},
      {"test_bitfield_set_overflow_returns_false",
       test_bitfield_set_overflow_returns_false},
  };

  int pass = 0, fail = 0;
  for (auto &t : tests) {
    std::printf("[RUN ] %s\n", t.name);
    if (t.fn()) {
      std::printf("[PASS] %s\n", t.name);
      ++pass;
    } else {
      std::printf("[FAIL] %s\n", t.name);
      ++fail;
    }
  }

  std::printf("\n%d passed, %d failed, %d total\n", pass, fail, pass + fail);
  return fail > 0 ? 1 : 0;
}
