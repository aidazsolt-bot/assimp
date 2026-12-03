/*
---------------------------------------------------------------------------
Open Asset Import Library (assimp)
---------------------------------------------------------------------------

Copyright (c) 2006-2026, assimp team

All rights reserved.

Redistribution and use of this software in source and binary forms,
with or without modification, are permitted provided that the following
conditions are met:

* Redistributions of source code must retain the above
  copyright notice, this list of conditions and the
  following disclaimer.

* Redistributions in binary form must reproduce the above
  copyright notice, this list of conditions and the
  following disclaimer in the documentation and/or other
  materials provided with the distribution.

* Neither the name of the assimp team, nor the names of its
  contributors may be used to endorse or promote products
  derived from this software without specific prior
  written permission of the assimp team.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
"AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
---------------------------------------------------------------------------
*/

/** @file ZTLImporter.cpp
 *  Experimental ZBrush Tool (.ztl) importer.
 */

#ifndef ASSIMP_BUILD_NO_ZTL_IMPORTER

#include "ZTLImporter.h"

#include <assimp/ByteSwapper.h>
#include <assimp/importerdesc.h>
#include <assimp/material.h>
#include <assimp/mesh.h>
#include <assimp/metadata.h>
#include <assimp/scene.h>
#include <assimp/DefaultLogger.hpp>
#include <assimp/IOSystem.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <memory>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace Assimp {
namespace {

/** Portable needle search (MinGW has no memmem despite __GNUC__). */
static const void *ZtlMemMem(const void *haystack, size_t hayLen, const void *needle, size_t needleLen) {
    if (haystack == nullptr || needle == nullptr || needleLen == 0 || hayLen < needleLen) {
        return nullptr;
    }
    const char *h = static_cast<const char *>(haystack);
    const char *n = static_cast<const char *>(needle);
    for (size_t i = 0; i + needleLen <= hayLen; ++i) {
        if (std::memcmp(h + i, n, needleLen) == 0) {
            return h + i;
        }
    }
    return nullptr;
}

// File magic observed on ZBrush 4.x tools (ASCII, null-padded copyright follows).
static constexpr char kMagic[] = "ZBrush File";
static constexpr size_t kMagicLen = sizeof(kMagic) - 1;

// Little-endian block framing (community RE notes; see JensRestemeier/zbrformat).
static constexpr uint32_t kBlockStart = 0x00018003u;
static constexpr uint32_t kBlockEnd = 0x00008803u;

// Mesh wrapper / codec tags seen around duplicated element-count markers.
//
// ZBrush version notes (tool .ztl observed on disk; proprietary, reverse-engineered):
//   ZBrush 4.0  (header "4.0")  : outer tag 3, nested codec tag **5**
//   ZBrush 4.x R3+ (e.g. "4.31"): outer tag 3, nested codec tag **6**
//   Some later / alternate tools : outer tag 4, nested codec tag 6 (OxyBrush path)
// Outer payload and codec header after the nested START are the same for tags 5 and 6.
static constexpr uint16_t kTagMeshOuterA = 3;
static constexpr uint16_t kTagMeshOuterB = 4;
static constexpr uint16_t kTagMeshCodecZBrush40 = 5; ///< ZBrush 4.0 nested PackBits array
static constexpr uint16_t kTagMeshCodecZBrush4x = 6; ///< ZBrush 4.x R3+ nested PackBits array
static constexpr uint16_t kTagNameA = 0x000c;
static constexpr uint16_t kTagNameB = 0x000e;

static constexpr uint32_t kFaceSentinel = 0xffffffffu;
static constexpr size_t kMaxRleOutput = 512ull * 1024ull * 1024ull;
static constexpr uint32_t kFixedPointDiv = 1048576u; // 2^20
// ZBrush tool transform marker: two consecutive 0x00008803 tags, then scale xyz + translation xyz.
static constexpr char kTransformSig[8] = { '\x03', '\x88', '\x00', '\x00', '\x03', '\x88', '\x00', '\x00' };

static constexpr aiImporterDesc desc = {
    "ZBrush Tool (ZTL) Importer",
    "",
    "",
    "Experimental: proprietary format; PackBits + planar-unshuffle geometry decode.",
    aiImporterFlags_SupportBinaryFlavour | aiImporterFlags_LimitedSupport | aiImporterFlags_Experimental,
    0,
    0,
    0,
    0,
    "ztl"
};

static uint32_t ReadU32LE(const char *p) {
    uint32_t v = 0;
    std::memcpy(&v, p, 4);
    AI_SWAP4(v);
    return v;
}

static uint16_t ReadU16LE(const char *p) {
    uint16_t v = 0;
    std::memcpy(&v, p, 2);
    AI_SWAP2(v);
    return v;
}

static float ReadF32LE(const char *p) {
    const uint32_t bits = ReadU32LE(p);
    float v = 0.f;
    std::memcpy(&v, &bits, 4);
    return v;
}

static int32_t ReadI32LE(const char *p) {
    const uint32_t bits = ReadU32LE(p);
    int32_t v = 0;
    std::memcpy(&v, &bits, 4);
    return v;
}

static std::string ReadCString(const char *begin, const char *end) {
    const char *p = begin;
    while (p < end && *p != '\0') {
        ++p;
    }
    return std::string(begin, p);
}

static bool RecordLooksValid(const char *buffer, size_t length, size_t offset, uint32_t recordSize) {
    if (offset + 10 > length || recordSize < 14) {
        return false;
    }
    if (offset + static_cast<size_t>(recordSize) > length) {
        return false;
    }
    if (ReadU32LE(buffer + offset) != kBlockStart) {
        return false;
    }
    const size_t endOff = offset + static_cast<size_t>(recordSize) - 4;
    return ReadU32LE(buffer + endOff) == kBlockEnd;
}

static bool IsMeshOuterTag(uint16_t tag) {
    return tag == kTagMeshOuterA || tag == kTagMeshOuterB;
}

static bool IsMeshCodecTag(uint16_t tag) {
    return tag == kTagMeshCodecZBrush40 || tag == kTagMeshCodecZBrush4x;
}

/** Bytes to skip at the start of each chunk before PackBits payload. */
static uint32_t CodecChunkHeaderSkip(uint16_t codecTag) {
    // ZBrush 4.0 (tag 5): PackBits starts at byte 0 of the chunk.
    // ZBrush 4.x R3+ (tag 6): 4-byte opaque prefix then PackBits (OxyBrush path).
    return codecTag == kTagMeshCodecZBrush40 ? 0u : 4u;
}

/** Find next little-endian START marker (0x00018003) at or after offset. */
static size_t FindNextBlockStart(const char *buffer, size_t length, size_t offset) {
    static const char kPat[4] = { '\x03', '\x80', '\x01', '\x00' };
    if (offset >= length || length < 4) {
        return length;
    }
    const void *hit = ZtlMemMem(buffer + offset, length - offset, kPat, 4);
    if (hit == nullptr) {
        return length;
    }
    return static_cast<size_t>(static_cast<const char *>(hit) - buffer);
}

/** PackBits-style RLE used by ZBrush coded arrays. */
static bool RleDecompress(const char *data, size_t length, std::vector<char> &out) {
    out.clear();
    size_t i = 0;
    while (i < length) {
        const unsigned cmd = static_cast<unsigned char>(data[i++]);
        if (cmd >= 128u) {
            const size_t runLen = 256u - cmd;
            if (i + runLen > length) {
                const size_t avail = length - i;
                if (out.size() + avail > kMaxRleOutput) {
                    return false;
                }
                out.insert(out.end(), data + i, data + i + avail);
                break;
            }
            if (out.size() + runLen > kMaxRleOutput) {
                return false;
            }
            out.insert(out.end(), data + i, data + i + runLen);
            i += runLen;
        } else if (cmd > 0u) {
            if (i >= length) {
                break;
            }
            const char val = data[i++];
            if (out.size() + cmd > kMaxRleOutput) {
                return false;
            }
            out.insert(out.end(), static_cast<size_t>(cmd), val);
        }
    }
    return true;
}

/** Inverse of ZBrush planar byte transpose for 32-bit lanes. */
static void UnshufflePlanar(const char *buf, size_t bytes, std::vector<char> &out) {
    const size_t m = bytes / 4;
    out.assign(m * 4, 0);
    if (m == 0) {
        return;
    }
    const char *p0 = buf;
    const char *p1 = buf + m;
    const char *p2 = buf + 2 * m;
    const char *p3 = buf + 3 * m;
    for (size_t i = 0; i < m; ++i) {
        out[i * 4 + 0] = p0[i];
        out[i * 4 + 1] = p1[i];
        out[i * 4 + 2] = p2[i];
        out[i * 4 + 3] = p3[i];
    }
}

static bool LooksLikeFloatSample(const std::vector<char> &plane, size_t count) {
    const size_t n = std::min<size_t>(count, 20);
    for (size_t i = 0; i < n; ++i) {
        const float f = ReadF32LE(plane.data() + i * 4);
        if (!std::isfinite(f) || std::fabs(f) >= 1.0e6f) {
            return false;
        }
    }
    return n > 0;
}

struct NameMarker {
    size_t offset = 0;
    std::string name;
};

static std::vector<NameMarker> ScanNameMarkers(const char *buffer, size_t length) {
    std::vector<NameMarker> names;
    for (size_t i = 0; i + 10 <= length;) {
        i = FindNextBlockStart(buffer, length, i);
        if (i + 10 > length) {
            break;
        }
        const uint16_t tag = ReadU16LE(buffer + i + 4);
        const uint32_t recordSize = ReadU32LE(buffer + i + 6);
        if ((tag == kTagNameA || tag == kTagNameB) && recordSize >= 14 && recordSize < 100 &&
                RecordLooksValid(buffer, length, i, recordSize)) {
            size_t begin = i + 10;
            size_t end = i + static_cast<size_t>(recordSize) - 4;
            if (begin + 2 <= end && buffer[begin] == 0 && buffer[begin + 1] == 0) {
                begin += 2;
            }
            std::string raw = ReadCString(buffer + begin, buffer + end);
            while (!raw.empty() && (static_cast<unsigned char>(raw.back()) < 0x20 ||
                                           static_cast<unsigned char>(raw.back()) > 0x7e)) {
                raw.pop_back();
            }
            if (raw.size() >= 2 && raw != "Image" && raw.rfind("ZLights", 0) != 0 && raw.rfind("Material", 0) != 0 &&
                    raw.find(".psd") == std::string::npos) {
                std::string stem = raw;
                const size_t slash = stem.find_last_of("/\\");
                if (slash != std::string::npos) {
                    stem = stem.substr(slash + 1);
                }
                if (stem.size() >= 2) {
                    NameMarker nm;
                    nm.offset = i;
                    nm.name = stem;
                    names.push_back(nm);
                }
            }
        }
        i += 4;
    }
    return names;
}

static std::string NameForOffset(const std::vector<NameMarker> &names, size_t offset, size_t index) {
    std::string best;
    for (const NameMarker &nm : names) {
        if (nm.offset <= offset) {
            best = nm.name;
        } else {
            break;
        }
    }
    if (best.empty()) {
        std::ostringstream oss;
        oss << "ZTL_SubTool_" << index;
        return oss.str();
    }
    return best;
}

} // namespace

