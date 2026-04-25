/// @file packeteer.hpp
/// @brief Packeteer -- Type-safe binary packet serialization for C++20.
///
/// Packeteer is a header-only library for defining, serializing, and
/// deserializing structured binary packets. Packet layouts are expressed as
/// template type lists and validated entirely at compile time, catching
/// mistakes like missing length fields, duplicate names, or misordered
/// entries before any code runs.
///
/// @section design Design
///
/// Packets are designed for layered composition. A typical wire protocol has
/// an outer framing layer (sync byte, header, CRC) wrapping an inner payload
/// that is itself a structured packet. Packeteer models this with SubPacket:
/// each layer is an independent Packet with its own endianness and checksums.
///
///   Outer frame:  [Sync] [Header fields] [CRC] [Payload] [CRC]
///   Payload:      [SubPacket<InnerPacket>]  -- any arbitrary Packet type
///
/// This means the library does not need built-in support for optional fields,
/// discriminators, or versioning -- those concerns live at the layer boundary,
/// and each layer's payload can be a different Packet type.
///
/// @section field_types Field Types
///
///   Field<T, Name, Count>          Fixed-size scalar or array
///   VarField<T, Name>              Variable-length std::vector<T> (needs Length)
///   StringField<Name>              Variable-length std::string (needs Length)
///   Length<T, Target>              Byte-count prefix for a VarField/StringField
///   Bitfield<T, Name, Bits...>     Named bit ranges packed into an integer
///   Sync<T, Value>                 Frame sync marker (constant on the wire)
///   CRC<T, Func>                   CRC checksum over preceding bytes
///   ChkByte<T>                     Sum-of-bytes checksum over preceding bytes
///   SubPacket<PacketDef, Name>     Nested packet (independent endianness/CRC)
///   Pad<N>                         N zero bytes of padding
///   BigEndian / LittleEndian       Endianness tag (at most one per Packet)
///
/// @section validation Compile-Time Validation
///
/// The following rules are enforced at compile time via static_assert:
///   - At most one endianness tag per Packet
///   - At least one non-tag field entry
///   - No duplicate field names
///   - Every VarField/StringField has a corresponding Length entry
///   - Every Length targets an existing VarField/StringField
///   - Length entries appear before their target fields
///   - Bitfield bit widths exactly fill the storage type
///
/// @section example Example
///
/// @code
///   #include <packeteer.hpp>
///   using namespace packeteer;
///
///   // Define a simple protocol packet
///   using MyPacket = Packet<
///     BigEndian,                          // wire byte order
///     Sync<uint8_t, 0xAA>,               // frame sync byte
///     Bitfield<uint8_t, "flags",
///       Bits<"version", 3>,              // bits [2:0]
///       Bits<"priority", 5>>,            // bits [7:3]
///     Field<uint16_t, "id">,             // 16-bit identifier
///     Length<uint16_t, "payload">,        // byte count of payload
///     VarField<uint8_t, "payload">,       // variable-length data
///     CRC<uint32_t>                       // CRC-32 over all preceding bytes
///   >;
///
///   // Serialize
///   MyPacket pkt;
///   pkt.get<"flags">().set<"version">(2);
///   pkt.get<"flags">().set<"priority">(7);
///   pkt.get<"id">() = 0x1234;
///   pkt.get<"payload">() = {0xDE, 0xAD, 0xBE, 0xEF};
///
///   std::vector<uint8_t> buf;
///   PacketError err;
///   serialize(pkt, buf, &err);          // returns true on success
///
///   // Deserialize
///   MyPacket rx;
///   const uint8_t *ptr = buf.data();
///   deserialize(rx, ptr, ptr + buf.size(), &err);
///
///   // Access fields
///   uint16_t id = rx.get<"id">();
///   auto ver    = rx.get<"flags">().get<"version">();
///
///   // Pretty-print
///   dump(rx);                            // prints to stdout
/// @endcode
///
/// @section requirements Requirements
///
/// Requires C++20 (for concepts, consteval, non-type template parameters
/// with class types, and std::endian).

#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#if defined(_MSC_VER)
#include <stdlib.h> // _byteswap_ushort, _byteswap_ulong, _byteswap_uint64
#endif
#include <limits>
#include <string>
#include <tuple>
#include <type_traits>
#include <vector>

namespace packeteer {

/// Diagnostic error codes returned by serialize and deserialize operations.
///
/// Use to_string(PacketError) for a human-readable representation.
enum class PacketError {
  None,             // Success
  BufferOverflow,   // Input buffer too short for expected data
  SyncMismatch,     // Sync field value did not match expected constant
  CrcMismatch,      // CRC checksum validation failed
  ChecksumMismatch, // ChkByte checksum validation failed
  LengthOverflow,   // VarField/StringField byte count exceeds Length field capacity
  InvalidAlignment, // VarField byte count not divisible by element size
};

/// Convert a PacketError to a null-terminated string for logging/diagnostics.
inline const char *to_string(PacketError e) {
  switch (e) {
  case PacketError::None:             return "None";
  case PacketError::BufferOverflow:   return "BufferOverflow";
  case PacketError::SyncMismatch:     return "SyncMismatch";
  case PacketError::CrcMismatch:      return "CrcMismatch";
  case PacketError::ChecksumMismatch: return "ChecksumMismatch";
  case PacketError::LengthOverflow:   return "LengthOverflow";
  case PacketError::InvalidAlignment: return "InvalidAlignment";
  }
  return "Unknown";
}

/// Compile-time string literal used for naming fields, bitfield ranges, and
/// SubPackets. Enables pkt.get<"fieldname">() syntax via C++20 NTTP.
template <std::size_t N> struct StringLiteral {
  char value[N];
  consteval StringLiteral(const char (&str)[N]) {
    for (std::size_t i = 0; i < N; ++i)
      value[i] = str[i];
  }
  template <std::size_t M>
  consteval bool operator==(const StringLiteral<M> &other) const {
    if (N != M)
      return false;
    for (std::size_t i = 0; i < N; ++i)
      if (value[i] != other.value[i])
        return false;
    return true;
  }
};

// --- Byte order ---

/// Wire byte order. Native means no conversion is performed.
enum class Endian { Native, Big, Little };

/// Tag type: include in a Packet's entry list to specify big-endian wire order.
/// At most one endianness tag is allowed per Packet.
struct BigEndian {};

/// Tag type: include in a Packet's entry list to specify little-endian wire order.
/// At most one endianness tag is allowed per Packet.
struct LittleEndian {};

// Detect endianness tag in a type list
template <typename... Entries> struct DetectEndian {
  static constexpr Endian value = Endian::Native;
};

template <typename First, typename... Rest>
struct DetectEndian<First, Rest...> {
  static constexpr Endian value = DetectEndian<Rest...>::value;
};

template <typename... Rest> struct DetectEndian<BigEndian, Rest...> {
  static constexpr Endian value = Endian::Big;
};

template <typename... Rest> struct DetectEndian<LittleEndian, Rest...> {
  static constexpr Endian value = Endian::Little;
};

// Count endianness tags to detect conflicting specifications
template <typename... Ts> struct CountEndianTags;
template <> struct CountEndianTags<> {
  static constexpr int value = 0;
};
template <typename T, typename... Rest> struct CountEndianTags<T, Rest...> {
  static constexpr int value = CountEndianTags<Rest...>::value;
};
template <typename... Rest> struct CountEndianTags<BigEndian, Rest...> {
  static constexpr int value = 1 + CountEndianTags<Rest...>::value;
};
template <typename... Rest> struct CountEndianTags<LittleEndian, Rest...> {
  static constexpr int value = 1 + CountEndianTags<Rest...>::value;
};

// Host endianness detection via C++20 std::endian
constexpr Endian host_endian() {
  static_assert(std::endian::native == std::endian::little ||
                    std::endian::native == std::endian::big,
                "Mixed-endian architectures are not supported");
  if constexpr (std::endian::native == std::endian::little)
    return Endian::Little;
  else
    return Endian::Big;
}

// Byte swap (integral types only; floats handled by to_endian_safe)
template <typename T> T byte_swap(T val) {
  static_assert(std::is_integral_v<T>, "byte_swap: requires integral type");
  static_assert(sizeof(T) == 1 || sizeof(T) == 2 || sizeof(T) == 4 ||
                    sizeof(T) == 8,
                "byte_swap: unsupported type size");
  using U = std::make_unsigned_t<T>;
  if constexpr (sizeof(T) == 1)
    return val;
#if defined(_MSC_VER)
  else if constexpr (sizeof(T) == 2)
    return static_cast<T>(_byteswap_ushort(static_cast<U>(val)));
  else if constexpr (sizeof(T) == 4)
    return static_cast<T>(_byteswap_ulong(static_cast<U>(val)));
  else
    return static_cast<T>(_byteswap_uint64(static_cast<U>(val)));
#else
  else if constexpr (sizeof(T) == 2)
    return static_cast<T>(__builtin_bswap16(static_cast<U>(val)));
  else if constexpr (sizeof(T) == 4)
    return static_cast<T>(__builtin_bswap32(static_cast<U>(val)));
  else
    return static_cast<T>(__builtin_bswap64(static_cast<U>(val)));
#endif
}

// Swap if needed: converts between host and target endianness
template <Endian Target, typename T> T to_endian(T val) {
  if constexpr (Target == Endian::Native || Target == host_endian())
    return val;
  else
    return byte_swap(val);
}

/// Float-safe endian conversion. Integral types use byte_swap directly;
/// floating-point types are round-tripped through a same-sized unsigned
/// integer via memcpy to avoid undefined behavior from reinterpret_cast.
template <Endian Target, typename T> T to_endian_safe(T val) {
  if constexpr (Target == Endian::Native || Target == host_endian())
    return val;
  else if constexpr (std::is_floating_point_v<T>) {
    static_assert(sizeof(T) == 4 || sizeof(T) == 8,
                  "to_endian_safe: unsupported floating point size");
    // Swap via same-sized unsigned integer
    using uint_t = std::conditional_t<sizeof(T) == 4, uint32_t, uint64_t>;
    uint_t bits;
    std::memcpy(&bits, &val, sizeof(T));
    bits = byte_swap(bits);
    T result;
    std::memcpy(&result, &bits, sizeof(T));
    return result;
  } else {
    return byte_swap(val);
  }
}

/// CRC-32 (ISO 3309 / IEEE 802.3) lookup table, generated at compile time.
struct CRC32Table {
  uint32_t data[256];
  constexpr CRC32Table() : data{} {
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int j = 0; j < 8; ++j)
        c = (c & 1) ? (c >> 1) ^ 0xEDB88320u : (c >> 1);
      data[i] = c;
    }
  }
};

