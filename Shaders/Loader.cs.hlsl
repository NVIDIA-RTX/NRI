// © 2026 NVIDIA Corporation

#include "NRI.hlsl"

/*
GDeflate decompression (see "https://docs.vulkan.org/spec/latest/chapters/memory_decompression.html" for the format).

Data is split into 64 KB tiles. A tile is a sequence of DEFLATE blocks, but symbols are distributed across 32 bit streams in round-robin order, i.e.
each lane of a thread group reads its own stream. Streams are interleaved: when a lane needs more bits, it takes the next unread 32-bit word of the tile,
lanes are served in order. A length symbol is followed by its distance in the next round of the same lane. The longest match is 65538 bytes, not 258.

The decoder is a state machine: a step has two phases, each ends with a barrier. Barriers are never inside of data-dependent control flow, because not all
shader compilers accept this. All lanes compute the same shared state ("uniform" below) from the data published in the group shared memory.
*/

#define LANE_NUM            32
#define ALL_LANES           0xFFFFFFFF
#define TILE_DESC_SIZE      16

#define MAX_LITERAL_NUM     288
#define MAX_SYMBOL_NUM      (MAX_LITERAL_NUM + 32) // literals and lengths, then distances
#define END_OF_BLOCK        256
#define LONG_COPY_SIZE      64 // longer copies are shared by all lanes

// States
#define STATE_TILE          0 // take the next tile
#define STATE_BLOCK         1 // read block header
#define STATE_STORED        2 // copy uncompressed data
#define STATE_LENGTHS_INIT  3 // read lengths of the codes used to compress code lengths
#define STATE_LENGTHS       4 // read code lengths
#define STATE_SYMBOLS_INIT  5 // sort symbols by code length
#define STATE_SYMBOLS       6 // read symbols, write literals
#define STATE_COPY          7 // copy matches
#define STATE_DONE          8

// Votes
#define VOTE_REFILL         0 // a lane needs more bits
#define VOTE_A              1
#define VOTE_B              2
#define VOTE_C              3
#define VOTE_NUM            4

struct Constants {
    uint32_t tileDescOffset; // in "g_Input"
    uint32_t tileNum;
    uint32_t tileStepMaxNum;
};

struct TileDesc {
    uint32_t inputOffset; // a multiple of 4
    uint32_t inputSize;
    uint32_t outputOffset; // a multiple of 4
    uint32_t outputSize;
};

struct BitStream {
    uint2 bits;
    uint32_t bitNum; // at least 32 between steps
};

NRI_ROOT_CONSTANTS(Constants, g_Constants, 0, 0);
NRI_RESOURCE(RWByteAddressBuffer, g_Input, u, 0, 1); // read-only
NRI_RESOURCE(RWByteAddressBuffer, g_Output, u, 1, 1);
NRI_RESOURCE(RWByteAddressBuffer, g_Status, u, 2, 1); // next tile index, then 1 bit per tile set if the tile is corrupted

groupshared uint32_t g_IsDone;
groupshared uint32_t g_Votes[2 * VOTE_NUM]; // for even and odd steps
groupshared uint32_t g_Values[LANE_NUM];
groupshared uint32_t g_CodeLengths[64];         // 4 bits per symbol
groupshared uint32_t g_CodeNums[LANE_NUM];      // number of codes by length, "16+" is for distances
groupshared uint32_t g_FirstCodes[LANE_NUM];    // first code by length (left-aligned)
groupshared uint32_t g_FirstSymbols[LANE_NUM];  // symbol of the first code by length
groupshared uint32_t g_NextSymbols[LANE_NUM];
groupshared uint32_t g_Symbols[MAX_SYMBOL_NUM]; // sorted by code
groupshared uint32_t g_CopyOffsets[LANE_NUM];
groupshared uint32_t g_CopyDistances[LANE_NUM];
groupshared uint32_t g_CopySizes[LANE_NUM];

uint32_t GetMask(uint32_t bitNum) { // [0; 31]
    return (1u << bitNum) - 1u;
}

uint32_t GetTopBit(uint32_t x) { // 0 for "x = 0"
    return 31 - firstbitlow(reversebits(x | 1));
}

// Bit stream

void SkipBits(inout BitStream stream, uint32_t bitNum) { // [0; 31]
    stream.bits.x = (stream.bits.x >> bitNum) | ((stream.bits.y << 1) << (31 - bitNum));
    stream.bits.y >>= bitNum;
    stream.bitNum -= bitNum;
}