// ------------------------------------------------------------------------------------------------
ZTLImporter::ZTLImporter() = default;

// ------------------------------------------------------------------------------------------------
ZTLImporter::~ZTLImporter() = default;

// ------------------------------------------------------------------------------------------------
bool ZTLImporter::LooksLikeZTL(const char *buffer, size_t length) {
    if (buffer == nullptr || length < kMagicLen) {
        return false;
    }
    return std::memcmp(buffer, kMagic, kMagicLen) == 0;
}

// ------------------------------------------------------------------------------------------------
bool ZTLImporter::CanRead(const std::string &pFile, IOSystem *pIOHandler, bool /*checkSig*/) const {
    if (pIOHandler == nullptr) {
        return false;
    }
    std::unique_ptr<IOStream> stream(pIOHandler->Open(pFile, "rb"));
    if (!stream) {
        return false;
    }
    char head[64] = {};
    const size_t read = stream->Read(head, 1, sizeof(head));
    return LooksLikeZTL(head, read);
}

// ------------------------------------------------------------------------------------------------
const aiImporterDesc *ZTLImporter::GetInfo() const {
    return &desc;
}

// ------------------------------------------------------------------------------------------------
ZTLImporter::HeaderInfo ZTLImporter::ParseHeader(const char *buffer, size_t length) {
    HeaderInfo info;
    if (!LooksLikeZTL(buffer, length)) {
        throw DeadlyImportError("ZTL: missing 'ZBrush File' magic");
    }

    const char *const end = buffer + length;
    info.copyright = ReadCString(buffer, end);

    // After the copyright C-string there is a short opaque prefix, then the
    // reversed extension marker "LTZ" and a version string such as "4.31".
    const char *ltz = nullptr;
    for (const char *p = buffer + info.copyright.size(); p + 3 < end; ++p) {
        if (p[0] == 'L' && p[1] == 'T' && p[2] == 'Z') {
            ltz = p;
            break;
        }
        if (static_cast<size_t>(p - buffer) > 256) {
            break;
        }
    }
    if (ltz != nullptr && ltz + 4 < end) {
        // Prefer a dotted version like "4.0" / "4.31" within a short window after LTZ.
        // Some 4.0 files embed a lone "4" before the real "4.0" string.
        const char *windowEnd = ltz + 32;
        if (windowEnd > end) {
            windowEnd = end;
        }
        for (const char *ver = ltz + 4; ver + 2 < windowEnd; ++ver) {
            if (ver[0] < '0' || ver[0] > '9') {
                continue;
            }
            const char *p = ver + 1;
            bool dotted = false;
            while (p < windowEnd && ((*p >= '0' && *p <= '9') || *p == '.')) {
                if (*p == '.') {
                    dotted = true;
                }
                ++p;
            }
            if (dotted && p > ver + 2) {
                info.version.assign(ver, p);
                break;
            }
        }
        if (info.version.empty()) {
            const char *ver = ltz + 4;
            while (ver < windowEnd && (*ver < 0x20 || *ver > 0x7e)) {
                ++ver;
            }
            if (ver < windowEnd && *ver >= '0' && *ver <= '9') {
                info.version = ReadCString(ver, end);
            }
        }
    }

    for (size_t i = 0; i + 4 <= length; ++i) {
        if (ReadU32LE(buffer + i) == kBlockStart) {
            info.dataOffset = i;
            break;
        }
        if (i > 512) {
            break;
        }
    }
    return info;
}