inline constexpr CRC32Table crc32_table{};

/// Default CRC-32 functor. Computes ISO 3309 CRC-32 over a byte range.
struct CRC32 {
  static uint32_t compute(const uint8_t *data, std::size_t len) {
    uint32_t crc = 0xFFFFFFFF;
    for (std::size_t i = 0; i < len; ++i)
      crc = (crc >> 8) ^ crc32_table.data[(crc ^ data[i]) & 0xFF];
    return crc ^ 0xFFFFFFFF;
  }
};

/// Adapter that truncates CRC-32 to a smaller type T (e.g. uint16_t, uint8_t).
/// Used as the default CRC functor when CRC is instantiated with a type
/// smaller than uint32_t.
template <typename T> struct DefaultCRC {
  static T compute(const uint8_t *data, std::size_t len) {
    return static_cast<T>(CRC32::compute(data, len));
  }
};

// --- Field type definitions ---

/// Fixed-size scalar or array field.
///
/// @tparam T      Element type (integral or floating-point).
/// @tparam Name   Compile-time string name for pkt.get<"name">() access.
/// @tparam Count  Number of elements (default 1). When Count == 1, get()
///                returns a scalar reference; otherwise a C-array reference.
///
/// Example:
///   Field<uint16_t, "id">           // single uint16_t named "id"
///   Field<uint8_t, "mac", 6>        // 6-byte array named "mac"
template <typename T, StringLiteral Name, uint64_t Count = 1> struct Field {
  static_assert(Count > 0, "Field count must be at least 1");
  T value[Count];
};

/// Synchronization marker with a compile-time constant value.
///
/// During serialization the constant is written to the buffer. During
/// deserialization the corresponding bytes are read and compared; a mismatch
/// produces PacketError::SyncMismatch, allowing receivers to detect frame
/// boundaries.
///
/// @tparam T      Storage type (e.g. uint8_t, uint16_t).
/// @tparam Value  Expected constant value.
///
/// Example:
///   Sync<uint8_t, 0xAA>            // single-byte sync marker
template <typename T, T Value> struct Sync {
  static constexpr T value = Value;
};

/// CRC checksum field computed over all preceding bytes in the packet
/// (from the packet start offset to the CRC field's position).
///
/// The CRC is computed during serialization and written to the buffer;
/// during deserialization it is recomputed and compared against the stored
/// value. A mismatch produces PacketError::CrcMismatch.
///
/// The value member is mutable so that serialization of a const Packet can
/// record the computed checksum.
///
/// @tparam T     Storage type (e.g. uint32_t for full CRC-32, uint16_t for
///               truncated CRC).
/// @tparam Func  CRC functor with a static compute(const uint8_t*, size_t)
///               method. Defaults to DefaultCRC<T> which delegates to CRC-32
///               and truncates to T.
///
/// Example:
///   CRC<uint32_t>                   // full CRC-32
///   CRC<uint16_t>                   // CRC-32 truncated to 16 bits
///   CRC<uint32_t, MyCRCImpl>        // custom CRC functor
template <typename T, typename Func = DefaultCRC<T>> struct CRC {
  mutable T value = 0;
};

/// Simple byte-accumulation checksum (modular sum of all bytes).
///
/// Computes a running sum over all bytes from the packet start offset to the
/// ChkByte field's position using wrapping arithmetic on T. Common in
/// protocols that specify an 8-bit "sum of all bytes" checksum.
///
/// @tparam T  Storage type (typically uint8_t).
///
/// Example:
///   ChkByte<uint8_t>               // 8-bit sum-of-bytes checksum
template <typename T> struct ChkByte {
  mutable T value = 0;
};

/// Variable-length field backed by std::vector<T>.
///
/// Must have a corresponding Length<LenT, "name"> entry preceding it in the
/// packet definition. The Length entry stores the byte count on the wire and
/// is automatically managed during serialization/deserialization.
///
/// @tparam T     Element type.
/// @tparam Name  Compile-time string name. Must match the Target of a Length entry.
///
/// Example:
///   Length<uint16_t, "payload">,
///   VarField<uint8_t, "payload">
template <typename T, StringLiteral Name_> struct VarField {
  using value_type = T;
  static constexpr auto Name = Name_;
  std::vector<T> value;
};

/// Length prefix for a VarField or StringField.
///
/// Stores the byte count of the target variable-length field on the wire.
/// During serialization the library automatically computes and patches the
/// correct byte count. During deserialization the value is read first and
/// used to size the target field.
///
/// Must appear before its target in the packet entry list (compile-time enforced).
///
/// @tparam T       Unsigned integer type for the length value on the wire
///                 (e.g. uint8_t, uint16_t). Determines the maximum payload size.
/// @tparam Target  Compile-time string name of the VarField/StringField this
///                 length applies to.
///
/// Example:
///   Length<uint16_t, "data">,
///   VarField<uint8_t, "data">
template <typename T, StringLiteral Target_> struct Length {
  static constexpr auto Target = Target_;
  static constexpr bool is_length = true;
  T value = 0;
};

/// Nested sub-packet. Allows layered protocol composition where each layer
/// is itself a Packet with its own endianness, CRC, sync, etc.
///
/// The inner packet is serialized/deserialized recursively and uses its own
/// endianness tag (independent of the outer packet).
///
/// @tparam PacketDef  A Packet<...> type defining the inner packet structure.
/// @tparam Name       Optional compile-time string name for named access via
///                    pkt.get<"name">(). Defaults to "" (unnamed).
///
/// Example:
///   using Header = Packet<BigEndian, Field<uint8_t, "version">>;
///   using Frame  = Packet<Sync<uint8_t, 0xAA>, SubPacket<Header, "hdr">,
///                         CRC<uint32_t>>;
///   // Access: frame.get<"hdr">().get<"version">()
template <typename PacketDef, StringLiteral Name_ = ""> struct SubPacket {
  static constexpr auto Name = Name_;
  PacketDef value;
};

/// Padding: N zero bytes written during serialization, skipped during
/// deserialization. Useful for alignment or reserved fields.
///
/// @tparam N  Number of padding bytes.
///
/// Example:
///   Pad<4>                          // 4 bytes of zero padding
template <uint64_t N> struct Pad {};

// --- Bitfield support ---

/// Defines a single named bit range within a Bitfield.
///
/// @tparam Name   Compile-time string name for access via bf.get<"name">().
/// @tparam Width  Number of bits this range occupies.
///
/// Example:
///   Bits<"version", 3>             // 3-bit field named "version"
template <StringLiteral Name_, uint8_t Width_> struct Bits {
  static constexpr auto Name = Name_;
  static constexpr uint8_t width = Width_;
};