void AddBits(inout BitStream stream, uint32_t bits) { // "stream.bitNum" is in [1; 31]
    stream.bits.x |= bits << stream.bitNum;
    stream.bits.y = bits >> (32 - stream.bitNum);
    stream.bitNum += 32;
}

// Code tables

uint32_t GetCodeLength(uint32_t symbol) {
    return (g_CodeLengths[symbol >> 3] >> ((symbol & 7) * 4)) & 0xF;
}

void SetCodeLengths(uint32_t symbol, uint32_t num, uint32_t codeLength) { // "num" is in [1; 6]
    uint32_t i = symbol >> 3;
    uint32_t shift = (symbol & 7) * 4;
    uint32_t bits = (codeLength * 0x11111111) >> (32 - num * 4); // don't use "GetMask", FXC miscompiles it together with shifts

    InterlockedOr(g_CodeLengths[i], bits << shift);

    if (shift + num * 4 > 32)
        InterlockedOr(g_CodeLengths[i + 1], bits >> (32 - shift));
}

uint32_t DecodeSymbol(uint32_t bits, uint32_t table, out uint32_t codeLength) { // "table" is 0 or 16
    uint32_t code = reversebits(bits) & 0xFFFF0000;

    // The last length with the first code not greater than the code
    uint32_t i = table;
    i += code >= g_FirstCodes[i + 8] ? 8 : 0;
    i += code >= g_FirstCodes[i + 4] ? 4 : 0;
    i += code >= g_FirstCodes[i + 2] ? 2 : 0;
    i += code >= g_FirstCodes[i + 1] ? 1 : 0;

    codeLength = max(i - table, 1);
    i = table + codeLength;

    uint32_t index = g_FirstSymbols[i] + ((code - g_FirstCodes[i]) >> (32 - codeLength));
    index = min(index, MAX_SYMBOL_NUM - 1);

    // Clamping is needed only for corrupted data
    return min(g_Symbols[index], table ? 31 : MAX_LITERAL_NUM - 1);
}

// Output

void WriteByte(uint32_t offset, uint32_t value) {
    uint32_t unused;
    g_Output.InterlockedOr(offset & ~3u, value << ((offset & 3) * 8), unused);
}

uint32_t ReadByte(uint32_t offset) {
    return (g_Output.Load(offset & ~3u) >> ((offset & 3) * 8)) & 0xFF;
}

// Writes each "stride"-th word of a match. Reads only the data preceding the match, i.e. words are independent
void CopyMatch(uint32_t offset, uint32_t distance, uint32_t size, uint32_t firstWord, uint32_t stride) {
    uint32_t end = offset + size;
    uint32_t src = offset - distance;
    uint32_t wordNum = ((offset & 3) + size + 3) / 4;

    [loop]
    for (uint32_t w = firstWord; w < wordNum; w += stride) {
        uint32_t word = (offset & ~3u) + w * 4;
        uint32_t wordBegin = max(word, offset);
        uint32_t byteNum = min(word + 4, end) - wordBegin;
        uint32_t i = wordBegin - offset;
        uint32_t data = 0;

        if (size > distance)
            i %= distance;

        if (i + byteNum <= distance) {
            uint32_t from = src + i;
            uint32_t shift = (from & 3) * 8;

            data = g_Output.Load(from & ~3u) >> shift;

            if (shift + byteNum * 8 > 32)
                data |= g_Output.Load((from & ~3u) + 4) << (32 - shift);
        } else {
            [loop]
            for (uint32_t n = 0; n < byteNum; n++) {
                data |= ReadByte(src + i) << (n * 8);
                i = i + 1 == distance ? 0 : i + 1;
            }
        }

        if (byteNum == 4)
            g_Output.Store(word, data);
        else {
            uint32_t unused;
            g_Output.InterlockedOr(word, (data & GetMask(byteNum * 8)) << ((wordBegin & 3) * 8), unused);
        }
    }
}