// ------------------------------------------------------------------------------------------------
std::vector<ZTLImporter::BlockInfo> ZTLImporter::ScanBlocks(const char *buffer, size_t length, size_t startOffset) {
    std::vector<BlockInfo> blocks;
    if (buffer == nullptr || startOffset >= length) {
        return blocks;
    }

    for (size_t i = startOffset; i + 10 <= length;) {
        i = FindNextBlockStart(buffer, length, i);
        if (i + 10 > length) {
            break;
        }
        BlockInfo b;
        b.offset = i;
        b.tag = ReadU16LE(buffer + i + 4);
        b.size = ReadU32LE(buffer + i + 6);
        blocks.push_back(b);
        i += 4;
        if (blocks.size() > 500000) {
            ASSIMP_LOG_WARN("ZTL: block scan capped (file may be corrupt)");
            break;
        }
    }
    return blocks;
}

// ------------------------------------------------------------------------------------------------
std::vector<ZTLImporter::CodedArray> ZTLImporter::FindCodedArrays(const char *buffer, size_t length) {
    std::vector<CodedArray> arrays;
    if (buffer == nullptr || length < 64) {
        return arrays;
    }

    // Outer layout (tags 3 or 4) - same for ZBrush 4.0 and 4.x R3+:
    //   START tag recordLen
    //     u32 unknownA (often 1024)
    //     u32 strideBytes          // 12=xyz, 16=face, 8=uv, 4=polygroup
    //     u8  1
    //     u32 N
    //     u32 N                    // duplicated element count
    //     u8  1
    //     START tag=5 (ZBrush 4.0) or tag=6 (ZBrush 4.x R3+)
    //       u32 N*stride           // claimed uncompressed bytes
    //       u16 stride
    //       u16 stride
    //       u32 1
    //       u32 unknown (often 131064)
    //       u32 numChunks
    //       u32 chunkSizes[numChunks]
    //       chunk payloads:
    //         tag5: PackBits immediately
    //         tag6: 4-byte prefix + PackBits
    //       END
    //     END
    for (size_t i = 0; i + 48 < length;) {
        i = FindNextBlockStart(buffer, length, i);
        if (i + 48 >= length) {
            break;
        }
        const uint16_t tag = ReadU16LE(buffer + i + 4);
        const uint32_t recordSize = ReadU32LE(buffer + i + 6);
        if (!IsMeshOuterTag(tag) || !RecordLooksValid(buffer, length, i, recordSize)) {
            i += 4;
            continue;
        }

        const size_t payload = i + 10;
        if (payload + 18 > length) {
            i += 4;
            continue;
        }
        const uint32_t strideField = ReadU32LE(buffer + payload + 4);
        const uint8_t fieldOne = static_cast<uint8_t>(buffer[payload + 8]);
        const uint32_t n0 = ReadU32LE(buffer + payload + 9);
        const uint32_t n1 = ReadU32LE(buffer + payload + 13);
        const uint8_t sep = static_cast<uint8_t>(buffer[payload + 17]);
        if (fieldOne != 1 || sep != 1 || n0 == 0 || n0 != n1 || n0 > 50000000u) {
            i += 4;
            continue;
        }
        if (strideField != 4 && strideField != 8 && strideField != 12 && strideField != 16) {
            i += 4;
            continue;
        }

        const size_t afterCounts = payload + 18;
        if (afterCounts + 30 > length || ReadU32LE(buffer + afterCounts) != kBlockStart) {
            i += 4;
            continue;
        }
        const uint16_t innerTag = ReadU16LE(buffer + afterCounts + 4);
        const uint32_t innerSize = ReadU32LE(buffer + afterCounts + 6);
        if (!IsMeshCodecTag(innerTag) || !RecordLooksValid(buffer, length, afterCounts, innerSize)) {
            i += 4;
            continue;
        }

        const size_t innerPayload = afterCounts + 10;
        const uint32_t uncompressed = ReadU32LE(buffer + innerPayload);
        const uint16_t elem = ReadU16LE(buffer + innerPayload + 4);
        const uint16_t stride = ReadU16LE(buffer + innerPayload + 6);
        const uint32_t flag = ReadU32LE(buffer + innerPayload + 8);
        const uint64_t expect = static_cast<uint64_t>(n0) * static_cast<uint64_t>(strideField);
        if (uncompressed != expect || elem != strideField || stride != strideField || flag != 1) {
            i += 4;
            continue;
        }

        const uint32_t numChunks = ReadU32LE(buffer + innerPayload + 16);
        if (numChunks > 100000) {
            i += 4;
            continue;
        }
        const size_t chunkSizesOffset = innerPayload + 20;
        if (chunkSizesOffset + static_cast<size_t>(numChunks) * 4 > length) {
            i += 4;
            continue;
        }

        CodedArray arr;
        arr.elementCount = n0;
        arr.strideBytes = strideField;
        arr.codecTag = innerTag;
        arr.chunkHeaderSkip = CodecChunkHeaderSkip(innerTag);
        arr.recordBytes = recordSize;
        arr.outerOffset = i;
        arr.innerOffset = afterCounts;
        arr.uncompressedBytes = uncompressed;
        arr.numChunks = numChunks;
        arr.chunkSizesOffset = chunkSizesOffset;
        arr.chunksDataOffset = chunkSizesOffset + static_cast<size_t>(numChunks) * 4;
        arrays.push_back(arr);

        i += static_cast<size_t>(recordSize);
    }
    return arrays;
}

// ------------------------------------------------------------------------------------------------
std::vector<ZTLImporter::MeshChunk> ZTLImporter::FindMeshChunks(const char *buffer, size_t length) {
    std::vector<MeshChunk> chunks;
    const std::vector<CodedArray> arrays = FindCodedArrays(buffer, length);
    for (const CodedArray &arr : arrays) {
        if (arr.strideBytes != 12) {
            continue;
        }
        MeshChunk chunk;
        chunk.vertexCount = arr.elementCount;
        chunk.outerOffset = arr.outerOffset;
        chunk.innerOffset = arr.innerOffset;
        chunk.uncompressedBytes = arr.uncompressedBytes;
        chunk.elementBytes = static_cast<uint16_t>(arr.strideBytes);
        chunk.strideBytes = static_cast<uint16_t>(arr.strideBytes);
        chunk.payloadOffset = arr.chunksDataOffset;
        const size_t innerEnd = arr.innerOffset + static_cast<size_t>(ReadU32LE(buffer + arr.innerOffset + 6)) - 4;
        chunk.payloadBytes = (chunk.payloadOffset < innerEnd) ? (innerEnd - chunk.payloadOffset) : 0;
        chunks.push_back(chunk);
    }
    return chunks;
}