// Compute total bits in a Bits... pack
template <typename... B> struct TotalBits;
template <> struct TotalBits<> {
  static constexpr uint8_t value = 0;
};
template <StringLiteral N, uint8_t W, typename... Rest>
struct TotalBits<Bits<N, W>, Rest...> {
  static constexpr uint8_t value = W + TotalBits<Rest...>::value;
};

// Compute bit offset of a named field in a Bits... pack.
// Bits are stored LSB-first: the first Bits entry occupies the lowest bits
// (offset 0), and subsequent entries are packed upward. For example:
//   Bits<"low", 3>, Bits<"high", 5>
//     → "low" at offset 0 (bits [2:0]), "high" at offset 3 (bits [7:3])
template <StringLiteral Name, typename... B> struct BitOffset;
template <StringLiteral Name> struct BitOffset<Name> {
  static constexpr uint8_t value = 0;
};
template <StringLiteral Name, StringLiteral N, uint8_t W, typename... Rest>
struct BitOffset<Name, Bits<N, W>, Rest...> {
  static constexpr bool found = (Name == N);
  static constexpr uint8_t value =
      found ? 0 : W + BitOffset<Name, Rest...>::value;
};

// Find width of a named field in a Bits... pack
template <StringLiteral Name, typename... B> struct BitWidth;
template <StringLiteral Name> struct BitWidth<Name> {
  static constexpr uint8_t value = 0;
};
template <StringLiteral Name, StringLiteral N, uint8_t W, typename... Rest>
struct BitWidth<Name, Bits<N, W>, Rest...> {
  static constexpr bool found = (Name == N);
  static constexpr uint8_t value =
      found ? W : BitWidth<Name, Rest...>::value;
};

/// Packs multiple named bit ranges into a single integer storage value.
///
/// Bit ranges are packed LSB-first: the first Bits entry occupies the lowest
/// bits. The total width of all Bits entries must exactly equal sizeof(T)*8
/// (compile-time enforced).
///
/// @tparam T     Unsigned integer storage type (e.g. uint8_t, uint16_t).
/// @tparam Name  Compile-time string name for packet-level get<>() access.
/// @tparam B     Variadic list of Bits<Name, Width> entries defining the layout.
///
/// Example:
///   Bitfield<uint8_t, "flags",
///     Bits<"version", 3>,           // bits [2:0]
///     Bits<"priority", 5>>          // bits [7:3]
template <typename T, StringLiteral Name_, typename... B> struct Bitfield {
  static_assert(TotalBits<B...>::value == sizeof(T) * 8,
                "Bitfield bits must exactly fill the storage type");
  static constexpr auto Name = Name_;
  T storage = 0;

  /// Extract a named bit range by value.
  ///
  /// Example: auto ver = bf.get<"version">();
  template <StringLiteral Name> constexpr auto get() const {
    constexpr uint8_t width = BitWidth<Name, B...>::value;
    static_assert(width > 0, "Bit field name not found in Bitfield");
    constexpr uint8_t offset = BitOffset<Name, B...>::value;
    constexpr T mask =
        (width >= sizeof(T) * 8) ? ~T(0) : (static_cast<T>(1) << width) - 1;
    return static_cast<T>((storage >> offset) & mask);
  }

  /// Set a named bit range. Returns false if val exceeds the range's width
  /// (i.e. val has bits set above the mask), leaving storage unchanged.
  ///
  /// Example: bf.set<"version">(3);
  template <StringLiteral Name> constexpr bool set(T val) {
    constexpr uint8_t width = BitWidth<Name, B...>::value;
    static_assert(width > 0, "Bit field name not found in Bitfield");
    constexpr uint8_t offset = BitOffset<Name, B...>::value;
    constexpr T mask =
        (width >= sizeof(T) * 8) ? ~T(0) : (static_cast<T>(1) << width) - 1;
    if ((val & mask) != val)
      return false;
    storage = (storage & ~(mask << offset)) | ((val & mask) << offset);
    return true;
  }
};

/// Variable-length UTF-8 string field backed by std::string.
///
/// Behaves like VarField<char> but with std::string ergonomics.
/// Must have a corresponding Length entry, just like VarField.
///
/// Note: no UTF-8 validation is performed on deserialized content.
/// Callers should validate if the protocol requires well-formed text.
///
/// @tparam Name  Compile-time string name matching a Length entry's Target.
///
/// Example:
///   Length<uint8_t, "msg">,
///   StringField<"msg">
template <StringLiteral Name_> struct StringField {
  using value_type = char;
  static constexpr auto Name = Name_;
  std::string value;

  void set(const std::string &s) { value = s; }
  std::string str() const { return value; }
};

// --- Compile-time field lookup ---

// Find a field by name in a tuple of entries.
// Returns the field type and its index within the tuple.
template <StringLiteral Name, typename... Entries> struct FindField;

template <StringLiteral Name, typename First, typename... Rest>
struct FindField<Name, First, Rest...> {
  using type = typename FindField<Name, Rest...>::type;
  static constexpr std::size_t index = 1 + FindField<Name, Rest...>::index;
};

template <StringLiteral Name, typename T, StringLiteral N, uint64_t Count,
          typename... Rest>
struct FindField<Name, Field<T, N, Count>, Rest...> {
  static constexpr bool found = (Name == N);
  using type = std::conditional_t<found, Field<T, N, Count>,
                                  typename FindField<Name, Rest...>::type>;
  static constexpr std::size_t index =
      found ? 0 : 1 + FindField<Name, Rest...>::index;
};

template <StringLiteral Name, typename T, StringLiteral N_, typename... Rest>
struct FindField<Name, VarField<T, N_>, Rest...> {
  static constexpr bool found = (Name == N_);
  using type = std::conditional_t<found, VarField<T, N_>,
                                  typename FindField<Name, Rest...>::type>;
  static constexpr std::size_t index =
      found ? 0 : 1 + FindField<Name, Rest...>::index;
};

template <StringLiteral Name, StringLiteral N_, typename... Rest>
struct FindField<Name, StringField<N_>, Rest...> {
  static constexpr bool found = (Name == N_);
  using type = std::conditional_t<found, StringField<N_>,
                                  typename FindField<Name, Rest...>::type>;
  static constexpr std::size_t index =
      found ? 0 : 1 + FindField<Name, Rest...>::index;
};

template <StringLiteral Name, typename T, StringLiteral N_, typename... B,
          typename... Rest>
struct FindField<Name, Bitfield<T, N_, B...>, Rest...> {
  static constexpr bool found = (Name == N_);
  using type = std::conditional_t<found, Bitfield<T, N_, B...>,
                                  typename FindField<Name, Rest...>::type>;
  static constexpr std::size_t index =
      found ? 0 : 1 + FindField<Name, Rest...>::index;
};

// Named SubPacket lookup (only matches when Name_ is non-empty)
template <StringLiteral Name, typename PacketDef, StringLiteral N_,
          typename... Rest>
struct FindField<Name, SubPacket<PacketDef, N_>, Rest...> {
  static constexpr bool found = (N_.value[0] != '\0') && (Name == N_);
  using type = std::conditional_t<found, SubPacket<PacketDef, N_>,
                                  typename FindField<Name, Rest...>::type>;
  static constexpr std::size_t index =
      found ? 0 : 1 + FindField<Name, Rest...>::index;
};

// Base case
template <StringLiteral Name> struct FindField<Name> {
  using type = void;
  static constexpr std::size_t index = 0;
};

// --- Packet validation (all compile-time) ---

// Check if a name exists as a VarField or StringField in a type list
template <StringLiteral Name, typename... Entries> struct HasVarTarget;
template <StringLiteral Name> struct HasVarTarget<Name> : std::false_type {};
template <StringLiteral Name, typename First, typename... Rest>
struct HasVarTarget<Name, First, Rest...> : HasVarTarget<Name, Rest...> {};
template <StringLiteral Name, typename T, StringLiteral N_, typename... Rest>
struct HasVarTarget<Name, VarField<T, N_>, Rest...> {
  static constexpr bool value = (Name == N_) || HasVarTarget<Name, Rest...>::value;
};
template <StringLiteral Name, StringLiteral N_, typename... Rest>
struct HasVarTarget<Name, StringField<N_>, Rest...> {
  static constexpr bool value = (Name == N_) || HasVarTarget<Name, Rest...>::value;
};

