@0xbf5147cbbecf40c1;

# Tiny: ~8 bytes logical data
struct TinyMessage {
    msgType  @0 :UInt8;
    senderId @1 :UInt16;
    sequence @2 :UInt32;
    flags    @3 :UInt8;
}

# Medium: ~26 bytes logical data
struct MediumMessage {
    msgType   @0 :UInt8;
    senderId  @1 :UInt16;
    timestamp @2 :UInt32;
    posX      @3 :Float32;
    posY      @4 :Float32;
    posZ      @5 :Float32;
    heading   @6 :UInt16;
    status    @7 :UInt8;
    sessionId @8 :UInt32;
}

# Complex: variable-length
struct ComplexMessage {
    msgType   @0 :UInt8;
    senderId  @1 :UInt16;
    timestamp @2 :UInt32;
    priority  @3 :UInt8;
    payload   @4 :Text;
    metadata  @5 :Data;
}