// ------------------------------------------------------------------------------------------------
bool ZTLImporter::DecodeVertexArray(const char *buffer, size_t length, const CodedArray &array, std::vector<aiVector3D> &out) {
    out.clear();
    if (array.strideBytes != 12 || array.numChunks == 0) {
        return false;
    }

    std::vector<uint32_t> sizes(array.numChunks);
    for (uint32_t i = 0; i < array.numChunks; ++i) {
        sizes[i] = ReadU32LE(buffer + array.chunkSizesOffset + static_cast<size_t>(i) * 4);
    }

    out.reserve(array.elementCount);
    size_t cPos = array.chunksDataOffset;
    std::vector<char> decoded;
    std::vector<char> planeX, planeY, planeZ;

    for (uint32_t s : sizes) {
        if (s == 0 || cPos + s > length) {
            cPos += s;
            continue;
        }
        const uint32_t skip = array.chunkHeaderSkip;
        if (s <= skip || !RleDecompress(buffer + cPos + skip, s - skip, decoded)) {
            cPos += s;
            continue;
        }
        const size_t m = decoded.size() / 12;
        if (m == 0) {
            cPos += s;
            continue;
        }
        decoded.resize(m * 12);
        UnshufflePlanar(decoded.data(), 4 * m, planeX);
        UnshufflePlanar(decoded.data() + 4 * m, 4 * m, planeY);
        UnshufflePlanar(decoded.data() + 8 * m, 4 * m, planeZ);

        const bool asFloat = LooksLikeFloatSample(planeX, m);
        for (size_t i = 0; i < m; ++i) {
            aiVector3D v;
            if (asFloat) {
                v.x = ReadF32LE(planeX.data() + i * 4);
                v.y = ReadF32LE(planeY.data() + i * 4);
                v.z = ReadF32LE(planeZ.data() + i * 4);
            } else {
                v.x = static_cast<float>(ReadI32LE(planeX.data() + i * 4)) / static_cast<float>(kFixedPointDiv);
                v.y = static_cast<float>(ReadI32LE(planeY.data() + i * 4)) / static_cast<float>(kFixedPointDiv);
                v.z = static_cast<float>(ReadI32LE(planeZ.data() + i * 4)) / static_cast<float>(kFixedPointDiv);
            }
            out.push_back(v);
            if (out.size() >= array.elementCount) {
                break;
            }
        }
        cPos += s;
        if (out.size() >= array.elementCount) {
            break;
        }
    }

    if (out.size() > array.elementCount) {
        out.resize(array.elementCount);
    }
    return out.size() == array.elementCount;
}

// ------------------------------------------------------------------------------------------------
bool ZTLImporter::DecodeFaceArray(const char *buffer, size_t length, const CodedArray &array, std::vector<uint32_t> &outQuads,
        uint32_t &outFaceCount) {
    outQuads.clear();
    outFaceCount = 0;
    if (array.strideBytes != 16 || array.numChunks == 0) {
        return false;
    }

    std::vector<uint32_t> sizes(array.numChunks);
    for (uint32_t i = 0; i < array.numChunks; ++i) {
        sizes[i] = ReadU32LE(buffer + array.chunkSizesOffset + static_cast<size_t>(i) * 4);
    }

    outQuads.reserve(static_cast<size_t>(array.elementCount) * 4);
    size_t cPos = array.chunksDataOffset;
    std::vector<char> decoded;
    std::vector<char> b0, b1, b2, b3;

    for (uint32_t s : sizes) {
        if (s == 0 || cPos + s > length) {
            cPos += s;
            continue;
        }
        const uint32_t skip = array.chunkHeaderSkip;
        if (s <= skip || !RleDecompress(buffer + cPos + skip, s - skip, decoded)) {
            cPos += s;
            continue;
        }
        const size_t m = decoded.size() / 16;
        if (m == 0) {
            cPos += s;
            continue;
        }
        decoded.resize(m * 16);
        UnshufflePlanar(decoded.data(), 4 * m, b0);
        UnshufflePlanar(decoded.data() + 4 * m, 4 * m, b1);
        UnshufflePlanar(decoded.data() + 8 * m, 4 * m, b2);
        UnshufflePlanar(decoded.data() + 12 * m, 4 * m, b3);

        // Reject non-index payloads (first samples must look like vertex indices).
        bool looksLikeFaces = true;
        const size_t probe = std::min<size_t>(m, 20);
        for (size_t i = 0; i < probe; ++i) {
            if (ReadU32LE(b0.data() + i * 4) >= 50000000u) {
                looksLikeFaces = false;
                break;
            }
        }
        if (!looksLikeFaces) {
            cPos += s;
            continue;
        }

        for (size_t i = 0; i < m; ++i) {
            outQuads.push_back(ReadU32LE(b0.data() + i * 4));
            outQuads.push_back(ReadU32LE(b1.data() + i * 4));
            outQuads.push_back(ReadU32LE(b2.data() + i * 4));
            outQuads.push_back(ReadU32LE(b3.data() + i * 4));
            if (outQuads.size() / 4 >= array.elementCount) {
                break;
            }
        }
        cPos += s;
        if (outQuads.size() / 4 >= array.elementCount) {
            break;
        }
    }

    outFaceCount = static_cast<uint32_t>(outQuads.size() / 4);
    if (outFaceCount > array.elementCount) {
        outFaceCount = array.elementCount;
        outQuads.resize(static_cast<size_t>(outFaceCount) * 4);
    }
    return outFaceCount == array.elementCount;
}

// ------------------------------------------------------------------------------------------------
std::vector<ZTLImporter::WorldTransform> ZTLImporter::FindWorldTransforms(const char *buffer, size_t length) {
    std::vector<WorldTransform> out;
    if (buffer == nullptr || length < 32) {
        return out;
    }
    for (size_t i = 0; i + 32 <= length;) {
        const void *hit = ZtlMemMem(buffer + i, length - i, kTransformSig, sizeof(kTransformSig));
        if (hit == nullptr) {
            break;
        }
        i = static_cast<size_t>(static_cast<const char *>(hit) - buffer);
        const size_t p = i + sizeof(kTransformSig);
        if (p + 24 > length) {
            break;
        }
        const float s0 = ReadF32LE(buffer + p);
        const float s1 = ReadF32LE(buffer + p + 4);
        const float s2 = ReadF32LE(buffer + p + 8);
        const float t0 = ReadF32LE(buffer + p + 12);
        const float t1 = ReadF32LE(buffer + p + 16);
        const float t2 = ReadF32LE(buffer + p + 20);
        if (std::fabs(s0 - s1) < 1.0e-6f && std::fabs(s1 - s2) < 1.0e-6f && s0 > 1.0e-5f && s0 < 10000.f &&
                std::fabs(s0 - 100.f) > 1.0e-4f) {
            WorldTransform tr;
            tr.offset = i;
            tr.invScale = 1.f / s0;
            tr.translation = aiVector3D(t0, t1, t2);
            out.push_back(tr);
        }
        i += 1;
    }
    return out;
}