// Check if a VarField/StringField name has a corresponding Length
template <StringLiteral Name, typename... Entries> struct HasLengthFor;
template <StringLiteral Name> struct HasLengthFor<Name> : std::false_type {};
template <StringLiteral Name, typename First, typename... Rest>
struct HasLengthFor<Name, First, Rest...> : HasLengthFor<Name, Rest...> {};
template <StringLiteral Name, typename T, StringLiteral Target_, typename... Rest>
struct HasLengthFor<Name, Length<T, Target_>, Rest...> {
  static constexpr bool value =
      (Name == Target_) || HasLengthFor<Name, Rest...>::value;
};

// Type list wrapper for validation (avoids forward-declaring Packet)
template <typename... Ts> struct TypeList {};

// Helper to unpack the entry list for HasLengthFor
template <StringLiteral Name, typename EntryList> struct HasLengthInList;
template <StringLiteral Name, typename... Entries>
struct HasLengthInList<Name, TypeList<Entries...>> : HasLengthFor<Name, Entries...> {};

// Helper to unpack the entry list for HasVarTarget
template <StringLiteral Name, typename EntryList> struct HasVarTargetInList;
template <StringLiteral Name, typename... Entries>
struct HasVarTargetInList<Name, TypeList<Entries...>> : HasVarTarget<Name, Entries...> {};

// Validate all Length entries target existing VarFields/StringFields
template <typename EntryList, typename... Entries> struct ValidateLengthTargets;
template <typename EntryList>
struct ValidateLengthTargets<EntryList> : std::true_type {};
template <typename EntryList, typename First, typename... Rest>
struct ValidateLengthTargets<EntryList, First, Rest...>
    : ValidateLengthTargets<EntryList, Rest...> {};
template <typename EntryList, typename T, StringLiteral Target_, typename... Rest>
struct ValidateLengthTargets<EntryList, Length<T, Target_>, Rest...> {
  static constexpr bool has_target = HasVarTargetInList<Target_, EntryList>::value;
  static_assert(has_target,
                "Length entry must target an existing VarField or StringField");
  static constexpr bool value =
      has_target && ValidateLengthTargets<EntryList, Rest...>::value;
};

// Validate all VarFields/StringFields have a Length
template <typename EntryList, typename... Entries> struct ValidateVarFields;
template <typename EntryList> struct ValidateVarFields<EntryList> : std::true_type {};
template <typename EntryList, typename First, typename... Rest>
struct ValidateVarFields<EntryList, First, Rest...>
    : ValidateVarFields<EntryList, Rest...> {};

template <typename EntryList, typename T, StringLiteral N_, typename... Rest>
struct ValidateVarFields<EntryList, VarField<T, N_>, Rest...> {
  static constexpr bool has_length = HasLengthInList<N_, EntryList>::value;
  static_assert(has_length, "VarField must have a corresponding Length entry");
  static constexpr bool value =
      has_length && ValidateVarFields<EntryList, Rest...>::value;
};

template <typename EntryList, StringLiteral N_, typename... Rest>
struct ValidateVarFields<EntryList, StringField<N_>, Rest...> {
  static constexpr bool has_length = HasLengthInList<N_, EntryList>::value;
  static_assert(has_length, "StringField must have a corresponding Length entry");
  static constexpr bool value =
      has_length && ValidateVarFields<EntryList, Rest...>::value;
};

// Find a Length entry by its target name
template <StringLiteral Target, typename... Entries> struct FindLengthIndex;

template <StringLiteral Target> struct FindLengthIndex<Target> {
  static constexpr std::size_t index = static_cast<std::size_t>(-1);
};

template <StringLiteral Target, typename First, typename... Rest>
struct FindLengthIndex<Target, First, Rest...> {
  static constexpr std::size_t index =
      1 + FindLengthIndex<Target, Rest...>::index;
};

template <StringLiteral Target, typename T, StringLiteral LTarget,
          typename... Rest>
struct FindLengthIndex<Target, Length<T, LTarget>, Rest...> {
  static constexpr bool found = (Target == LTarget);
  static constexpr std::size_t index =
      found ? 0 : 1 + FindLengthIndex<Target, Rest...>::index;
};

// Validate that Length entries appear before their target VarField/StringField.
// Deserialization reads entries in order and relies on the Length value being
// populated before the variable-length field is encountered.
template <std::size_t Idx, typename AllEntries, typename... Remaining>
struct ValidateLengthOrderImpl;

template <std::size_t Idx, typename AllEntries>
struct ValidateLengthOrderImpl<Idx, AllEntries> : std::true_type {};

template <std::size_t Idx, typename AllEntries, typename First, typename... Rest>
struct ValidateLengthOrderImpl<Idx, AllEntries, First, Rest...>
    : ValidateLengthOrderImpl<Idx + 1, AllEntries, Rest...> {};

template <std::size_t Idx, typename... All, typename T, StringLiteral N_,
          typename... Rest>
struct ValidateLengthOrderImpl<Idx, TypeList<All...>, VarField<T, N_>, Rest...> {
  static constexpr std::size_t len_idx = FindLengthIndex<N_, All...>::index;
  static_assert(len_idx < Idx,
                "Length entry must appear before its target VarField");
  static constexpr bool value =
      (len_idx < Idx) &&
      ValidateLengthOrderImpl<Idx + 1, TypeList<All...>, Rest...>::value;
};

template <std::size_t Idx, typename... All, StringLiteral N_, typename... Rest>
struct ValidateLengthOrderImpl<Idx, TypeList<All...>, StringField<N_>, Rest...> {
  static constexpr std::size_t len_idx = FindLengthIndex<N_, All...>::index;
  static_assert(len_idx < Idx,
                "Length entry must appear before its target StringField");
  static constexpr bool value =
      (len_idx < Idx) &&
      ValidateLengthOrderImpl<Idx + 1, TypeList<All...>, Rest...>::value;
};

// Check for duplicate field names
template <StringLiteral Name, typename... Entries> struct CountFieldName;
template <StringLiteral Name> struct CountFieldName<Name> {
  static constexpr int value = 0;
};
template <StringLiteral Name, typename First, typename... Rest>
struct CountFieldName<Name, First, Rest...> {
  static constexpr int value = CountFieldName<Name, Rest...>::value;
};
template <StringLiteral Name, typename T, StringLiteral N, uint64_t Count,
          typename... Rest>
struct CountFieldName<Name, Field<T, N, Count>, Rest...> {
  static constexpr int value =
      (Name == N ? 1 : 0) + CountFieldName<Name, Rest...>::value;
};
template <StringLiteral Name, typename T, StringLiteral N_, typename... Rest>
struct CountFieldName<Name, VarField<T, N_>, Rest...> {
  static constexpr int value =
      (Name == N_ ? 1 : 0) + CountFieldName<Name, Rest...>::value;
};
template <StringLiteral Name, StringLiteral N_, typename... Rest>
struct CountFieldName<Name, StringField<N_>, Rest...> {
  static constexpr int value =
      (Name == N_ ? 1 : 0) + CountFieldName<Name, Rest...>::value;
};
template <StringLiteral Name, typename T, StringLiteral N_, typename... B,
          typename... Rest>
struct CountFieldName<Name, Bitfield<T, N_, B...>, Rest...> {
  static constexpr int value =
      (Name == N_ ? 1 : 0) + CountFieldName<Name, Rest...>::value;
};
// Named SubPacket
template <StringLiteral Name, typename PacketDef, StringLiteral N_,
          typename... Rest>
struct CountFieldName<Name, SubPacket<PacketDef, N_>, Rest...> {
  static constexpr int value =
      (N_.value[0] != '\0' && Name == N_ ? 1 : 0) +
      CountFieldName<Name, Rest...>::value;
};

template <typename... Entries> struct ValidateNoDuplicates;
template <> struct ValidateNoDuplicates<> : std::true_type {};
template <typename First, typename... Rest>
struct ValidateNoDuplicates<First, Rest...> : ValidateNoDuplicates<Rest...> {};
template <typename T, StringLiteral N, uint64_t Count, typename... Rest>
struct ValidateNoDuplicates<Field<T, N, Count>, Rest...> {
  static_assert(CountFieldName<N, Rest...>::value == 0,
                "Duplicate field name detected");
  static constexpr bool value = ValidateNoDuplicates<Rest...>::value;
};
template <typename T, StringLiteral N_, typename... Rest>
struct ValidateNoDuplicates<VarField<T, N_>, Rest...> {
  static_assert(CountFieldName<N_, Rest...>::value == 0,
                "Duplicate field name detected");
  static constexpr bool value = ValidateNoDuplicates<Rest...>::value;
};
template <StringLiteral N_, typename... Rest>
struct ValidateNoDuplicates<StringField<N_>, Rest...> {
  static_assert(CountFieldName<N_, Rest...>::value == 0,
                "Duplicate field name detected");
  static constexpr bool value = ValidateNoDuplicates<Rest...>::value;
};
template <typename T, StringLiteral N_, typename... B, typename... Rest>
struct ValidateNoDuplicates<Bitfield<T, N_, B...>, Rest...> {
  static_assert(CountFieldName<N_, Rest...>::value == 0,
                "Duplicate field name detected");
  static constexpr bool value = ValidateNoDuplicates<Rest...>::value;
};
// Named SubPacket (skip unnamed)
template <typename PacketDef, StringLiteral N_, typename... Rest>
struct ValidateNoDuplicates<SubPacket<PacketDef, N_>, Rest...> {
  static_assert(N_.value[0] == '\0' || CountFieldName<N_, Rest...>::value == 0,
                "Duplicate field name detected");
  static constexpr bool value = ValidateNoDuplicates<Rest...>::value;
};

