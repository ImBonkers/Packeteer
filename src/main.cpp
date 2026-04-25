#include <cstdint>
#include <cstdio>
#include <vector>

#include "packeteer.hpp"

// Demonstrates: Bitfield, Pad, StringField, dump
using ProtocolPacket = packeteer::Packet<
    packeteer::BigEndian, packeteer::Sync<uint8_t, 0xAA>,
    packeteer::Bitfield<uint8_t, "bf", packeteer::Bits<"version", 3>,
                        packeteer::Bits<"flags", 5>>,
    packeteer::Field<uint16_t, "id">, packeteer::Pad<2>,
    packeteer::Length<uint16_t, "message">, packeteer::StringField<"message">,
    packeteer::CRC<uint32_t, packeteer::CRC32>>;

int main() {
  ProtocolPacket pkt;

  // Set bitfield values
  pkt.get<"bf">().set<"version">(4);
  pkt.get<"bf">().set<"flags">(0x1F);

  pkt.get<"id">() = 1337;

  // Set string
  pkt.get<"message">().set("Hello, World!");

  // Serialize
  std::vector<uint8_t> buf;
  if (!packeteer::serialize(pkt, buf)) {
    printf("Serialization failed\n");
    return 1;
  }

  printf("=== Serialized ===\n");
  printf("Size: %zu bytes\n", buf.size());
  printf("Bytes: ");
  for (auto b : buf)
    printf("%02x ", b);
  printf("\n\n");

  // Dump original
  printf("=== Original ===\n");
  packeteer::dump(pkt);
  printf("\n");

  // Deserialize
  ProtocolPacket pkt2;
  const uint8_t *read_ptr = buf.data();
  const uint8_t *end = buf.data() + buf.size();
  bool valid = packeteer::deserialize(pkt2, read_ptr, end);

  printf("=== Deserialized ===\n");
  printf("Valid: %s\n", valid ? "yes" : "no");
  packeteer::dump(pkt2);

  // Access bitfield values
  printf("\nversion: %u, flags: 0x%02x\n", pkt2.get<"bf">().get<"version">(),
         pkt2.get<"bf">().get<"flags">());

  return 0;
}