// ------------------------------------------------------------------------------------------------
bool ZTLImporter::DecodeUvArray(const char *buffer, size_t length, const CodedArray &array, std::vector<aiVector3D> &out,
        bool &outValid) {
    out.clear();
    outValid = false;
    if (array.strideBytes != 8 || array.numChunks == 0) {
        return false;
    }

    std::vector<uint32_t> sizes(array.numChunks);
    for (uint32_t i = 0; i < array.numChunks; ++i) {
        sizes[i] = ReadU32LE(buffer + array.chunkSizesOffset + static_cast<size_t>(i) * 4);
    }

    out.reserve(array.elementCount);
    size_t cPos = array.chunksDataOffset;
    std::vector<char> decoded;
    std::vector<char> planeU, planeV;
    size_t domainOk = 0;
    size_t sampled = 0;
    bool sawFloatLayout = false;

    for (uint32_t s : sizes) {
        if (s == 0 || cPos + s > length) {
            cPos += s;
            continue;
        }
        const uint32_t skip = array.chunkHeaderSkip;
        if (s <= skip || !RleDecompress(buffer + cPos + skip, s - skip, decoded)) {
            cPos += s;
            continue;
        }
        const size_t m = decoded.size() / 8;
        if (m == 0) {
            cPos += s;
            continue;
        }
        decoded.resize(m * 8);
        UnshufflePlanar(decoded.data(), 4 * m, planeU);
        UnshufflePlanar(decoded.data() + 4 * m, 4 * m, planeV);

        const bool asFloat = LooksLikeFloatSample(planeU, m);
        sawFloatLayout = sawFloatLayout || asFloat;
        for (size_t i = 0; i < m; ++i) {
            aiVector3D uv(0.f, 0.f, 0.f);
            if (asFloat) {
                uv.x = ReadF32LE(planeU.data() + i * 4);
                uv.y = ReadF32LE(planeV.data() + i * 4);
            } else {
                uv.x = static_cast<float>(ReadI32LE(planeU.data() + i * 4)) / static_cast<float>(kFixedPointDiv);
                uv.y = static_cast<float>(ReadI32LE(planeV.data() + i * 4)) / static_cast<float>(kFixedPointDiv);
            }
            // Real UV sets cluster near [0,1] (with modest unwrap slack). Reject NaN /
            // sentinel fixed patterns (common when ZBrush Texture On is off).
            if (std::isfinite(uv.x) && std::isfinite(uv.y) && uv.x > -0.25f && uv.x < 1.25f && uv.y > -0.25f &&
                    uv.y < 1.25f) {
                ++domainOk;
            }
            ++sampled;
            out.push_back(uv);
            if (out.size() >= array.elementCount) {
                break;
            }
        }
        cPos += s;
        if (out.size() >= array.elementCount) {
            break;
        }
    }

    if (out.size() > array.elementCount) {
        out.resize(array.elementCount);
    }
    const bool complete = out.size() == array.elementCount && sampled > 0;
    outValid = complete && (domainOk * 4 >= sampled * 3);
    if (!outValid) {
        out.clear();
    }
    (void)sawFloatLayout;
    return complete;
}

// ------------------------------------------------------------------------------------------------
bool ZTLImporter::DecodePolygroupArray(const char *buffer, size_t length, const CodedArray &array, std::vector<uint32_t> &out) {
    out.clear();
    if (array.strideBytes != 4 || array.numChunks == 0) {
        return false;
    }

    std::vector<uint32_t> sizes(array.numChunks);
    for (uint32_t i = 0; i < array.numChunks; ++i) {
        sizes[i] = ReadU32LE(buffer + array.chunkSizesOffset + static_cast<size_t>(i) * 4);
    }

    out.reserve(array.elementCount);
    size_t cPos = array.chunksDataOffset;
    std::vector<char> decoded;
    std::vector<char> plane;

    for (uint32_t s : sizes) {
        if (s == 0 || cPos + s > length) {
            cPos += s;
            continue;
        }
        const uint32_t skip = array.chunkHeaderSkip;
        if (s <= skip || !RleDecompress(buffer + cPos + skip, s - skip, decoded)) {
            cPos += s;
            continue;
        }
        const size_t m = decoded.size() / 4;
        if (m == 0) {
            cPos += s;
            continue;
        }
        decoded.resize(m * 4);
        UnshufflePlanar(decoded.data(), 4 * m, plane);
        for (size_t i = 0; i < m; ++i) {
            out.push_back(ReadU32LE(plane.data() + i * 4));
            if (out.size() >= array.elementCount) {
                break;
            }
        }
        cPos += s;
        if (out.size() >= array.elementCount) {
            break;
        }
    }

    if (out.size() > array.elementCount) {
        out.resize(array.elementCount);
    }
    return out.size() == array.elementCount;
}

// ------------------------------------------------------------------------------------------------
std::vector<ZTLImporter::DecodedSubTool> ZTLImporter::BuildSubTools(const char *buffer, size_t length,
        const std::vector<CodedArray> &arrays) {
    // Geometry units are typed packets between consecutive face arrays (BLEND hull
    // walk analogue). 4.x Adaptive Skin window is typically:
    //   HD verts(12) -> UV(8, same N) -> optional cage verts(12) -> faces(16)
    //   -> optional polygroups(4, N == faceCount)
    // Face indices select the in-window vert hull with N == maxIndex+1 (else tightest
    // N >= need) — never a global proximity search across unrelated units.
    std::vector<DecodedSubTool> tools;
    const std::vector<NameMarker> names = ScanNameMarkers(buffer, length);
    const std::vector<WorldTransform> transforms = FindWorldTransforms(buffer, length);

    struct VertCache {
        std::vector<aiVector3D> verts;
        bool decoded = false;
    };
    std::unordered_map<size_t, VertCache> vertByOffset;

    size_t toolIndex = 0;
    size_t prevFaceIndex = static_cast<size_t>(-1);
    for (size_t fi = 0; fi < arrays.size(); ++fi) {
        const CodedArray &faceArr = arrays[fi];
        if (faceArr.strideBytes != 16) {
            continue;
        }

        // Unit window: coded arrays after the previous face packet and before this one.
        // 4.x Adaptive Skin layout in that window is typically:
        //   HD verts(12) + UV(8, same N) + optional cage verts(12) + faces(16)
        // Face indices address the HD hull (N == maxIndex+1), not the trailing cage.
        const size_t windowBegin = (prevFaceIndex == static_cast<size_t>(-1)) ? 0 : (prevFaceIndex + 1);
        prevFaceIndex = fi;

        std::vector<uint32_t> quads;
        uint32_t faceCount = 0;
        if (!DecodeFaceArray(buffer, length, faceArr, quads, faceCount) || faceCount == 0) {
            continue;
        }

        uint32_t maxIndex = 0;
        bool any = false;
        for (uint32_t idx : quads) {
            if (idx == kFaceSentinel) {
                continue;
            }
            any = true;
            if (idx > maxIndex) {
                maxIndex = idx;
            }
        }
        if (!any) {
            continue;
        }
        const uint32_t needVerts = maxIndex + 1;

        const CodedArray *vertArr = nullptr;
        const CodedArray *vertExact = nullptr;
        const CodedArray *vertGe = nullptr;
        for (size_t k = windowBegin; k < fi; ++k) {
            const CodedArray &a = arrays[k];
            if (a.strideBytes != 12) {
                continue;
            }
            if (a.elementCount == needVerts) {
                vertExact = &a; // last exact in-window (HD sits before optional cage)
            }
            if (a.elementCount >= needVerts) {
                if (vertGe == nullptr || a.elementCount < vertGe->elementCount ||
                        (a.elementCount == vertGe->elementCount && a.outerOffset > vertGe->outerOffset)) {
                    vertGe = &a;
                }
            }
        }
        vertArr = vertExact != nullptr ? vertExact : vertGe;
        if (vertArr == nullptr) {
            ASSIMP_LOG_WARN("ZTL: face array @", faceArr.outerOffset, " maxIndex+1=", needVerts,
                    " has no in-window vert hull — skip unit");
            continue;
        }

        const CodedArray *uvArr = nullptr;
        for (size_t k = windowBegin; k < fi; ++k) {
            const CodedArray &a = arrays[k];
            if (a.strideBytes == 8 && a.elementCount == vertArr->elementCount &&
                    a.outerOffset > vertArr->outerOffset) {
                uvArr = &a;
            }
        }

        VertCache &cache = vertByOffset[vertArr->outerOffset];
        if (!cache.decoded) {
            if (!DecodeVertexArray(buffer, length, *vertArr, cache.verts)) {
                continue;
            }
            cache.decoded = true;
        }
        if (cache.verts.size() < needVerts) {
            continue;
        }

        DecodedSubTool tool;
        {
            std::ostringstream name;
            name << NameForOffset(names, vertArr->outerOffset, toolIndex);
            name << "_" << toolIndex;
            tool.name = name.str();
        }
        // Bound hull is fully decoded from PackBits. Adaptive-Skin units often store a
        // long vert suffix past maxIndex — trim that suffix on emit only (indices stay valid).
        // Stats keep hullVertexCount so surplus% still reflects unread *suffix*, not "unparsed TLV".
        tool.hullVertexCount = static_cast<uint32_t>(cache.verts.size());
        tool.vertices = cache.verts;
        if (tool.vertices.size() > needVerts) {
            tool.vertices.resize(needVerts);
        }
        tool.faceIndices = std::move(quads);
        tool.faceCount = faceCount;
        tool.indexedVertexCount = needVerts;
        tool.vertexArrayOffset = vertArr->outerOffset;
        tool.faceArrayOffset = faceArr.outerOffset;

        if (uvArr != nullptr) {
            bool uvValid = false;
            std::vector<aiVector3D> uvs;
            if (DecodeUvArray(buffer, length, *uvArr, uvs, uvValid) && uvValid && uvs.size() >= needVerts) {
                tool.uvs.assign(uvs.begin(), uvs.begin() + static_cast<std::ptrdiff_t>(needVerts));
                tool.hasValidUVs = true;
                tool.uvArrayOffset = uvArr->outerOffset;
            }
        }

        // Polygroups: first stride-4 after faces with N == faceCount (same unit trailer).
        const CodedArray *pgArr = nullptr;
        for (size_t k = fi + 1; k < arrays.size(); ++k) {
            const CodedArray &next = arrays[k];
            if (next.strideBytes == 16 || next.strideBytes == 12) {
                break;
            }
            if (next.strideBytes == 4 && next.elementCount == faceCount) {
                pgArr = &next;
                break;
            }
        }
        if (pgArr != nullptr) {
            std::vector<uint32_t> groups;
            if (DecodePolygroupArray(buffer, length, *pgArr, groups)) {
                tool.polygroups = std::move(groups);
                tool.polygroupArrayOffset = pgArr->outerOffset;
            }
        }

        for (const WorldTransform &tr : transforms) {
            if (tr.offset + 0x20000 < vertArr->outerOffset) {
                continue;
            }
            if (tr.offset > faceArr.outerOffset + 0x20000) {
                break;
            }
            tool.hasTransform = true;
            tool.transformInvScale = tr.invScale;
            tool.transformTranslation = tr.translation;
        }
        if (tool.hasTransform) {
            const float s = tool.transformInvScale;
            const aiVector3D t = tool.transformTranslation;
            for (aiVector3D &v : tool.vertices) {
                v.x = (v.x - t.x) * s;
                v.y = (-v.y - t.y) * s;
                v.z = (-v.z - t.z) * s;
            }
        }

        tools.push_back(std::move(tool));
        ++toolIndex;
    }

    return tools;
}