// Type traits for get<>() return type dispatch
template <typename T> struct is_string_field : std::false_type {};
template <StringLiteral N> struct is_string_field<StringField<N>> : std::true_type {};

template <typename T> struct is_bitfield : std::false_type {};
template <typename U, StringLiteral N, typename... B>
struct is_bitfield<Bitfield<U, N, B...>> : std::true_type {};

template <typename T> struct is_varfield : std::false_type {};
template <typename U, StringLiteral N>
struct is_varfield<VarField<U, N>> : std::true_type {};

template <typename T> struct is_subpacket : std::false_type {};
template <typename P, StringLiteral N>
struct is_subpacket<SubPacket<P, N>> : std::true_type {};

template <typename T> struct is_crc : std::false_type {};
template <typename U, typename F>
struct is_crc<CRC<U, F>> : std::true_type {};

template <typename T> struct is_sync : std::false_type {};
template <typename U, U V>
struct is_sync<Sync<U, V>> : std::true_type {};

/// Core packet definition. Composes field types into a serializable structure.
///
/// A Packet is defined as a variadic list of field entries that describe the
/// wire format. The library validates the definition at compile time:
///   - At most one endianness tag (BigEndian / LittleEndian)
///   - At least one non-tag field entry
///   - No duplicate field names
///   - Every VarField/StringField has a corresponding Length entry
///   - Every Length targets an existing VarField/StringField
///   - Length entries appear before their target fields
///
/// Packets are designed for layered composition: a SubPacket entry embeds
/// another Packet, allowing outer framing (sync + CRC) to wrap an inner
/// payload that is itself an independent Packet with its own structure.
///
/// @tparam Entries  Variadic list of field types (Field, VarField, Sync, CRC,
///                  ChkByte, Length, SubPacket, Pad, Bitfield, StringField,
///                  BigEndian, LittleEndian).
///
/// Example:
///   using MyPacket = Packet<
///     BigEndian,
///     Sync<uint8_t, 0xAA>,
///     Field<uint16_t, "id">,
///     Length<uint8_t, "payload">,
///     VarField<uint8_t, "payload">,
///     CRC<uint32_t>
///   >;
template <typename... Entries> struct Packet {
  static_assert(sizeof...(Entries) > CountEndianTags<Entries...>::value,
                "Packet must contain at least one field");
  static_assert(CountEndianTags<Entries...>::value <= 1,
                "Packet must have at most one endianness tag");
  static_assert(ValidateNoDuplicates<Entries...>::value);
  static_assert(ValidateVarFields<TypeList<Entries...>, Entries...>::value);
  static_assert(ValidateLengthTargets<TypeList<Entries...>, Entries...>::value);
  static_assert(
      ValidateLengthOrderImpl<0, TypeList<Entries...>, Entries...>::value);

  std::tuple<Entries...> entries;

  /// Access a named field by compile-time string.
  ///
  /// Return type depends on the field kind:
  ///   - Field<T, Name, 1>    → T&
  ///   - Field<T, Name, N>    → T(&)[N]
  ///   - VarField<T, Name>    → std::vector<T>&
  ///   - StringField<Name>    → StringField&  (use .value or .str())
  ///   - Bitfield<T, Name, B> → Bitfield&     (use .get<"bit">()/.set<"bit">())
  ///   - SubPacket<P, Name>   → P&            (the inner Packet)
  template <StringLiteral Name> constexpr auto &get() {
    using Found = typename FindField<Name, Entries...>::type;
    static_assert(!std::is_void_v<Found>, "Field name not found in packet");
    constexpr std::size_t idx = FindField<Name, Entries...>::index;
    auto &field = std::get<idx>(entries);
    using FT = std::remove_cvref_t<decltype(field)>;
    if constexpr (is_subpacket<FT>::value)
      return field.value; // Named SubPacket: return the inner Packet
    else if constexpr (is_string_field<FT>::value || is_bitfield<FT>::value)
      return field; // StringField/Bitfield: return the entry itself
    else if constexpr (is_varfield<FT>::value)
      return field.value; // VarField: return the vector
    else if constexpr (sizeof(field.value) / sizeof(field.value[0]) == 1)
      return field.value[0];
    else
      return field.value;
  }

  /// Const overload of get<Name>().
  template <StringLiteral Name> constexpr const auto &get() const {
    using Found = typename FindField<Name, Entries...>::type;
    static_assert(!std::is_void_v<Found>, "Field name not found in packet");
    constexpr std::size_t idx = FindField<Name, Entries...>::index;
    const auto &field = std::get<idx>(entries);
    using FT = std::remove_cvref_t<decltype(field)>;
    if constexpr (is_subpacket<FT>::value)
      return field.value;
    else if constexpr (is_string_field<FT>::value || is_bitfield<FT>::value)
      return field;
    else if constexpr (is_varfield<FT>::value)
      return field.value;
    else if constexpr (sizeof(field.value) / sizeof(field.value[0]) == 1)
      return field.value[0];
    else
      return field.value;
  }
};

// --- Helpers ---

inline void buf_append(std::vector<uint8_t> &buf, const void *data,
                       std::size_t len) {
  std::size_t old = buf.size();
  buf.resize(old + len);
  std::memcpy(buf.data() + old, data, len);
}

// --- Serialization ---

// Forward declare for SubPacket recursion
template <typename... Entries>
[[nodiscard]] bool serialize(const Packet<Entries...> &pkt, std::vector<uint8_t> &buf,
               PacketError *err_out = nullptr);

// Endianness tags: no-op
template <Endian E>
void serialize_entry(const BigEndian &, std::vector<uint8_t> &, std::size_t) {}
template <Endian E>
void serialize_entry(const LittleEndian &, std::vector<uint8_t> &,
                     std::size_t) {}

// Field: swap each value and append
// Bulk memcpy when endian swap is a no-op.
template <Endian E, typename T, StringLiteral Name, uint64_t Count>
void serialize_entry(const Field<T, Name, Count> &field,
                     std::vector<uint8_t> &buf, std::size_t) {
  constexpr bool needs_swap = sizeof(T) > 1 &&
                              E != Endian::Native &&
                              E != host_endian();
  if constexpr (!needs_swap) {
    buf_append(buf, field.value, sizeof(T) * Count);
  } else {
    for (uint64_t i = 0; i < Count; ++i) {
      T swapped = to_endian_safe<E>(field.value[i]);
      buf_append(buf, &swapped, sizeof(T));
    }
  }
}

// VarField: append only actual elements
// Bulk memcpy when endian swap is a no-op (single-byte, native, or matching
// endianness). Otherwise fall back to per-element swap.
template <Endian E, typename T, StringLiteral Name>
void serialize_entry(const VarField<T, Name> &field, std::vector<uint8_t> &buf,
                     std::size_t) {
  constexpr bool needs_swap = sizeof(T) > 1 &&
                              E != Endian::Native &&
                              E != host_endian();
  if constexpr (!needs_swap) {
    const std::size_t nbytes = field.value.size() * sizeof(T);
    buf_append(buf, field.value.data(), nbytes);
  } else {
    for (std::size_t i = 0; i < field.value.size(); ++i) {
      T swapped = to_endian_safe<E>(field.value[i]);
      buf_append(buf, &swapped, sizeof(T));
    }
  }
}

// Sync: write constant value
template <Endian E, typename T, T Value>
void serialize_entry(const Sync<T, Value> &, std::vector<uint8_t> &buf,
                     std::size_t) {
  T v = to_endian_safe<E>(Value);
  buf_append(buf, &v, sizeof(T));
}