[numthreads(LANE_NUM, 1, 1)]
void main(uint32_t lane : SV_GroupIndex) {
    const uint32_t laneBit = 1u << lane;
    const uint32_t lanesBelow = laneBit - 1u;

    // Uniform
    TileDesc tile = (TileDesc)0;
    uint32_t state = STATE_TILE;
    uint32_t tileIndex = 0;
    uint32_t tileStepNum = 0;
    uint32_t inputOffset = 0;
    uint32_t outputOffset = 0;
    uint32_t tileOutputEnd = 0;
    uint32_t literalNum = 0;    // in the current block, including lengths
    uint32_t codeNum = 0;       // in the current block, including lengths and distances
    uint32_t position = 0;      // in a multi-step state
    uint32_t lastCodeLength = 0;
    uint32_t copyLanes = 0;     // read distances in this round
    uint32_t pendingLanes = 0;  // have not copied yet
    bool isLastBlock = false;
    bool isBlockEnd = false;    // only distances are left

    // Per lane
    BitStream stream = (BitStream)0;
    uint32_t bitNum = 0;
    uint32_t symbol = 0;
    uint32_t value = 0;
    uint32_t copyOffset = 0;
    uint32_t copySize = 0;
    uint32_t nextSymbolIndex = 0;
    uint32_t nextSymbolAdd = 0;

    if (lane < 2 * VOTE_NUM)
        g_Votes[lane] = 0;

    if (lane == 0)
        g_IsDone = 0;

    GroupMemoryBarrierWithGroupSync();

    [loop]
    for (uint32_t step = 0;; step++) {
        const uint32_t votes = (step & 1) * VOTE_NUM;
        uint32_t n = 0;

        //==============================================================================================================
        // Phase 1: read shared state, publish votes and values
        //==============================================================================================================

        bitNum = 0;

        if (state == STATE_TILE) {
            if (lane == 0)
                g_Status.InterlockedAdd(0, 1, g_Values[0]);
        } else if (state == STATE_BLOCK) {
            if (lane == 0) {
                uint32_t type = (stream.bits.x >> 1) & 3;
                bitNum = 3 + (type == 0 ? 16 : (type == 2 ? 14 : 0));
                g_Values[0] = stream.bits.x;
            }
        } else if (state == STATE_STORED) {
            if (lane < position) {
                bitNum = 8;
                WriteByte(outputOffset + lane, stream.bits.x & 0xFF);
            }
        } else if (state == STATE_LENGTHS_INIT) {
            // Code lengths are stored in this order: 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
            if (lane < 19) {
                n = (lane & 1) ? 7 - ((lane - 4) >> 1) : 8 + ((lane - 4) >> 1);
                n = lane < 4 ? (lane == 3 ? 0 : 16 + lane) : n;
                n = lane == 4 ? 8 : n;

                bitNum = lane < position ? 3 : 0;
                g_Values[n] = stream.bits.x & GetMask(bitNum);
            }
        } else if (state == STATE_LENGTHS) {
            symbol = DecodeSymbol(stream.bits.x, 0, bitNum);

            uint32_t extraBitNum = symbol < 16 ? 0 : (symbol == 16 ? 2 : (symbol == 17 ? 3 : 7));
            uint32_t minNum = symbol < 16 ? 1 : (symbol == 18 ? 11 : 3);

            value = minNum + ((stream.bits.x >> bitNum) & GetMask(extraBitNum));
            bitNum += extraBitNum;
            g_Values[lane] = (value << 16) | (symbol < 16 ? symbol : 0);

            if (symbol != 16)
                InterlockedOr(g_Votes[votes + VOTE_A], laneBit);
        } else if (state == STATE_SYMBOLS_INIT) {
            if (position == 0) {
                // Canonical codes: shorter codes go first
                uint32_t table = lane & 16;
                uint32_t firstCode = 0;
                uint32_t firstSymbol = table ? MAX_LITERAL_NUM : 0;

                [loop]
                for (n = 1; n < (lane & 15); n++) {
                    uint32_t num = g_CodeNums[table + n];
                    firstCode += num << (32 - n);
                    firstSymbol += num;
                }

                bool isUnused = firstCode == 0 && firstSymbol != (table ? MAX_LITERAL_NUM : 0);
                g_FirstCodes[lane] = isUnused ? 0xFFFFFFFF : firstCode;
                g_FirstSymbols[lane] = firstSymbol;
                g_NextSymbols[lane] = firstSymbol;
            } else if (nextSymbolAdd != 0)
                g_NextSymbols[nextSymbolIndex] += nextSymbolAdd;

            // 9 steps for literals and lengths, 1 for distances
            uint32_t codeLength = 0;
            if (position < MAX_LITERAL_NUM) {
                if (position + lane < literalNum)
                    codeLength = GetCodeLength(position + lane);
            } else {
                codeLength = GetCodeLength(literalNum + lane);
                codeLength += codeLength ? 16 : 0;
            }

            nextSymbolIndex = codeLength;
            g_Values[lane] = codeLength;
        } else if (state == STATE_SYMBOLS) {
            bool isCopy = (copyLanes & laneBit) != 0;

            if (isCopy || !isBlockEnd) {
                symbol = DecodeSymbol(stream.bits.x, isCopy ? 16 : 0, bitNum);

                uint32_t extraBitNum = 0;
                if (isCopy) {
                    // Distance
                    value = 1 + symbol;

                    if (symbol >= 4) {
                        extraBitNum = (symbol >> 1) - 1;
                        value = 1 + ((2 + (symbol & 1)) << extraBitNum);
                    }
                } else if (symbol > END_OF_BLOCK) {
                    // Length
                    n = symbol - END_OF_BLOCK - 1;
                    value = 3 + n;

                    if (n >= 28) {
                        extraBitNum = 16;
                        value = 3;
                    } else if (n >= 8) {
                        extraBitNum = (n >> 2) - 1;
                        value = 3 + ((4 + (n & 3)) << extraBitNum);
                    }

                    InterlockedOr(g_Votes[votes + VOTE_B], laneBit);
                } else if (symbol == END_OF_BLOCK)
                    InterlockedOr(g_Votes[votes + VOTE_C], laneBit);
                else
                    InterlockedOr(g_Votes[votes + VOTE_A], laneBit);

                value += (stream.bits.x >> bitNum) & GetMask(extraBitNum);
                bitNum += extraBitNum;
                g_Values[lane] = value;
            }
        } else if (state == STATE_COPY) {
            // A copy can start if it doesn't read the output of the unfinished ones, i.e. the first one always can
            uint32_t first = firstbitlow(pendingLanes);
            uint32_t firstOffset = g_CopyOffsets[first];
            bool isLong = g_CopySizes[first] > LONG_COPY_SIZE;
            bool isReady = lane == first || (copySize <= LONG_COPY_SIZE && copyOffset - value + min(value, copySize) <= firstOffset);
            isReady = isReady && (pendingLanes & laneBit) != 0;

            if (isLong || isReady) {
                uint32_t offset = isLong ? firstOffset : copyOffset;
                uint32_t distance = isLong ? g_CopyDistances[first] : value;
                uint32_t size = isLong ? g_CopySizes[first] : copySize;

                CopyMatch(offset, distance, size, isLong ? lane : 0, isLong ? LANE_NUM : 1);
            }

            if (isLong ? lane == first : isReady)
                InterlockedOr(g_Votes[votes + VOTE_A], laneBit);
        }

        if (stream.bitNum - bitNum < 32 && bitNum != 0)
            InterlockedOr(g_Votes[votes + VOTE_REFILL], laneBit);

        // FXC accepts leaving the loop only if there is a barrier after reading a shared value
        bool isDone = g_IsDone != 0;

        GroupMemoryBarrierWithGroupSync();

        if (isDone)
            break;

        //==============================================================================================================
        // Phase 2: read votes and values, update shared state
        //==============================================================================================================

        uint32_t readLanes = ALL_LANES; // lanes which really read bits
        uint32_t voteA = g_Votes[votes + VOTE_A];
        bool isBlockDone = false;
        bool isCorrupted = false;

        if (state == STATE_TILE) {
            tileIndex = g_Values[0];

            if (tileIndex < g_Constants.tileNum) {
                uint4 desc = g_Input.Load4(g_Constants.tileDescOffset + tileIndex * TILE_DESC_SIZE);
                tile.inputOffset = desc.x;
                tile.inputSize = desc.y;
                tile.outputOffset = desc.z;
                tile.outputSize = desc.w;
                tileOutputEnd = desc.z + desc.w; // Keep separate from "outputOffset" to avoid false corruption on Intel (32.0.101.7092)

                stream.bits = uint2(g_Input.Load(tile.inputOffset + lane * 4), 0);
                stream.bitNum = 32;

                inputOffset = tile.inputOffset + LANE_NUM * 4;
                outputOffset = tile.outputOffset;
                tileStepNum = 0;

                // Bytes are written using "InterlockedOr"
                [loop]
                for (n = lane * 4; n < tile.outputSize; n += LANE_NUM * 4)
                    g_Output.Store(tile.outputOffset + n, 0);

                state = STATE_BLOCK;
            } else
                state = STATE_DONE;
        } else if (state == STATE_BLOCK) {
            uint32_t header = g_Values[0];
            uint32_t type = (header >> 1) & 3;

            isLastBlock = (header & 1) != 0;
            isBlockEnd = false;
            copyLanes = 0;

            if (type == 0) {
                state = STATE_STORED;
                position = (header >> 3) & 0xFFFF;
                isBlockDone = position == 0;
                isCorrupted = position > tileOutputEnd - outputOffset;
            } else if (type == 1) {
                // Fixed codes: 144 x 8 bits, 112 x 9 bits, 24 x 7 bits, 8 x 8 bits, then 32 x 5 bits for distances
                g_CodeLengths[lane] = lane < 18 ? 0x88888888 : 0x99999999;
                g_CodeLengths[LANE_NUM + lane] = lane < 3 ? 0x77777777 : (lane == 3 ? 0x88888888 : 0x55555555);
                g_CodeNums[lane] = lane == 7 ? 24 : (lane == 8 ? 152 : (lane == 9 ? 112 : (lane == 16 + 5 ? 32 : 0)));

                state = STATE_SYMBOLS_INIT;
                position = 0;
                literalNum = MAX_LITERAL_NUM;
            } else if (type == 2) {
                g_CodeLengths[lane] = 0;
                g_CodeLengths[LANE_NUM + lane] = 0;
                g_CodeNums[lane] = 0;

                state = STATE_LENGTHS_INIT;
                literalNum = 257 + ((header >> 3) & 31);
                codeNum = literalNum + 1 + ((header >> 8) & 31);
                position = 4 + ((header >> 13) & 15);
            } else
                isCorrupted = true;
        } else if (state == STATE_STORED) {
            n = min(position, LANE_NUM);
            outputOffset += n;
            position -= n;
            isBlockDone = position == 0;
        } else if (state == STATE_LENGTHS_INIT) {
            uint32_t codeLength = lane < 19 ? g_Values[lane] : 0;
            uint32_t firstCode = 0;
            uint32_t firstSymbol = 0;
            uint32_t index = 0;

            [loop]
            for (n = 0; n < 19; n++) {
                uint32_t otherLength = g_Values[n];
                if (otherLength != 0) {
                    if (otherLength < lane) {
                        firstCode += 1u << (32 - otherLength);
                        firstSymbol++;
                    }

                    if (otherLength < codeLength || (otherLength == codeLength && n < lane))
                        index++;
                }
            }

            if (lane < 16) {
                g_FirstCodes[lane] = (firstCode == 0 && firstSymbol != 0) ? 0xFFFFFFFF : firstCode;
                g_FirstSymbols[lane] = firstSymbol;
            }

            if (codeLength != 0)
                g_Symbols[index] = lane;

            state = STATE_LENGTHS;
            position = 0;
            lastCodeLength = 0;
        } else if (state == STATE_LENGTHS) {
            uint32_t offset = position;
            uint32_t laneNum = 0;

            [loop]
            for (n = 0; n < LANE_NUM; n++) {
                if (n == lane)
                    offset = position;

                if (position < codeNum) {
                    position += g_Values[n] >> 16;
                    laneNum++;
                }
            }

            readLanes = laneNum == LANE_NUM ? ALL_LANES : GetMask(laneNum);

            if (lane < laneNum) {
                n = voteA & (lanesBelow | laneBit);
                uint32_t codeLength = n ? (g_Values[GetTopBit(n)] & 0xF) : lastCodeLength;

                if (codeLength != 0) { // implies "value <= 6"
                    uint32_t num = clamp((int)literalNum - (int)offset, 0, (int)value);
                    if (num != 0)
                        InterlockedAdd(g_CodeNums[codeLength], num);
                    if (num != value)
                        InterlockedAdd(g_CodeNums[16 + codeLength], value - num);

                    SetCodeLengths(offset, value, codeLength);
                }
            }

            lastCodeLength = voteA ? (g_Values[GetTopBit(voteA)] & 0xF) : lastCodeLength;

            if (position >= codeNum) {
                state = STATE_SYMBOLS_INIT;
                isCorrupted = position != codeNum;
                position = 0;
            }
        } else if (state == STATE_SYMBOLS_INIT) {
            nextSymbolAdd = 0;

            if (nextSymbolIndex != 0) {
                uint32_t index = 0;
                uint32_t num = 0;

                [loop]
                for (n = 0; n < LANE_NUM; n++) {
                    if (g_Values[n] == nextSymbolIndex) {
                        index += n < lane ? 1 : 0;
                        num++;
                    }
                }

                uint32_t dst = g_NextSymbols[nextSymbolIndex] + index;
                if (dst < MAX_SYMBOL_NUM)
                    g_Symbols[dst] = position < MAX_LITERAL_NUM ? position + lane : lane;

                // The first lane adds in the next step
                nextSymbolAdd = index == 0 ? num : 0;
            }

            position += LANE_NUM;
            state = position > MAX_LITERAL_NUM ? STATE_SYMBOLS : STATE_SYMBOLS_INIT;
        } else if (state == STATE_SYMBOLS) {
            uint32_t endLanes = g_Votes[votes + VOTE_C];
            uint32_t validLanes = ALL_LANES;
            if (endLanes != 0)
                validLanes = (2u << firstbitlow(endLanes)) - 1u;

            uint32_t literalLanes = voteA & validLanes;
            uint32_t lengthLanes = g_Votes[votes + VOTE_B] & validLanes;
            uint32_t offset = outputOffset + countbits(literalLanes & lanesBelow);
            uint32_t size = countbits(literalLanes);

            [loop]
            for (n = lengthLanes; n != 0; n &= n - 1) {
                uint32_t otherLane = firstbitlow(n);
                uint32_t otherSize = g_Values[otherLane];
                offset += otherLane < lane ? otherSize : 0;
                size += otherSize;
            }

            readLanes = copyLanes | validLanes;
            isCorrupted = size > tileOutputEnd - outputOffset;

            if ((literalLanes & laneBit) && !isCorrupted)
                WriteByte(offset, symbol);

            if (copyLanes & laneBit) {
                // Prevent reading before the tile
                value = min(value, copyOffset - tile.outputOffset);

                g_CopyOffsets[lane] = copyOffset;
                g_CopyDistances[lane] = value;
                g_CopySizes[lane] = value ? copySize : 0;
                copySize = value ? copySize : 0;
            }

            // The distance is in the next round, "copyOffset" and "copySize" are used only in the current one
            nextSymbolIndex = offset;
            nextSymbolAdd = (lengthLanes & laneBit) ? value : 0;

            pendingLanes = copyLanes;
            copyLanes = lengthLanes;
            outputOffset += size;
            isBlockDone = isBlockEnd || (endLanes != 0 && lengthLanes == 0);
            isBlockEnd = isBlockEnd || endLanes != 0;

            if (pendingLanes != 0 && !isCorrupted)
                state = STATE_COPY;
            else {
                copyOffset = nextSymbolIndex;
                copySize = nextSymbolAdd;
            }
        } else if (state == STATE_COPY) {
            pendingLanes &= ~voteA;

            if (pendingLanes == 0) {
                state = STATE_SYMBOLS;
                isBlockDone = isBlockEnd && copyLanes == 0;
                copyOffset = nextSymbolIndex;
                copySize = nextSymbolAdd;
            }
        }

        // Read more bits
        if (state != STATE_DONE) {
            uint32_t refillLanes = g_Votes[votes + VOTE_REFILL] & readLanes;

            if (readLanes & laneBit) {
                SkipBits(stream, bitNum);

                if (refillLanes & laneBit)
                    AddBits(stream, g_Input.Load(inputOffset + countbits(refillLanes & lanesBelow) * 4));
            }

            inputOffset += countbits(refillLanes) * 4;
            tileStepNum++;

            isCorrupted = isCorrupted || tileStepNum > g_Constants.tileStepMaxNum;
            isCorrupted = isCorrupted || outputOffset > tileOutputEnd;
            isCorrupted = isCorrupted || inputOffset > tile.inputOffset + tile.inputSize + LANE_NUM * 4;
        }

        // Next block or tile
        if (isBlockDone && state != STATE_COPY) {
            state = isLastBlock ? STATE_TILE : STATE_BLOCK;
            isCorrupted = isCorrupted || (isLastBlock && outputOffset != tileOutputEnd);
        }

        if (isCorrupted) {
            if (lane == 0) {
                uint32_t unused;
                g_Status.InterlockedOr(4 + (tileIndex >> 5) * 4, 1u << (tileIndex & 31), unused);
            }

            state = STATE_TILE;
        }

        if (lane == 0 && state == STATE_DONE)
            g_IsDone = 1;

        // Clear votes for the next step
        if (lane < VOTE_NUM)
            g_Votes[(VOTE_NUM - votes) + lane] = 0;

        AllMemoryBarrierWithGroupSync();
    }
}