// ------------------------------------------------------------------------------------------------
void ZTLImporter::InternReadFile(const std::string &pFile, aiScene *pScene, IOSystem *pIOHandler) {
    std::unique_ptr<IOStream> file(pIOHandler->Open(pFile, "rb"));
    if (!file) {
        throw DeadlyImportError("ZTL: failed to open file ", pFile);
    }

    const size_t fileSize = static_cast<size_t>(file->FileSize());
    if (fileSize < kMagicLen + 16) {
        throw DeadlyImportError("ZTL: file too small");
    }

    std::vector<char> buffer(fileSize);
    if (file->Read(buffer.data(), 1, fileSize) != fileSize) {
        throw DeadlyImportError("ZTL: failed to read file ", pFile);
    }

    const HeaderInfo header = ParseHeader(buffer.data(), buffer.size());
    // Full-file block scans are expensive (compressed payloads contain many false START
    // signatures). Prefer coded-array discovery + decode for geometry.
    const std::vector<CodedArray> arrays = FindCodedArrays(buffer.data(), buffer.size());
    std::vector<MeshChunk> meshChunks;
    meshChunks.reserve(arrays.size());
    for (const CodedArray &arr : arrays) {
        if (arr.strideBytes != 12) {
            continue;
        }
        MeshChunk chunk;
        chunk.vertexCount = arr.elementCount;
        chunk.outerOffset = arr.outerOffset;
        chunk.innerOffset = arr.innerOffset;
        chunk.uncompressedBytes = arr.uncompressedBytes;
        chunk.elementBytes = static_cast<uint16_t>(arr.strideBytes);
        chunk.strideBytes = static_cast<uint16_t>(arr.strideBytes);
        chunk.payloadOffset = arr.chunksDataOffset;
        const uint32_t innerSize = ReadU32LE(buffer.data() + arr.innerOffset + 6);
        const size_t innerEnd = arr.innerOffset + static_cast<size_t>(innerSize) - 4;
        chunk.payloadBytes = (chunk.payloadOffset < innerEnd) ? (innerEnd - chunk.payloadOffset) : 0;
        meshChunks.push_back(chunk);
    }
    const std::vector<DecodedSubTool> subtools = BuildSubTools(buffer.data(), buffer.size(), arrays);

    // Coverage stats (both counters are intentional Presence metrics, not "file unread"):
    // - codedDiscard%: TLV coded-array records found by FindCodedArrays but not bound into a
    //   SubTool (cage leftover when HD wins, rejected UV streams, HD clouds with no face unit).
    //   Those payloads are catalogued; PackBits is only decompressed for bound hulls.
    // - surplusVert%: within bound hulls, PackBits-decoded N minus maxIndex+1 (Adaptive-Skin
    //   suffix trimmed on emit). Faces still use the indexed prefix fully.
    uint64_t codedBytesTotal = 0;
    uint64_t codedBytesUsed = 0;
    uint64_t codedBytesUnused = 0;
    uint64_t codedUnusedCount = 0;
    uint64_t uvBytesTotal = 0;
    uint64_t uvBytesAccepted = 0;
    uint64_t vertElementsStored = 0;
    uint64_t vertElementsIndexed = 0;
    uint64_t unusedBytesByStride4 = 0, unusedBytesByStride8 = 0, unusedBytesByStride12 = 0, unusedBytesByStride16 = 0;
    {
        std::unordered_set<size_t> usedOffsets;
        usedOffsets.reserve(subtools.size() * 4);
        for (const DecodedSubTool &t : subtools) {
            usedOffsets.insert(t.vertexArrayOffset);
            usedOffsets.insert(t.faceArrayOffset);
            if (t.uvArrayOffset != 0) {
                usedOffsets.insert(t.uvArrayOffset);
            }
            if (t.polygroupArrayOffset != 0) {
                usedOffsets.insert(t.polygroupArrayOffset);
            }
            // Hull size = PackBits-decoded vert array; may exceed emitted/indexed after trim.
            vertElementsStored += static_cast<uint64_t>(t.hullVertexCount != 0 ? t.hullVertexCount : t.vertices.size());
            vertElementsIndexed += static_cast<uint64_t>(t.indexedVertexCount);
        }
        for (const CodedArray &a : arrays) {
            const uint64_t rb = a.recordBytes;
            codedBytesTotal += rb;
            if (a.strideBytes == 8) {
                uvBytesTotal += rb;
            }
            if (usedOffsets.count(a.outerOffset) != 0) {
                codedBytesUsed += rb;
                if (a.strideBytes == 8) {
                    uvBytesAccepted += rb;
                }
            } else {
                codedBytesUnused += rb;
                ++codedUnusedCount;
                if (a.strideBytes == 4) {
                    unusedBytesByStride4 += rb;
                } else if (a.strideBytes == 8) {
                    unusedBytesByStride8 += rb;
                } else if (a.strideBytes == 12) {
                    unusedBytesByStride12 += rb;
                } else if (a.strideBytes == 16) {
                    unusedBytesByStride16 += rb;
                }
            }
        }
    }
    const double codedDiscardPct =
            (codedBytesTotal > 0) ? (100.0 * static_cast<double>(codedBytesUnused) / static_cast<double>(codedBytesTotal)) : 0.0;
    const double uvDiscardPct =
            (uvBytesTotal > 0) ? (100.0 * static_cast<double>(uvBytesTotal - uvBytesAccepted) / static_cast<double>(uvBytesTotal)) : 0.0;
    const double surplusVertPct = (vertElementsStored > 0) ?
                                          (100.0 * static_cast<double>(vertElementsStored - vertElementsIndexed) /
                                                  static_cast<double>(vertElementsStored)) :
                                          0.0;

    {
        std::ostringstream oss;
        oss << "ZTL: '" << pFile << "' version='" << (header.version.empty() ? "?" : header.version)
            << "' size=" << fileSize << " codedArrays=" << arrays.size() << " meshChunks=" << meshChunks.size()
            << " decodedSubTools=" << subtools.size() << " codedDiscard=" << codedDiscardPct << "% ("
            << codedUnusedCount << " unused arrays, " << codedBytesUnused << "/" << codedBytesTotal << " B)"
            << " uvDiscard=" << uvDiscardPct << "% surplusVertsInMeshes=" << surplusVertPct << "%";
        if (subtools.empty()) {
            oss << " - geometry decode produced no meshes";
            ASSIMP_LOG_WARN(oss.str());
        } else {
            ASSIMP_LOG_INFO(oss.str());
        }
    }

    pScene->mRootNode = new aiNode();
    pScene->mRootNode->mName.Set("ZTL_Root");
    pScene->mNumMaterials = 1;
    pScene->mMaterials = new aiMaterial *[1];
    pScene->mMaterials[0] = new aiMaterial();
    aiString matName("ZTL_Default");
    pScene->mMaterials[0]->AddProperty(&matName, AI_MATKEY_NAME);

    pScene->mMetaData = new aiMetadata();
    pScene->mMetaData->Add("ZTL_copyright", aiString(header.copyright));
    if (!header.version.empty()) {
        pScene->mMetaData->Add("ZTL_version", aiString(header.version));
    }
    pScene->mMetaData->Add("ZTL_codedArrayCount", static_cast<uint64_t>(arrays.size()));
    pScene->mMetaData->Add("ZTL_meshChunkCount", static_cast<uint64_t>(meshChunks.size()));
    pScene->mMetaData->Add("ZTL_decodedSubToolCount", static_cast<uint64_t>(subtools.size()));
    pScene->mMetaData->Add("ZTL_geometryDecoded", !subtools.empty());
    {
        uint64_t codec5 = 0;
        uint64_t codec6 = 0;
        for (const CodedArray &a : arrays) {
            if (a.codecTag == kTagMeshCodecZBrush40) {
                ++codec5;
            } else if (a.codecTag == kTagMeshCodecZBrush4x) {
                ++codec6;
            }
        }
        pScene->mMetaData->Add("ZTL_codecTag5ArrayCount", codec5);
        pScene->mMetaData->Add("ZTL_codecTag6ArrayCount", codec6);
    }
    {
        uint64_t withUv = 0;
        uint64_t withPg = 0;
        uint64_t withXf = 0;
        for (const DecodedSubTool &t : subtools) {
            if (t.hasValidUVs) {
                ++withUv;
            }
            if (!t.polygroups.empty()) {
                ++withPg;
            }
            if (t.hasTransform) {
                ++withXf;
            }
        }
        pScene->mMetaData->Add("ZTL_subToolsWithUVs", withUv);
        pScene->mMetaData->Add("ZTL_subToolsWithPolygroups", withPg);
        pScene->mMetaData->Add("ZTL_subToolsWithTransform", withXf);
    }
    pScene->mMetaData->Add("ZTL_codedBytesTotal", codedBytesTotal);
    pScene->mMetaData->Add("ZTL_codedBytesUsed", codedBytesUsed);
    pScene->mMetaData->Add("ZTL_codedBytesUnused", codedBytesUnused);
    pScene->mMetaData->Add("ZTL_codedUnusedArrayCount", codedUnusedCount);
    pScene->mMetaData->Add("ZTL_codedDiscardPercent", codedDiscardPct);
    pScene->mMetaData->Add("ZTL_uvBytesTotal", uvBytesTotal);
    pScene->mMetaData->Add("ZTL_uvBytesAccepted", uvBytesAccepted);
    pScene->mMetaData->Add("ZTL_uvDiscardPercent", uvDiscardPct);
    pScene->mMetaData->Add("ZTL_vertElementsStored", vertElementsStored);
    pScene->mMetaData->Add("ZTL_vertElementsIndexed", vertElementsIndexed);
    pScene->mMetaData->Add("ZTL_surplusVertPercent", surplusVertPct);
    pScene->mMetaData->Add("ZTL_unusedCodedBytesStride4", unusedBytesByStride4);
    pScene->mMetaData->Add("ZTL_unusedCodedBytesStride8", unusedBytesByStride8);
    pScene->mMetaData->Add("ZTL_unusedCodedBytesStride12", unusedBytesByStride12);
    pScene->mMetaData->Add("ZTL_unusedCodedBytesStride16", unusedBytesByStride16);

    if (subtools.empty()) {
        pScene->mFlags |= AI_SCENE_FLAGS_INCOMPLETE;
        pScene->mNumMeshes = 0;
        pScene->mMeshes = nullptr;

        if (!meshChunks.empty()) {
            pScene->mRootNode->mNumChildren = static_cast<unsigned int>(meshChunks.size());
            pScene->mRootNode->mChildren = new aiNode *[meshChunks.size()];
            for (size_t mi = 0; mi < meshChunks.size(); ++mi) {
                const MeshChunk &chunk = meshChunks[mi];
                aiNode *node = new aiNode();
                {
                    std::ostringstream name;
                    name << "ZTL_SubTool_" << mi;
                    node->mName.Set(name.str());
                }
                node->mParent = pScene->mRootNode;
                node->mMetaData = new aiMetadata();
                node->mMetaData->Add("ZTL_vertexCount", static_cast<uint64_t>(chunk.vertexCount));
                node->mMetaData->Add("ZTL_uncompressedBytes", static_cast<uint64_t>(chunk.uncompressedBytes));
                node->mMetaData->Add("ZTL_payloadBytes", static_cast<uint64_t>(chunk.payloadBytes));
                node->mMetaData->Add("ZTL_elementBytes", static_cast<uint32_t>(chunk.elementBytes));
                node->mMetaData->Add("ZTL_strideBytes", static_cast<uint32_t>(chunk.strideBytes));
                node->mMetaData->Add("ZTL_outerOffset", static_cast<uint64_t>(chunk.outerOffset));
                node->mMetaData->Add("ZTL_payloadOffset", static_cast<uint64_t>(chunk.payloadOffset));
                pScene->mRootNode->mChildren[mi] = node;
            }
        }
        return;
    }

    pScene->mNumMeshes = static_cast<unsigned int>(subtools.size());
    pScene->mMeshes = new aiMesh *[subtools.size()];
    pScene->mRootNode->mNumChildren = static_cast<unsigned int>(subtools.size());
    pScene->mRootNode->mChildren = new aiNode *[subtools.size()];

    for (size_t mi = 0; mi < subtools.size(); ++mi) {
        const DecodedSubTool &tool = subtools[mi];
        aiMesh *mesh = new aiMesh();
        mesh->mName.Set(tool.name);
        mesh->mMaterialIndex = 0;
        mesh->mPrimitiveTypes = aiPrimitiveType_TRIANGLE;
        mesh->mNumVertices = static_cast<unsigned int>(tool.vertices.size());
        mesh->mVertices = new aiVector3D[mesh->mNumVertices];
        std::memcpy(mesh->mVertices, tool.vertices.data(), sizeof(aiVector3D) * mesh->mNumVertices);

        if (tool.hasValidUVs && tool.uvs.size() == tool.vertices.size()) {
            mesh->mTextureCoords[0] = new aiVector3D[mesh->mNumVertices];
            mesh->mNumUVComponents[0] = 2;
            std::memcpy(mesh->mTextureCoords[0], tool.uvs.data(), sizeof(aiVector3D) * mesh->mNumVertices);
        }

        // Count triangles after triangulating quads / dropping broken faces.
        unsigned int triCount = 0;
        for (uint32_t fi = 0; fi < tool.faceCount; ++fi) {
            const uint32_t v0 = tool.faceIndices[fi * 4 + 0];
            const uint32_t v1 = tool.faceIndices[fi * 4 + 1];
            const uint32_t v2 = tool.faceIndices[fi * 4 + 2];
            const uint32_t v3 = tool.faceIndices[fi * 4 + 3];
            if (v0 >= mesh->mNumVertices || v1 >= mesh->mNumVertices || v2 >= mesh->mNumVertices) {
                continue;
            }
            if (v3 == kFaceSentinel || v3 == v2) {
                ++triCount;
            } else if (v3 < mesh->mNumVertices) {
                triCount += 2;
            }
        }
        mesh->mNumFaces = triCount;
        mesh->mFaces = new aiFace[triCount];

        // Optional vertex colors from polygroup ids (stable hash) for host visualization.
        const bool paintGroups = !tool.polygroups.empty() && tool.polygroups.size() == tool.faceCount;
        if (paintGroups) {
            mesh->mColors[0] = new aiColor4D[mesh->mNumVertices];
            for (unsigned int vi = 0; vi < mesh->mNumVertices; ++vi) {
                mesh->mColors[0][vi] = aiColor4D(0.f, 0.f, 0.f, 0.f);
            }
        }

        unsigned int outFace = 0;
        for (uint32_t fi = 0; fi < tool.faceCount; ++fi) {
            const uint32_t v0 = tool.faceIndices[fi * 4 + 0];
            const uint32_t v1 = tool.faceIndices[fi * 4 + 1];
            const uint32_t v2 = tool.faceIndices[fi * 4 + 2];
            const uint32_t v3 = tool.faceIndices[fi * 4 + 3];
            if (v0 >= mesh->mNumVertices || v1 >= mesh->mNumVertices || v2 >= mesh->mNumVertices) {
                continue;
            }
            aiColor4D groupColor(0.f, 0.f, 0.f, 1.f);
            if (paintGroups) {
                const uint32_t gid = tool.polygroups[fi];
                // Pack the authored polygroup id into RGB8 (host can unpack); no invented palette.
                groupColor.r = static_cast<float>(gid & 0xffu) / 255.f;
                groupColor.g = static_cast<float>((gid >> 8) & 0xffu) / 255.f;
                groupColor.b = static_cast<float>((gid >> 16) & 0xffu) / 255.f;
                groupColor.a = static_cast<float>((gid >> 24) & 0xffu) / 255.f;
            }
            auto emitTri = [&](uint32_t a, uint32_t b, uint32_t c) {
                aiFace &face = mesh->mFaces[outFace++];
                face.mNumIndices = 3;
                face.mIndices = new unsigned int[3];
                face.mIndices[0] = a;
                face.mIndices[1] = b;
                face.mIndices[2] = c;
                if (paintGroups) {
                    mesh->mColors[0][a] = groupColor;
                    mesh->mColors[0][b] = groupColor;
                    mesh->mColors[0][c] = groupColor;
                }
            };
            if (v3 == kFaceSentinel || v3 == v2) {
                emitTri(v0, v1, v2);
            } else if (v3 < mesh->mNumVertices) {
                emitTri(v0, v1, v2);
                emitTri(v0, v2, v3);
            }
        }

        pScene->mMeshes[mi] = mesh;

        aiNode *node = new aiNode();
        node->mName.Set(tool.name);
        node->mParent = pScene->mRootNode;
        node->mNumMeshes = 1;
        node->mMeshes = new unsigned int[1];
        node->mMeshes[0] = static_cast<unsigned int>(mi);
        node->mMetaData = new aiMetadata();
        node->mMetaData->Add("ZTL_vertexCount", static_cast<uint64_t>(tool.vertices.size()));
        node->mMetaData->Add("ZTL_hullVertexCount", static_cast<uint64_t>(tool.hullVertexCount));
        node->mMetaData->Add("ZTL_indexedVertexCount", static_cast<uint64_t>(tool.indexedVertexCount));
        node->mMetaData->Add("ZTL_surplusVertexCount",
                static_cast<uint64_t>(tool.hullVertexCount > tool.indexedVertexCount ?
                                              tool.hullVertexCount - tool.indexedVertexCount :
                                              0));
        node->mMetaData->Add("ZTL_faceCount", static_cast<uint64_t>(tool.faceCount));
        node->mMetaData->Add("ZTL_triangleCount", static_cast<uint64_t>(mesh->mNumFaces));
        node->mMetaData->Add("ZTL_vertexArrayOffset", static_cast<uint64_t>(tool.vertexArrayOffset));
        node->mMetaData->Add("ZTL_faceArrayOffset", static_cast<uint64_t>(tool.faceArrayOffset));
        node->mMetaData->Add("ZTL_hasValidUVs", tool.hasValidUVs);
        node->mMetaData->Add("ZTL_hasTransform", tool.hasTransform);
        node->mMetaData->Add("ZTL_polygroupCount", static_cast<uint64_t>(tool.polygroups.size()));
        if (tool.hasTransform) {
            node->mMetaData->Add("ZTL_transformInvScale", tool.transformInvScale);
        }
        if (!tool.polygroups.empty()) {
            std::unordered_map<uint32_t, uint32_t> unique;
            for (uint32_t g : tool.polygroups) {
                unique[g] = 1;
            }
            node->mMetaData->Add("ZTL_polygroupUnique", static_cast<uint64_t>(unique.size()));
            node->mMetaData->Add("ZTL_polygroupFirst", static_cast<uint64_t>(tool.polygroups.front()));
        }
        pScene->mRootNode->mChildren[mi] = node;
    }
}

} // namespace Assimp

#endif // !! ASSIMP_BUILD_NO_ZTL_IMPORTER