// Length: placeholder -- filled by serialize() which has access to the packet
template <Endian E, typename T, StringLiteral Target>
void serialize_entry(const Length<T, Target> &, std::vector<uint8_t> &buf,
                     std::size_t) {
  T zero = 0;
  buf_append(buf, &zero, sizeof(T));
}

// CRC: compute over [start_offset..end), append
template <Endian E, typename T, typename Func>
void serialize_entry(const CRC<T, Func> &crc, std::vector<uint8_t> &buf,
                     std::size_t start_offset) {
  if (start_offset <= buf.size()) {
    crc.value = Func::compute(buf.data() + start_offset, buf.size() - start_offset);
  } else {
    crc.value = Func::compute(buf.data(), 0);
  }
  T swapped = to_endian_safe<E>(crc.value);
  buf_append(buf, &swapped, sizeof(T));
}

// ChkByte: compute over [start_offset..end), append
// Accumulates with modular (wrapping) arithmetic on T, matching common
// protocol checksum conventions (e.g. 8-bit sum-of-bytes).
template <Endian E, typename T>
void serialize_entry(const ChkByte<T> &chk, std::vector<uint8_t> &buf,
                     std::size_t start_offset) {
  T computed = 0;
  for (std::size_t i = std::min(start_offset, buf.size());
       i < buf.size(); ++i)
    computed += static_cast<T>(buf[i]);
  chk.value = computed;
  T swapped = to_endian_safe<E>(computed);
  buf_append(buf, &swapped, sizeof(T));
}

// Bitfield: serialize the storage value
template <Endian E, typename T, StringLiteral Name, typename... B>
void serialize_entry(const Bitfield<T, Name, B...> &bf, std::vector<uint8_t> &buf,
                     std::size_t) {
  T swapped = to_endian_safe<E>(bf.storage);
  buf_append(buf, &swapped, sizeof(T));
}

// Pad: write N zero bytes
template <Endian E, uint64_t N>
void serialize_entry(const Pad<N> &, std::vector<uint8_t> &buf, std::size_t) {
  buf.insert(buf.end(), N, 0);
}

// StringField: same as VarField<char>
template <Endian E, StringLiteral Name>
void serialize_entry(const StringField<Name> &field, std::vector<uint8_t> &buf,
                     std::size_t) {
  buf_append(buf, field.value.data(), field.value.size());
}

// SubPacket: recurse (inner packet detects its own endianness)
template <Endian E, typename PacketDef, StringLiteral Name_>
PacketError serialize_entry(const SubPacket<PacketDef, Name_> &sub,
                            std::vector<uint8_t> &buf, std::size_t) {
  PacketError inner_err{};
  (void)serialize(sub.value, buf, &inner_err);
  return inner_err;
}

// Serialize implementation: detect endianness, fold, resolve Length entries
namespace detail {
template <typename... Entries>
PacketError serialize_impl(const Packet<Entries...> &pkt,
                           std::vector<uint8_t> &buf) {
  constexpr Endian E = DetectEndian<Entries...>::value;
  std::size_t start_offset = buf.size();
  buf.reserve(start_offset + wire_size(pkt));
  PacketError err = PacketError::None;
  std::apply(
      [&](const auto &...entry) {
        auto process = [&](const auto &e) {
          if (err != PacketError::None)
            return;
          using ET = std::remove_cvref_t<decltype(e)>;
          if constexpr (requires { ET::is_length; }) {
            // Length entry: record position, write placeholder
            std::size_t len_offset = buf.size();
            serialize_entry<E>(e, buf, start_offset);
            // Look up the target VarField's count and patch
            constexpr auto target_name = ET::Target;
            const auto &target =
                std::get<FindField<target_name, Entries...>::index>(
                    pkt.entries);
            using LenT = decltype(e.value);
            constexpr std::size_t elem_size =
                sizeof(typename std::remove_cvref_t<decltype(target)>::value_type);
            // Check for overflow before multiplying: if size * elem_size
            // would exceed LenT::max(), report overflow without risking
            // a wrapped size_t on 32-bit platforms.
            if (target.value.size() >
                static_cast<std::size_t>(std::numeric_limits<LenT>::max()) / elem_size) {
              err = PacketError::LengthOverflow;
              return;
            }
            std::size_t byte_count = target.value.size() * elem_size;
            LenT len_val =
                to_endian_safe<E>(static_cast<LenT>(byte_count));
            std::memcpy(buf.data() + len_offset, &len_val, sizeof(LenT));
          } else if constexpr (is_subpacket<ET>::value) {
            PacketError sub_err = serialize_entry<E>(e, buf, start_offset);
            if (sub_err != PacketError::None)
              err = sub_err;
          } else {
            serialize_entry<E>(e, buf, start_offset);
          }
        };
        (process(entry), ...);
      },
      pkt.entries);
  if (err != PacketError::None)
    buf.resize(start_offset); // rollback partial writes on failure
  return err;
}
} // namespace detail

/// Serialize a packet into a byte buffer.
///
/// Appends the serialized bytes to @p buf (existing content is preserved,
/// allowing layered serialization). On failure the buffer is rolled back
/// to its original size.
///
/// @param pkt      The packet to serialize. May be const; mutable CRC/ChkByte
///                 values are updated via the mutable keyword.
/// @param buf      Output buffer. Bytes are appended to the end.
/// @param err_out  Optional pointer to receive the specific error code on failure.
/// @return true on success, false on failure (check *err_out for details).
template <typename... Entries>
[[nodiscard]] bool serialize(const Packet<Entries...> &pkt, std::vector<uint8_t> &buf,
               PacketError *err_out) {
  PacketError err = detail::serialize_impl(pkt, buf);
  if (err_out)
    *err_out = err;
  return err == PacketError::None;
}

// --- Deserialization ---

// Endianness tags: no-op
template <Endian E>
bool deserialize_entry(BigEndian &, const uint8_t *&, const uint8_t *) {
  return true;
}
template <Endian E>
bool deserialize_entry(LittleEndian &, const uint8_t *&, const uint8_t *) {
  return true;
}

// Field: read from buffer and swap
template <Endian E, typename T, StringLiteral Name, uint64_t Count>
bool deserialize_entry(Field<T, Name, Count> &field, const uint8_t *&buf,
                       const uint8_t *end) {
  std::size_t remaining = static_cast<std::size_t>(end - buf);
  if (remaining / sizeof(T) < Count)
    return false;
  for (uint64_t i = 0; i < Count; ++i) {
    std::memcpy(&field.value[i], buf, sizeof(T));
    field.value[i] = to_endian_safe<E>(field.value[i]);
    buf += sizeof(T);
  }
  return true;
}

// Sync: read and verify
// Returns: 1 = match, 0 = mismatch, -1 = buffer overflow
template <Endian E, typename T, T Value>
int deserialize_entry(Sync<T, Value> &, const uint8_t *&buf,
                      const uint8_t *end) {
  if (buf + sizeof(T) > end)
    return -1;
  T read_val;
  std::memcpy(&read_val, buf, sizeof(T));
  read_val = to_endian_safe<E>(read_val);
  buf += sizeof(T);
  return read_val == Value ? 1 : 0;
}

// CRC: read and verify
template <Endian E, typename T, typename Func>
bool deserialize_entry(CRC<T, Func> &crc, const uint8_t *&buf,
                       const uint8_t *end, const uint8_t *start) {
  if (buf + sizeof(T) > end)
    return false;
  if (buf < start)
    return false;
  T computed = Func::compute(start, static_cast<std::size_t>(buf - start));
  std::memcpy(&crc.value, buf, sizeof(T));
  crc.value = to_endian_safe<E>(crc.value);
  buf += sizeof(T);
  return crc.value == computed;
}

// ChkByte: read and verify
template <Endian E, typename T>
bool deserialize_entry(ChkByte<T> &chk, const uint8_t *&buf,
                       const uint8_t *end, const uint8_t *start) {
  if (buf + sizeof(T) > end)
    return false;
  T computed = 0;
  for (const uint8_t *p = start; p < buf; ++p)
    computed += static_cast<T>(*p);
  std::memcpy(&chk.value, buf, sizeof(T));
  chk.value = to_endian_safe<E>(chk.value);
  buf += sizeof(T);
  return chk.value == computed;
}

// Length: read the length value (VarField count resolved in deserialize fold)
template <Endian E, typename T, StringLiteral Target>
bool deserialize_entry(Length<T, Target> &len, const uint8_t *&buf,
                       const uint8_t *end) {
  if (buf + sizeof(T) > end)
    return false;
  std::memcpy(&len.value, buf, sizeof(T));
  len.value = to_endian_safe<E>(len.value);
  buf += sizeof(T);
  return true;
}

// VarField: read elements (size must be set before this is called)
template <Endian E, typename T, StringLiteral Name>
bool deserialize_entry(VarField<T, Name> &field, const uint8_t *&buf,
                       const uint8_t *end) {
  std::size_t remaining = static_cast<std::size_t>(end - buf);
  if (remaining / sizeof(T) < field.value.size())
    return false;
  for (std::size_t i = 0; i < field.value.size(); ++i) {
    std::memcpy(&field.value[i], buf, sizeof(T));
    field.value[i] = to_endian_safe<E>(field.value[i]);
    buf += sizeof(T);
  }
  return true;
}

// Forward declare for SubPacket recursion
template <typename... Entries>
[[nodiscard]] bool deserialize(Packet<Entries...> &pkt, const uint8_t *&buf,
                 const uint8_t *end, PacketError *err_out = nullptr);

// Bitfield: read storage value
template <Endian E, typename T, StringLiteral Name, typename... B>
bool deserialize_entry(Bitfield<T, Name, B...> &bf, const uint8_t *&buf,
                       const uint8_t *end) {
  if (buf + sizeof(T) > end)
    return false;
  std::memcpy(&bf.storage, buf, sizeof(T));
  bf.storage = to_endian_safe<E>(bf.storage);
  buf += sizeof(T);
  return true;
}

// Pad: skip N bytes
template <Endian E, uint64_t N>
bool deserialize_entry(Pad<N> &, const uint8_t *&buf, const uint8_t *end) {
  std::size_t remaining = static_cast<std::size_t>(end - buf);
  if (N > remaining)
    return false;
  buf += N;
  return true;
}

// StringField: read characters
template <Endian E, StringLiteral Name>
bool deserialize_entry(StringField<Name> &field, const uint8_t *&buf,
                       const uint8_t *end) {
  if (buf + field.value.size() > end)
    return false;
  field.value.assign(reinterpret_cast<const char *>(buf), field.value.size());
  buf += field.value.size();
  return true;
}

// SubPacket: recurse (inner packet detects its own endianness)
template <Endian E, typename PacketDef, StringLiteral Name_>
PacketError deserialize_entry(SubPacket<PacketDef, Name_> &sub,
                              const uint8_t *&buf, const uint8_t *end) {
  PacketError inner_err{};
  (void)deserialize(sub.value, buf, end, &inner_err);
  return inner_err;
}


// Deserialize implementation: detect endianness from entries, fold
namespace detail {
template <typename... Entries>
PacketError deserialize_impl(Packet<Entries...> &pkt, const uint8_t *&buf,
                             const uint8_t *end) {
  constexpr Endian E = DetectEndian<Entries...>::value;
  if (buf > end)
    return PacketError::BufferOverflow;
  const uint8_t *start = buf;
  PacketError err = PacketError::None;
  std::apply(
      [&](auto &...entry) {
        auto process = [&](auto &e) {
          if (err != PacketError::None)
            return;
          using ET = std::remove_cvref_t<decltype(e)>;
          if constexpr (std::is_same_v<ET, BigEndian> ||
                        std::is_same_v<ET, LittleEndian>) {
            // skip
          } else if constexpr (requires {
                                 ET::Name;
                                 typename ET::value_type;
                               }) {
            // VarField/StringField: read count from corresponding Length entry
            constexpr auto name = ET::Name;
            constexpr std::size_t len_idx =
                FindLengthIndex<name, Entries...>::index;
            auto &len_entry = std::get<len_idx>(pkt.entries);
            // Validate byte count against remaining buffer before any
            // arithmetic to avoid size_t overflow on 32-bit platforms
            std::size_t remaining = static_cast<std::size_t>(end - buf);
            if (static_cast<uint64_t>(len_entry.value) > remaining) {
              err = PacketError::BufferOverflow;
              return;
            }
            std::size_t byte_count = static_cast<std::size_t>(len_entry.value);
            // Validate that byte count is divisible by element size
            if constexpr (sizeof(typename ET::value_type) > 1) {
              if (byte_count % sizeof(typename ET::value_type) != 0) {
                err = PacketError::InvalidAlignment;
                return;
              }
            }
            std::size_t count = byte_count / sizeof(typename ET::value_type);
            e.value.resize(count);
            if (!deserialize_entry<E>(e, buf, end))
              err = PacketError::BufferOverflow;
          } else if constexpr (requires(ET &x, const uint8_t *&b,
                                        const uint8_t *e2,
                                        const uint8_t *s) {
                                 {
                                   deserialize_entry<E>(x, b, e2, s)
                                 } -> std::same_as<bool>;
                               }) {
            // CRC/ChkByte: need start pointer for checksum computation
            if (!deserialize_entry<E>(e, buf, end, start)) {
              if constexpr (is_crc<ET>::value)
                err = PacketError::CrcMismatch;
              else
                err = PacketError::ChecksumMismatch;
            }
          } else if constexpr (is_sync<ET>::value) {
            // Sync field: mismatch or buffer overflow
            int sync_result = deserialize_entry<E>(e, buf, end);
            if (sync_result < 0)
              err = PacketError::BufferOverflow;
            else if (sync_result == 0)
              err = PacketError::SyncMismatch;
          } else if constexpr (is_subpacket<ET>::value) {
            PacketError sub_err = deserialize_entry<E>(e, buf, end);
            if (sub_err != PacketError::None)
              err = sub_err;
          } else {
            if (!deserialize_entry<E>(e, buf, end))
              err = PacketError::BufferOverflow;
          }
        };
        (process(entry), ...);
      },
      pkt.entries);
  return err;
}
} // namespace detail

/// Deserialize a packet from a byte buffer.
///
/// Reads fields sequentially from @p buf, advancing the pointer as bytes are
/// consumed. On success, @p buf points past the last byte read. On failure,
/// @p buf may point to an intermediate position.
///
/// @param pkt      Output packet to populate.
/// @param buf      Pointer to current read position; advanced on success.
/// @param end      Pointer to one-past-the-end of the input buffer.
/// @param err_out  Optional pointer to receive the specific error code on failure.
/// @return true on success, false on failure (check *err_out for details).
template <typename... Entries>
[[nodiscard]] bool deserialize(Packet<Entries...> &pkt, const uint8_t *&buf,
                 const uint8_t *end, PacketError *err_out) {
  PacketError err = detail::deserialize_impl(pkt, buf, end);
  if (err_out)
    *err_out = err;
  return err == PacketError::None;
}

// --- Size calculation ---

/// Compile-time size of a single entry in bytes.
/// Returns 0 for variable-length types (VarField, StringField) since their
/// size is only known at runtime.
template <typename T> struct EntrySize;

template <> struct EntrySize<BigEndian> {
  static constexpr std::size_t value = 0;
};

template <> struct EntrySize<LittleEndian> {
  static constexpr std::size_t value = 0;
};

template <typename T, StringLiteral Name, uint64_t Count>
struct EntrySize<Field<T, Name, Count>> {
  static constexpr std::size_t value = sizeof(T) * Count;
};

template <typename T, T Value> struct EntrySize<Sync<T, Value>> {
  static constexpr std::size_t value = sizeof(T);
};

template <typename T, typename Func> struct EntrySize<CRC<T, Func>> {
  static constexpr std::size_t value = sizeof(T);
};

template <typename T, StringLiteral Target>
struct EntrySize<Length<T, Target>> {
  static constexpr std::size_t value = sizeof(T);
};

template <typename T, StringLiteral Name_>
struct EntrySize<VarField<T, Name_>> {
  static constexpr std::size_t value =
      0; // runtime size, not known at compile time
};

template <typename T> struct EntrySize<ChkByte<T>> {
  static constexpr std::size_t value = sizeof(T);
};

template <typename T, StringLiteral Name, typename... B>
struct EntrySize<Bitfield<T, Name, B...>> {
  static constexpr std::size_t value = sizeof(T);
};

template <uint64_t N> struct EntrySize<Pad<N>> {
  static constexpr std::size_t value = N;
};

template <StringLiteral Name_> struct EntrySize<StringField<Name_>> {
  static constexpr std::size_t value = 0; // runtime size
};

template <typename... Entries> struct EntrySize<Packet<Entries...>> {
  static constexpr std::size_t value = (EntrySize<Entries>::value + ...);
};

template <typename PacketDef, StringLiteral Name_>
struct EntrySize<SubPacket<PacketDef, Name_>> {
  static constexpr std::size_t value = EntrySize<PacketDef>::value;
};

/// Compile-time total size of a Packet's fixed-size fields in bytes.
/// Variable-length fields (VarField, StringField) contribute 0.
///
/// Example:
///   constexpr auto sz = packet_size<MyPacket>;
template <typename P> constexpr std::size_t packet_size = EntrySize<P>::value;

// Compute total wire size of a packet (fixed + variable parts).
// The fixed part is known at compile time via packet_size; this adds
// the runtime contribution of VarField and StringField entries.
template <typename... Entries>
std::size_t wire_size(const Packet<Entries...> &pkt) {
  constexpr std::size_t fixed = packet_size<Packet<Entries...>>;
  std::size_t var = 0;
  std::apply(
      [&](const auto &...entry) {
        auto accum = [&](const auto &e) {
          using ET = std::remove_cvref_t<decltype(e)>;
          if constexpr (is_varfield<ET>::value)
            var += e.value.size() * sizeof(typename ET::value_type);
          else if constexpr (is_string_field<ET>::value)
            var += e.value.size();
          else if constexpr (is_subpacket<ET>::value)
            var += wire_size(e.value);
        };
        (accum(entry), ...);
      },
      pkt.entries);
  return fixed + var;
}

// --- Pretty print ---

/// Concept for dump output: any callable that accepts const char*.
///
/// Example sinks:
///   - FileSink{stdout}                         (writes to FILE*)
///   - [](const char* s) { my_log(s); }         (custom lambda)
template <typename T>
concept OutputSink = requires(T t, const char *s) { t(s); };

/// FILE* adapter satisfying OutputSink. Wraps fputs for dump() output.
struct FileSink {
  FILE *fp;
  FileSink(FILE *f = stdout) : fp(f) {}
  void operator()(const char *s) const { std::fputs(s, fp); }
};

// Format helper: snprintf into stack buffer, fall back to dynamic on truncation
template <OutputSink Sink, typename... Args>
void sink_printf(Sink &&sink, const char *fmt, Args... args) {
  char buf[512];
  int n = std::snprintf(buf, sizeof(buf), fmt, args...);
  if (n < 0)
    return;
  if (static_cast<std::size_t>(n) < sizeof(buf)) {
    sink(buf);
  } else {
    std::vector<char> dyn(static_cast<std::size_t>(n) + 1);
    std::snprintf(dyn.data(), dyn.size(), fmt, args...);
    sink(dyn.data());
  }
}

// --- Sink-based dump_entry overloads ---

template <OutputSink Sink, typename T, StringLiteral Name, uint64_t Count>
void dump_entry(const Field<T, Name, Count> &field, Sink &&sink) {
  sink_printf(sink, "  %s: ", Name.value);
  if constexpr (Count == 1) {
    if constexpr (std::is_floating_point_v<T>)
      sink_printf(sink, "%g", static_cast<double>(field.value[0]));
    else if constexpr (sizeof(T) == 1)
      sink_printf(sink, "0x%02x", static_cast<unsigned>(field.value[0]));
    else if constexpr (std::is_signed_v<T>)
      sink_printf(sink, "%lld", static_cast<long long>(field.value[0]));
    else
      sink_printf(sink, "%llu",
                  static_cast<unsigned long long>(field.value[0]));
  } else {
    sink("[");
    for (uint64_t i = 0; i < Count; ++i) {
      if (i > 0) sink(", ");
      if constexpr (sizeof(T) == 1)
        sink_printf(sink, "0x%02x", static_cast<unsigned>(field.value[i]));
      else if constexpr (std::is_signed_v<T>)
        sink_printf(sink, "%lld", static_cast<long long>(field.value[i]));
      else
        sink_printf(sink, "%llu",
                    static_cast<unsigned long long>(field.value[i]));
    }
    sink("]");
  }
  sink("\n");
}

template <OutputSink Sink, typename T, StringLiteral Name_>
void dump_entry(const VarField<T, Name_> &field, Sink &&sink) {
  sink_printf(sink, "  %s: [%zu elements] ", Name_.value, field.value.size());
  if constexpr (std::is_same_v<T, char>) {
    for (auto c : field.value)
      sink_printf(sink, "%c", c);
  } else if constexpr (sizeof(T) == 1) {
    for (auto b : field.value)
      sink_printf(sink, "%02x ", static_cast<unsigned>(b));
  } else {
    sink("[");
    for (std::size_t i = 0; i < field.value.size(); ++i) {
      if (i > 0) sink(", ");
      if constexpr (std::is_signed_v<T>)
        sink_printf(sink, "%lld", static_cast<long long>(field.value[i]));
      else
        sink_printf(sink, "%llu",
                    static_cast<unsigned long long>(field.value[i]));
    }
    sink("]");
  }
  sink("\n");
}

template <OutputSink Sink, StringLiteral Name_>
void dump_entry(const StringField<Name_> &field, Sink &&sink) {
  sink_printf(sink, "  %s: \"%s\"\n", Name_.value, field.value.c_str());
}

template <OutputSink Sink, typename T, T Value>
void dump_entry(const Sync<T, Value> &, Sink &&sink) {
  sink_printf(sink, "  sync: 0x%02llx\n",
              static_cast<unsigned long long>(Value));
}

template <OutputSink Sink, typename T, typename Func>
void dump_entry(const CRC<T, Func> &crc, Sink &&sink) {
  sink_printf(sink, "  crc: 0x%0*llx\n", static_cast<int>(sizeof(T) * 2),
              static_cast<unsigned long long>(crc.value));
}

template <OutputSink Sink, typename T>
void dump_entry(const ChkByte<T> &chk, Sink &&sink) {
  sink_printf(sink, "  chkbyte: 0x%0*llx\n", static_cast<int>(sizeof(T) * 2),
              static_cast<unsigned long long>(chk.value));
}

template <OutputSink Sink, typename T, StringLiteral Target_>
void dump_entry(const Length<T, Target_> &len, Sink &&sink) {
  sink_printf(sink, "  length(%s): %llu\n", Target_.value,
              static_cast<unsigned long long>(len.value));
}

template <OutputSink Sink, uint64_t N>
void dump_entry(const Pad<N> &, Sink &&sink) {
  sink_printf(sink, "  pad: %llu bytes\n", static_cast<unsigned long long>(N));
}

template <OutputSink Sink, typename T, StringLiteral Name, typename... B>
void dump_entry(const Bitfield<T, Name, B...> &bf, Sink &&sink) {
  sink_printf(sink, "  bitfield (0x%0*llx):\n",
              static_cast<int>(sizeof(T) * 2),
              static_cast<unsigned long long>(bf.storage));
  auto print_bits = [&]<StringLiteral N, uint8_t W>(Bits<N, W>) {
    constexpr uint8_t offset = BitOffset<N, B...>::value;
    constexpr T mask =
        (W >= sizeof(T) * 8) ? ~T(0) : (static_cast<T>(1) << W) - 1;
    T val = (bf.storage >> offset) & mask;
    sink_printf(sink, "    %s[%u]: %llu\n", N.value, W,
                static_cast<unsigned long long>(val));
  };
  (print_bits(B{}), ...);
}

template <OutputSink Sink>
void dump_entry(const BigEndian &, Sink &&) {}
template <OutputSink Sink>
void dump_entry(const LittleEndian &, Sink &&) {}

// Forward declare dump for SubPacket recursion
template <OutputSink Sink, typename... Entries>
void dump(const Packet<Entries...> &pkt, Sink &&sink);

template <OutputSink Sink, typename PacketDef, StringLiteral Name_>
void dump_entry(const SubPacket<PacketDef, Name_> &sub, Sink &&sink) {
  if constexpr (Name_.value[0] != '\0')
    sink_printf(sink, "  subpacket(%s):\n", Name_.value);
  else
    sink("  subpacket:\n");
  dump(sub.value, sink);
}

/// Pretty-print a packet to any OutputSink (callable accepting const char*).
///
/// Prints each field on its own line with type-appropriate formatting:
/// hex for bytes, decimal for integers, %g for floats, quoted strings, etc.
/// SubPackets are printed recursively with indentation.
///
/// @param pkt   The packet to dump.
/// @param sink  An OutputSink callable, e.g. FileSink{stderr} or a lambda.
template <OutputSink Sink, typename... Entries>
void dump(const Packet<Entries...> &pkt, Sink &&sink) {
  sink("Packet {\n");
  std::apply(
      [&sink](const auto &...entry) { (dump_entry(entry, sink), ...); },
      pkt.entries);
  sink("}\n");
}

/// Pretty-print a packet to a FILE* (defaults to stdout).
template <typename... Entries>
void dump(const Packet<Entries...> &pkt, FILE *out = stdout) {
  dump(pkt, FileSink{out});
}

} // namespace packeteer
