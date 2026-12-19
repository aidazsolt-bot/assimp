/** @file BlenderDnaDump.h
 *  Generic SDNA-reflective JSON dump of DNA struct instances (write path only).
 *
 *  Walks the *file's* SDNA field list; fields missing from the file's SDNA are absent.
 *  Selected fields and traversal limits mean this is not a complete DNA archive; `_truncated`
 *  marks roots affected by a traversal limit. Skipped on purpose: `next`/`prev`/`last` links (lists are
 *  emitted as arrays), `_pad*` members, runtime/cache pointers, function pointers, and truly
 *  untyped `void *` data. Constraint and F-Curve modifier data are resolved from type codes.
 *
 *  Value mapping: scalars -> numbers, char arrays >= 16 -> strings, other arrays -> (nested)
 *  arrays, embedded structs -> objects, ListBase -> array of objects (each with `_dna`), ID
 *  pointers -> the ID name, pointers to a Bone/Group/parent-like member -> the pointee name,
 *  other data pointers -> the pointee object (array when the block holds several elements, or
 *  for the names in kForceArray).
 */
#pragma once

#include "BlenderDNA.h"
#include "BlenderJsonEmit.h"

#include <rapidjson/document.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Assimp {
namespace Blender {

class BlendDnaDumper {
public:
    using Alloc = rapidjson::Document::AllocatorType;

    explicit BlendDnaDumper(const FileDatabase &db) :
            mDb(db) {}

    /** True when @p b is an ID datablock (OB, AC, ...), i.e. not DATA/DNA1/REND/GLOB/... */
    static bool IsIdBlock(const FileBlockHead &b) {
        return b.id.size() >= 2 && b.id != "DATA" && b.id != "DNA1" && b.id != "ENDB" &&
               b.id != "REND" && b.id != "GLOB" && b.id != "TEST" && b.id != "USER" && b.id != "WM" &&
               b.id != "SN" && b.id != "ID" && b.id != "WS" && b.id != "SR";
    }

    /** Name (without the 2-char code) of the ID stored at @p pos, empty if unreadable. */
    std::string ReadIdName(const FileBlockHead &b, size_t instOffset) const {
        const Structure &s = mDb.dna[b.dna_index];
        const Field *idf = s.Get("id");
        const Structure *ids = mDb.dna.Get("ID");
        if (ids == nullptr) {
            return std::string();
        }
        const Field *nf = ids->Get("name");
        size_t base = instOffset;
        if (idf != nullptr) {
            base += idf->offset;
        } else if (s.name != "ID") {
            return std::string();
        }
        if (nf == nullptr || base + nf->offset + 3 > b.size) {
            return std::string();
        }
        mDb.reader->SetCurrentPos(b.start + base + nf->offset);
        std::string n;
        for (size_t i = 0; i < nf->size && base + nf->offset + i < b.size; ++i) {
            const char c = static_cast<char>(mDb.reader->GetI1());
            if (c == '\0') {
                break;
            }
            n.push_back(c);
        }
        return n.size() > 2 ? n.substr(2) : std::string();
    }

    /**
     * Dump instance @p inst of the ID block @p b. When @p only is not null only these top-level
     * fields are emitted. @p listFilterField/@p listFilter (optional) limit full payloads
     * for the specified top-level modifier list; other entries retain their common header.
     */
    rapidjson::Value DumpIdBlock(const FileBlockHead &b, const std::set<std::string> *only,
            Alloc &a, const char *listFilterField = nullptr,
            const std::set<std::string> *listFilter = nullptr) {
        mVisited.clear();
        mBudget = kMaxNodes;
        mTruncated = false;
        mListFilterField = listFilterField;
        mListFilter = listFilter;
        const Pointer prevScope = mDb.active_id_scope;
        mDb.active_id_scope = b.address;
        rapidjson::Value v = DumpStruct(mDb.dna[b.dna_index], b.start, 0, a, only);
        if (mTruncated) v.AddMember("_truncated", true, a);
        mDb.active_id_scope = prevScope;
        mListFilterField = nullptr;
        mListFilter = nullptr;
        return v;
    }

    /**
     * ID code ("ME", "MB", "CU", ...) of the ID block that the pointer field @p fieldName (e.g.
     * "*data") of the ID block @p b points to; empty when null/unresolved/not an ID. The reader
     * position is preserved.
     */
    std::string IdCodeOfPointerField(const FileBlockHead &b, const char *fieldName) {
        if (b.dna_index >= mDb.dna.structures.size()) {
            return {};
        }
        const Field *f = mDb.dna[b.dna_index].Get(fieldName);
        if (f == nullptr) {
            return {};
        }
        const size_t pold = mDb.reader->GetCurrentPos();
        const Pointer prevScope = mDb.active_id_scope;
        mDb.active_id_scope = b.address;
        const uint64_t ptr = ReadPtr(b.start + f->offset);
        const FileBlockHead *blk = ptr != 0 ? Locate(ptr) : nullptr;
        std::string code;
        if (blk != nullptr && IsIdBlock(*blk)) {
            code = blk->id.substr(0, 2);
        }
        mDb.active_id_scope = prevScope;
        mDb.reader->SetCurrentPos(pold);
        return code;
    }

    /**
     * Dump the struct @p structName stored at raw file address @p addr (owned by ID scope
     * @p scope, 0 = global). Returns a null value when the struct or block cannot be resolved.
     * The reader position is preserved.
     */
    rapidjson::Value DumpStructAt(const std::string &structName, uint64_t addr, uint64_t scope, Alloc &a) {
        rapidjson::Value none;
        const Structure *st = mDb.dna.Get(structName);
        if (st == nullptr || st->fields.empty() || addr == 0) {
            return none;
        }
        const Pointer prevScope = mDb.active_id_scope;
        mDb.active_id_scope.val = scope;
        const FileBlockHead *blk = Locate(addr);
        if (blk == nullptr || (addr - blk->address.val) + st->size > blk->size) {
            mDb.active_id_scope = prevScope;
            return none;
        }
        mVisited.clear();
        mBudget = kMaxNodes;
        mTruncated = false;
        mListFilterField = nullptr;
        mListFilter = nullptr;
        const StreamReaderAny::pos oldPos = mDb.reader->GetCurrentPos();
        rapidjson::Value v = DumpStruct(*st, blk->start + static_cast<size_t>(addr - blk->address.val), 0, a, nullptr);
        if (mTruncated) v.AddMember("_truncated", true, a);
        mDb.reader->SetCurrentPos(oldPos);
        mDb.active_id_scope = prevScope;
        return v;
    }

    /** Dump struct @p structName stored at reader position @p pos (scalar/embedded fields in @p only when given). */
    rapidjson::Value DumpStructAtPos(const std::string &structName, size_t pos, uint64_t scope, Alloc &a,
            const std::set<std::string> *only = nullptr) {
        rapidjson::Value none;
        const Structure *st = mDb.dna.Get(structName);
        if (st == nullptr || st->fields.empty()) {
            return none;
        }
        const Pointer prevScope = mDb.active_id_scope;
        mDb.active_id_scope.val = scope;
        mVisited.clear();
        mBudget = kMaxNodes;
        mTruncated = false;
        mListFilterField = nullptr;
        mListFilter = nullptr;
        const StreamReaderAny::pos oldPos = mDb.reader->GetCurrentPos();
        rapidjson::Value v = DumpStruct(*st, pos, 0, a, only);
        if (mTruncated) v.AddMember("_truncated", true, a);
        mDb.reader->SetCurrentPos(oldPos);
        mDb.active_id_scope = prevScope;
        return v;
    }

    /**
     * Binary payload registered by the dump (PointCache frame arrays, ...). The sink stores the bytes and returns the
     * buffer index referenced from the JSON; @p key (file address) lets the sink de-duplicate repeated references.
     */
    using BufferSink = std::function<int(uint64_t key, const std::string &name, unsigned numElements,
            unsigned numComponents, unsigned componentType, std::vector<uint8_t> &&bytes)>;
    void SetBufferSink(BufferSink sink) { mBufferSink = std::move(sink); }

private:
    BufferSink mBufferSink;

    /** Read @p count elements (@p comps components each) of the file-endian scalar array stored at @p ptr. */
    bool RegisterArray(uint64_t ptr, const char *name, unsigned count, unsigned comps, unsigned componentType,
            size_t structBytes, int &indexOut) {
        const FileBlockHead *blk = Locate(ptr);
        if (blk == nullptr || count == 0) {
            return false;
        }
        const size_t off = static_cast<size_t>(ptr - blk->address.val);
        const size_t elemBytes = structBytes != 0 ? structBytes : static_cast<size_t>(comps) * 4;
        if (off > blk->size || elemBytes == 0 || (blk->size - off) / elemBytes < count) {
            return false;
        }
        std::vector<uint8_t> bytes(static_cast<size_t>(count) * elemBytes);
        mDb.reader->SetCurrentPos(blk->start + off);
        if (structBytes != 0) {
            for (uint8_t &b : bytes) {
                b = mDb.reader->GetU1();
            }
        } else {
            for (size_t i = 0; i < static_cast<size_t>(count) * comps; ++i) {
                if (componentType == 5126) {
                    const float f = mDb.reader->GetF4();
                    std::memcpy(bytes.data() + i * 4, &f, 4);
                } else {
                    const uint32_t u = mDb.reader->GetU4();
                    std::memcpy(bytes.data() + i * 4, &u, 4);
                }
            }
        }
        indexOut = mBufferSink(ptr, name, count, comps, componentType, std::move(bytes));
        return indexOut >= 0;
    }

    /** PTCacheMem.data[] / PTCacheExtra.data payloads (authored in the .blend, no decoding of meaning). */
    void AttachPointCachePayload(const Structure &s, size_t pos, rapidjson::Value &o, Alloc &a) {
        if (!mBufferSink) {
            return;
        }
        if (s.name == "PTCacheMem") {
            const Field *dt = s.Get("data_types");
            const Field *tp = s.Get("totpoint");
            const Field *df = s.Get("*data");
            if (df == nullptr) {
                df = s.Get("**data");
            }
            if (dt == nullptr || tp == nullptr || df == nullptr) {
                return;
            }
            const uint32_t types = ReadScalar(dt->type, dt->size, pos + dt->offset, a).GetUint();
            const unsigned totpoint = ReadScalar(tp->type, tp->size, pos + tp->offset, a).GetUint();
            // BPHYS_DATA_*: index, location, velocity, rotation, avelocity/xconst, size, times, boids.
            static const char *const kNames[8] = { "index", "location", "velocity", "rotation", "avelocity_xconst", "size", "times", "boids" };
            static const unsigned kComps[8] = { 1, 3, 3, 4, 3, 1, 3, 0 };
            const Structure *boid = mDb.dna.Get("BoidData");
            rapidjson::Value data(rapidjson::kObjectType);
            rapidjson::Value missing(rapidjson::kArrayType);
            const size_t ps = mDb.i64bit ? 8 : 4;
            for (unsigned i = 0; i < 8; ++i) {
                if ((types & (1u << i)) == 0) {
                    continue;
                }
                const uint64_t ptr = ReadPtr(pos + df->offset + i * ps);
                int idx = -1;
                bool ok = false;
                if (ptr != 0) {
                    if (i == 7) {
                        ok = boid != nullptr && RegisterArray(ptr, kNames[i], totpoint, 0, 5121, boid->size, idx);
                    } else {
                        ok = RegisterArray(ptr, kNames[i], totpoint, kComps[i], i == 0 ? 5125 : 5126, 0, idx);
                    }
                }
                if (ok) {
                    data.AddMember(rapidjson::Value(kNames[i], a), rapidjson::Value(idx), a);
                } else {
                    missing.PushBack(rapidjson::Value(kNames[i], a), a);
                }
            }
            if (data.MemberCount() > 0) {
                o.AddMember("data", data, a);
            }
            if (!missing.Empty()) {
                o.AddMember("dataUnresolved", missing, a);
            }
        } else if (s.name == "PTCacheExtra") {
            const Field *ty = s.Get("type");
            const Field *td = s.Get("totdata");
            const Field *df = s.Get("*data");
            if (df == nullptr) {
                df = s.Get("**data");
            }
            if (ty == nullptr || td == nullptr || df == nullptr) {
                return;
            }
            const int type = ReadScalar(ty->type, ty->size, pos + ty->offset, a).GetInt();
            const unsigned total = ReadScalar(td->type, td->size, pos + td->offset, a).GetUint();
            const uint64_t ptr = ReadPtr(pos + df->offset);
            if (ptr == 0 || total == 0) {
                return;
            }
            int idx = -1;
            bool ok = false;
            if (type == 2) { // BPHYS_EXTRA_CLOTH_ACCELERATION: vec3f
                ok = RegisterArray(ptr, "cloth_acceleration", total, 3, 5126, 0, idx);
            } else if (type == 1) { // BPHYS_EXTRA_FLUID_SPRINGS: ParticleSpring structs
                const Structure *sp = mDb.dna.Get("ParticleSpring");
                ok = sp != nullptr && RegisterArray(ptr, "fluid_springs", total, 0, 5121, sp->size, idx);
            }
            if (ok) {
                o.AddMember("dataBuffer", rapidjson::Value(idx), a);
            } else {
                o.AddMember("dataStatus", rapidjson::Value("unresolved", a), a);
            }
        }
    }

    // Same result as Structure::LocateFileBlockForAddress, but the per-ID scope lookup uses an
    // address-sorted index instead of a linear scan over all file blocks.
    const FileBlockHead *Locate(uint64_t addr) {
        if (mDb.active_id_scope.val) {
            if (mScopeIndex.empty()) {
                for (const FileBlockHead &e : mDb.entries) {
                    mScopeIndex[e.owner_id.val].push_back(&e);
                }
                for (auto &kv : mScopeIndex) {
                    std::stable_sort(kv.second.begin(), kv.second.end(),
                            [](const FileBlockHead *x, const FileBlockHead *y) { return x->address.val < y->address.val; });
                }
            }
            auto it = mScopeIndex.find(mDb.active_id_scope.val);
            if (it != mScopeIndex.end()) {
                const auto &v = it->second;
                auto ub = std::upper_bound(v.begin(), v.end(), addr,
                        [](uint64_t ad, const FileBlockHead *e) { return ad < e->address.val; });
                while (ub != v.begin()) {
                    --ub;
                    if (addr - (*ub)->address.val < (*ub)->size) {
                        return *ub;
                    }
                }
            }
        }
        auto it = std::upper_bound(mDb.entries.begin(), mDb.entries.end(), Pointer{ addr });
        if (it == mDb.entries.begin()) {
            return nullptr;
        }
        --it;
        return (addr - it->address.val) < it->size ? &*it : nullptr;
    }

    std::unordered_map<uint64_t, std::vector<const FileBlockHead *>> mScopeIndex;
    static constexpr size_t kMaxNodes = 50000000;
    static constexpr size_t kMaxScalarArray = 50000000;
    static constexpr int kMaxDepth = 48;

    const FileDatabase &mDb;
    std::unordered_set<uint64_t> mVisited;
    size_t mBudget = kMaxNodes;
    bool mTruncated = false;
    bool mUnboundedArrayDump = false;
    const char *mListFilterField = nullptr;
    const std::set<std::string> *mListFilter = nullptr;

    struct ScopedArrayBudget {
        size_t &budget;
        bool &active;
        const size_t savedBudget;
        const bool savedActive;
        ScopedArrayBudget(size_t &budget, bool &active) :
                budget(budget), active(active), savedBudget(budget), savedActive(active) {
            budget = std::numeric_limits<size_t>::max();
            active = true;
        }
        ~ScopedArrayBudget() {
            budget = savedBudget;
            active = savedActive;
        }
    };

    static bool IsSkipped(const std::string &n) {
        static const std::set<std::string> kSkip = {
            "next", "prev", "last", "newid", "orig_id", "py_instance", "runtime", "draw_data",
            "properties", "system_properties", "override_library", "library_weak_reference",
            "asset_data", "pad", "deg_copy_on_write", "session_uid", "tag",
            "id_session_uid", "lib_weak_ref", "preview", "cache", "child", "pathcache", "childcache", "nodetree", "gpumaterial"
        };
        const bool isPad = n.rfind("_pad", 0) == 0 || (n.rfind("pad", 0) == 0 && n.size() <= 5);
        return kSkip.count(n) != 0 || isPad || n.find("runtime") != std::string::npos;
    }

    static bool IsNameRefField(const std::string &n) {
        static const std::set<std::string> kRef = { "bone", "grp", "parent", "child", "act_group",
            "active_bone", "act_bone", "act_edbone", "custom", "ob", "target" };
        return kRef.count(n) != 0;
    }

    static bool IsForceArray(const std::string &structName, const std::string &n) {
        return (structName == "CurveMap" && n == "curve") || (structName == "CurveMap" && n == "table") ||
               (structName == "NodeGeometryRepeatOutput" && n == "items") ||
               n == "strip_keyframe_data_array" || n == "channelbag_array" || n == "fcurve_array";
    }

    static const char *ConstraintDataType(int type) {
        switch (type) {
        case 1: return "bChildOfConstraint";
        case 2: return "bTrackToConstraint";
        case 3: return "bKinematicConstraint";
        case 4: return "bFollowPathConstraint";
        case 5: return "bRotLimitConstraint";
        case 6: return "bLocLimitConstraint";
        case 7: return "bSizeLimitConstraint";
        case 8: return "bRotateLikeConstraint";
        case 9: return "bLocateLikeConstraint";
        case 10: return "bSizeLikeConstraint";
        case 12: return "bActionConstraint";
        case 13: return "bLockTrackConstraint";
        case 14: return "bDistLimitConstraint";
        case 15: return "bStretchToConstraint";
        case 16: return "bMinMaxConstraint";
        case 18: return "bClampToConstraint";
        case 19: return "bTransformConstraint";
        case 20: return "bShrinkwrapConstraint";
        case 21: return "bDampTrackConstraint";
        case 22: return "bSplineIKConstraint";
        case 23: return "bTransLikeConstraint";
        case 24: return "bSameVolumeConstraint";
        case 25: return "bPivotConstraint";
        case 26: return "bFollowTrackConstraint";
        case 27: return "bCameraSolverConstraint";
        case 28: return "bObjectSolverConstraint";
        case 29: return "bTransformCacheConstraint";
        case 30: return "bArmatureConstraint";
        case 31: return "bGeometryAttributeConstraint";
        default: return nullptr;
        }
    }

    static const char *FCurveModifierDataType(int type) {
        switch (type) {
        case 1: return "FMod_Generator";
        case 2: return "FMod_FunctionGenerator";
        case 3: return "FMod_Envelope";
        case 4: return "FMod_Cycles";
        case 5: return "FMod_Noise";
        case 8: return "FMod_Limits";
        case 9: return "FMod_Stepped";
        case 10: return "FMod_Smooth";
        default: return nullptr;
        }
    }

    const Structure *RealStruct(const Field &f) const {
        const Structure *s = mDb.dna.Get(f.type);
        return (s != nullptr && !s->fields.empty()) ? s : nullptr;
    }

    size_t PtrSize() const { return mDb.i64bit ? 8 : 4; }

    uint64_t ReadPtr(size_t pos) const {
        mDb.reader->SetCurrentPos(pos);
        return mDb.i64bit ? mDb.reader->GetU8() : mDb.reader->GetU4();
    }

    static bool IsUnsignedType(const std::string &t) {
        return !t.empty() && t[0] == 'u' && t != "unsigned";
    }
    static bool IsFloatType(const std::string &t) { return t == "float" || t == "double"; }

    rapidjson::Value ReadScalar(const std::string &type, size_t elemSize, size_t pos, Alloc &a) const {
        mDb.reader->SetCurrentPos(pos);
        if (IsFloatType(type)) {
            const double d = elemSize == 8 ? mDb.reader->GetF8() : static_cast<double>(mDb.reader->GetF4());
            if (!std::isfinite(d)) {
                // JSON has no NaN/Inf; keep the information as a token string.
                const char *tok = std::isnan(d) ? "nan" : (d > 0 ? "inf" : "-inf");
                return rapidjson::Value(tok, a);
            }
            return rapidjson::Value(d);
        }
        const bool u = IsUnsignedType(type);
        switch (elemSize) {
        case 1: return u ? rapidjson::Value(static_cast<unsigned>(mDb.reader->GetU1())) :
                           rapidjson::Value(static_cast<int>(mDb.reader->GetI1()));
        case 2: return u ? rapidjson::Value(static_cast<unsigned>(mDb.reader->GetU2())) :
                           rapidjson::Value(static_cast<int>(mDb.reader->GetI2()));
        case 4: return u ? rapidjson::Value(static_cast<unsigned>(mDb.reader->GetU4())) :
                           rapidjson::Value(static_cast<int>(mDb.reader->GetI4()));
        case 8: return u ? rapidjson::Value(static_cast<uint64_t>(mDb.reader->GetU8())) :
                           rapidjson::Value(static_cast<int64_t>(mDb.reader->GetI8()));
        default: return rapidjson::Value();
        }
    }

    bool ReadCString(size_t pos, size_t maxLen, std::string &out) const {
        mDb.reader->SetCurrentPos(pos);
        out.clear();
        for (size_t i = 0; i < maxLen; ++i) {
            const uint8_t c = mDb.reader->GetU1();
            if (c == 0) {
                return true;
            }
            if (c < 0x20 && c != '\t' && c != '\n') {
                return false;
            }
            out.push_back(static_cast<char>(c));
        }
        return true;
    }

    /** Scalar array of @p count elements starting at @p pos. */
    rapidjson::Value DumpScalarArray(const std::string &type, size_t elemSize, size_t pos, size_t count,
            Alloc &a, bool &truncated) {
        rapidjson::Value arr(rapidjson::kArrayType);
        if (!mUnboundedArrayDump && count > kMaxScalarArray) {
            count = kMaxScalarArray;
            truncated = true;
            mTruncated = true;
        }
        if (count > mBudget) mTruncated = true;
        for (size_t i = 0; i < count && mBudget > 0; ++i, --mBudget) {
            arr.PushBack(ReadScalar(type, elemSize, pos + i * elemSize, a), a);
        }
        return arr;
    }

    /** Field value for an embedded (non-pointer) member at @p pos. */
    rapidjson::Value DumpEmbedded(const Field &f, size_t pos, int depth, Alloc &a, bool filterList) {
        const size_t total = f.array_sizes[0] * f.array_sizes[1];
        const Structure *st = RealStruct(f);
        if (st != nullptr) {
            if (f.type == "ListBase") {
                return DumpList(pos, depth, a, filterList);
            }
            if (!(f.flags & FieldFlag_Array)) {
                return DumpStruct(*st, pos, depth + 1, a, nullptr);
            }
            rapidjson::Value arr(rapidjson::kArrayType);
            size_t i = 0;
            for (; i < total && mBudget > 0; ++i) {
                arr.PushBack(DumpStruct(*st, pos + i * st->size, depth + 1, a, nullptr), a);
            }
            if (i < total) mTruncated = true;
            return arr;
        }
        const size_t elemSize = total ? f.size / total : f.size;
        if (!(f.flags & FieldFlag_Array)) {
            --mBudget;
            return ReadScalar(f.type, elemSize, pos, a);
        }
        if (f.type == "char" && f.array_sizes[1] == 1 && f.array_sizes[0] >= 16) {
            std::string s;
            if (ReadCString(pos, f.array_sizes[0], s)) {
                return rapidjson::Value(s.c_str(), static_cast<rapidjson::SizeType>(s.size()), a);
            }
        }
        bool trunc = false;
        if (f.array_sizes[1] > 1) {
            rapidjson::Value outer(rapidjson::kArrayType);
            for (size_t i = 0; i < f.array_sizes[0]; ++i) {
                outer.PushBack(DumpScalarArray(f.type, elemSize, pos + i * f.array_sizes[1] * elemSize,
                                       f.array_sizes[1], a, trunc),
                        a);
            }
            return outer;
        }
        return DumpScalarArray(f.type, elemSize, pos, total, a, trunc);
    }

    rapidjson::Value DumpList(size_t pos, int depth, Alloc &a, bool filterList) {
        rapidjson::Value arr(rapidjson::kArrayType);
        uint64_t cur = ReadPtr(pos);
        std::unordered_set<uint64_t> seen;
        size_t guard = 0;
        while (cur != 0 && guard++ < 10000000 && mBudget > 0) {
            const FileBlockHead *blk = Locate(cur);
            if (blk == nullptr || blk->dna_index >= mDb.dna.structures.size() || !seen.insert(cur).second) {
                break;
            }
            const Structure &es = mDb.dna[blk->dna_index];
            const size_t off = static_cast<size_t>(cur - blk->address.val);
            if (es.size == 0 || off > blk->size || es.size > blk->size - off) {
                break;
            }
            rapidjson::Value e;
            if (IsIdBlock(*blk)) {
                const std::string n = ReadIdName(*blk, off);
                e.SetString(n.c_str(), static_cast<rapidjson::SizeType>(n.size()), a);
            } else {
                static const std::set<std::string> kModifierHeader = { "modifier" };
                const bool selected = !filterList || mListFilter == nullptr || mListFilter->count(es.name);
                e = DumpStruct(es, blk->start + off, depth + 1, a, selected ? nullptr : &kModifierHeader);
                e.AddMember("_dna", rapidjson::Value(es.name.c_str(), a), a);
                if (!selected) {
                    e.AddMember("payloadStatus", rapidjson::Value("unselected", a), a);
                }
            }
            arr.PushBack(e, a);
            const Field *nf = es.Get("*next");
            size_t nextBase = blk->start + off;
            if (nf == nullptr) {
                const Field *header = es.Get("modifier");
                const Structure *headerType = header != nullptr ? RealStruct(*header) : nullptr;
                if (headerType != nullptr && headerType->name == "ModifierData") {
                    nf = headerType->Get("*next");
                    nextBase += header->offset;
                }
            }
            if (nf == nullptr) {
                break;
            }
            if (nextBase < blk->start || nextBase - blk->start > blk->size ||
                    nf->offset > blk->size - (nextBase - blk->start) ||
                    PtrSize() > blk->size - (nextBase - blk->start) - nf->offset) {
                break;
            }
            cur = ReadPtr(nextBase + nf->offset);
        }
        if (cur != 0 && (guard > 10000000 || mBudget == 0)) mTruncated = true;
        return arr;
    }

    /** Value for a data pointer; returns kNullType when unresolved/skipped. */
    rapidjson::Value DumpPointer(const Structure &owner, const Field &f, const std::string &cname,
            int stars, uint64_t ptr, int depth, Alloc &a, size_t ownerPos, bool forceSingle = false) {
        rapidjson::Value none;
        if (ptr == 0) {
            return none;
        }
        if (!mUnboundedArrayDump && owner.name == "ParticleSystem" && cname == "particles" &&
                f.type == "ParticleData" && stars == 1) {
            ScopedArrayBudget particleBudget(mBudget, mUnboundedArrayDump);
            return DumpPointer(owner, f, cname, stars, ptr, depth, a, ownerPos, forceSingle);
        }
        if (depth > kMaxDepth || mBudget == 0) {
            mTruncated = true;
            return none;
        }
        if ((owner.name == "bConstraint" || owner.name == "FModifier") &&
                cname == "data" && f.type == "void") {
            const Field *typeField = owner.Get("type");
            rapidjson::Value rawType = typeField != nullptr ?
                                               ReadScalar(typeField->type, typeField->size,
                                                       ownerPos + typeField->offset, a) :
                                               rapidjson::Value();
            const int typeCode = rawType.IsInt() ? rawType.GetInt() : -1;
            const char *typeName = owner.name == "bConstraint" ?
                                           ConstraintDataType(typeCode) :
                                           FCurveModifierDataType(typeCode);
            if (typeName == nullptr) {
                rapidjson::Value unresolved(rapidjson::kObjectType);
                unresolved.AddMember("unresolvedType", true, a);
                unresolved.AddMember("typeCode", typeCode, a);
                return unresolved;
            }
            const Structure *typedStructure = mDb.dna.Get(typeName);
            if (typedStructure == nullptr || typedStructure->fields.empty()) {
                rapidjson::Value unresolved(rapidjson::kObjectType);
                unresolved.AddMember("unresolvedType", true, a);
                unresolved.AddMember("typeCode", typeCode, a);
                unresolved.AddMember("expectedDna", rapidjson::Value(typeName, a), a);
                return unresolved;
            }
            const FileBlockHead *typedBlock = Locate(ptr);
            if (typedBlock == nullptr || typedStructure->size == 0 ||
                    ptr - typedBlock->address.val > typedBlock->size ||
                    typedStructure->size > typedBlock->size - static_cast<size_t>(ptr - typedBlock->address.val) ||
                    !mVisited.insert(ptr).second) {
                return none;
            }
            rapidjson::Value data = DumpStruct(*typedStructure,
                    typedBlock->start + static_cast<size_t>(ptr - typedBlock->address.val), depth + 1, a, nullptr);
            mVisited.erase(ptr);
            data.AddMember("_dna", rapidjson::Value(typeName, a), a);
            return data;
        }
        const FileBlockHead *blk = Locate(ptr);
        if (blk == nullptr) {
            return none;
        }
        const size_t off = static_cast<size_t>(ptr - blk->address.val);
        const size_t avail = blk->size > off ? blk->size - off : 0;

        if (stars >= 2) {
            rapidjson::Value arr(rapidjson::kArrayType);
            const size_t n = mUnboundedArrayDump ? avail / PtrSize() : std::min<size_t>(avail / PtrSize(), kMaxScalarArray);
            if (n < avail / PtrSize()) mTruncated = true;
            size_t i = 0;
            for (; i < n && mBudget > 0; ++i) {
                const uint64_t p = ReadPtr(blk->start + off + i * PtrSize());
                Field sub = f;
                rapidjson::Value v = DumpPointer(owner, sub, std::string(), 1, p, depth + 1, a, ownerPos);
                if (!v.IsNull()) {
                    arr.PushBack(v, a);
                }
            }
            if (i < n) mTruncated = true;
            return arr;
        }

        if (IsIdBlock(*blk)) {
            const std::string n = ReadIdName(*blk, off);
            if (n.empty()) {
                return none;
            }
            return rapidjson::Value(n.c_str(), static_cast<rapidjson::SizeType>(n.size()), a);
        }

        const Structure *declared = RealStruct(f);
        if (declared == nullptr) {
            // Primitive pointee (float*, int*, char*, ...). void* carries no usable type.
            if (f.type == "void" || mDb.dna.Get(f.type) == nullptr) {
                return none;
            }
            const size_t es = mDb.dna.Get(f.type)->size;
            if (es == 0) {
                return none;
            }
            if (f.type == "char") {
                std::string s;
                if (ReadCString(blk->start + off, avail, s)) {
                    return rapidjson::Value(s.c_str(), static_cast<rapidjson::SizeType>(s.size()), a);
                }
            }
            bool trunc = false;
            return DumpScalarArray(f.type, es, blk->start + off, avail / es, a, trunc);
        }

        if (blk->dna_index >= mDb.dna.structures.size()) {
            return none;
        }
        const Structure &bs = mDb.dna[blk->dna_index];
        const Structure &use = (f.type == "void" || bs.size == 0 || avail % bs.size != 0) ? *declared : bs;
        if (use.size == 0 || avail < use.size) {
            return none;
        }
        if (IsNameRefField(cname)) {
            if (const Field *nf = use.Get("name")) {
                std::string s;
                if (ReadCString(blk->start + off + nf->offset, nf->size, s)) {
                    return rapidjson::Value(s.c_str(), static_cast<rapidjson::SizeType>(s.size()), a);
                }
            }
            return none;
        }
        const size_t count = avail / use.size;
        rapidjson::Value arr(rapidjson::kArrayType);
        const bool singleBoid = owner.name == "ParticleData" && cname == "boid";
        const bool asArray = !forceSingle && !singleBoid && (count > 1 || IsForceArray(owner.name, cname));
        const size_t total = asArray ? count : 1;
        const size_t n = mUnboundedArrayDump ? total : std::min<size_t>(total, kMaxScalarArray);
        if (asArray && n < count) mTruncated = true;
        size_t i = 0;
        for (; i < n && mBudget > 0; ++i) {
            const uint64_t key = ptr + i * use.size;
            if (!mVisited.insert(key).second) {
                continue; // cycle: this pointee is already being dumped higher up
            }
            rapidjson::Value v = DumpStruct(use, blk->start + off + i * use.size, depth + 1, a, nullptr);
            mVisited.erase(key);
            if (use.name != declared->name) {
                v.AddMember("_dna", rapidjson::Value(use.name.c_str(), a), a);
            }
            if (!asArray) {
                return v;
            }
            arr.PushBack(v, a);
        }
        if (i < n) mTruncated = true;
        return asArray ? std::move(arr) : std::move(none);
    }

    void AddIdPropertyValue(const Structure &s, size_t pos, int depth, rapidjson::Value &o, Alloc &a) {
        const Field *typeField = s.Get("type");
        const Field *subtypeField = s.Get("subtype");
        const Field *lenField = s.Get("len");
        const Field *dataField = s.Get("data");
        const Structure *dataStruct = dataField != nullptr ? RealStruct(*dataField) : nullptr;
        if (typeField == nullptr || dataStruct == nullptr) return;
        rapidjson::Value rawType = ReadScalar(typeField->type, typeField->size, pos + typeField->offset, a);
        if (!rawType.IsInt()) return;
        const int type = rawType.GetInt();
        const Field *valField = dataStruct->Get("val");
        if ((type == 1 || type == 2 || type == 8 || type == 10) && valField != nullptr) {
            const Field *val2 = dataStruct->Get("val2");
            if (valField->size != 4 || (type == 8 && (val2 == nullptr || val2->offset != valField->offset + 4))) return;
            rapidjson::Value value = ReadScalar(type == 8 ? "double" : type == 2 ? "float" :
                                                                                   "int",
                    type == 8 ? 8 : 4, pos + dataField->offset + valField->offset, a);
            o.AddMember("value", value, a);
            return;
        }
        if (type == 6) {
            const Field *groupField = dataStruct->Get("group");
            if (groupField == nullptr) {
                return;
            }
            rapidjson::Value children = DumpList(pos + dataField->offset + groupField->offset, depth, a, false);
            if (children.IsArray() && !children.Empty()) {
                o.AddMember("value", children, a);
            }
            return;
        }
        if (type != 0 && type != 5 && type != 7 && type != 9) return;
        const Field *pointerField = dataStruct->Get("*pointer");
        if (pointerField == nullptr) return;
        const uint64_t ptr = ReadPtr(pos + dataField->offset + pointerField->offset);
        if (ptr == 0) return;
        const FileBlockHead *blk = Locate(ptr);
        if (blk == nullptr) {
            o.AddMember("valueStatus", rapidjson::Value("unresolved", a), a);
            return;
        }
        if (type == 7) {
            if (IsIdBlock(*blk)) {
                const std::string name = ReadIdName(*blk, static_cast<size_t>(ptr - blk->address.val));
                if (!name.empty()) {
                    o.AddMember("value", rapidjson::Value(name.c_str(), static_cast<rapidjson::SizeType>(name.size()), a), a);
                    o.AddMember("valueIdType", rapidjson::Value(blk->id.substr(0, 2).c_str(), a), a);
                    return;
                }
            }
            o.AddMember("valueStatus", rapidjson::Value("unresolved", a), a);
            return;
        }
        if (lenField == nullptr || subtypeField == nullptr) return;
        rapidjson::Value rawLen = ReadScalar(lenField->type, lenField->size, pos + lenField->offset, a);
        rapidjson::Value rawSubtype = ReadScalar(subtypeField->type, subtypeField->size, pos + subtypeField->offset, a);
        if (!rawLen.IsInt() || rawLen.GetInt() < 0 || !rawSubtype.IsInt()) return;
        const size_t count = static_cast<size_t>(rawLen.GetInt());
        const int subtype = rawSubtype.GetInt();
        const size_t off = static_cast<size_t>(ptr - blk->address.val);
        const size_t avail = blk->size - off;
        const size_t start = blk->start + off;
        ScopedArrayBudget budget(mBudget, mUnboundedArrayDump);
        if (type == 0 && count <= avail) {
            if (subtype == 1) {
                bool truncated = false;
                rapidjson::Value value = DumpScalarArray("uchar", 1, start, count, a, truncated);
                o.AddMember("value", value, a);
            } else if (subtype == 0) {
                std::string text;
                text.reserve(count);
                mDb.reader->SetCurrentPos(start);
                for (size_t i = 0; i < count; ++i)
                    text.push_back(static_cast<char>(mDb.reader->GetU1()));
                if (!text.empty() && text.back() == '\0') text.pop_back();
                o.AddMember("value", rapidjson::Value(text.data(), static_cast<rapidjson::SizeType>(text.size()), a), a);
            } else {
                o.AddMember("valueStatus", rapidjson::Value("unsupportedSubtype", a), a);
            }
            return;
        }
        if (type == 5 && (subtype == 1 || subtype == 2 || subtype == 8 || subtype == 10)) {
            const size_t width = subtype == 8 ? 8 : subtype == 10 ? 1 :
                                                                    4;
            if (count <= avail / width) {
                bool truncated = false;
                rapidjson::Value value = DumpScalarArray(subtype == 8 ? "double" : subtype == 2 ? "float" :
                                                                           subtype == 10        ? "char" :
                                                                                                  "int",
                        width, start, count, a, truncated);
                o.AddMember("value", value, a);
                return;
            }
        } else if (type == 9 || (type == 5 && subtype == 6)) {
            const Structure *property = mDb.dna.Get("IDProperty");
            const size_t width = type == 9 && property != nullptr ? property->size : PtrSize();
            if (property != nullptr && width != 0 && count <= avail / width) {
                rapidjson::Value values(rapidjson::kArrayType);
                bool unresolved = false;
                for (size_t i = 0; i < count; ++i) {
                    const uint64_t childPtr = type == 9 ? ptr + i * width : ReadPtr(start + i * width);
                    if (childPtr == 0) {
                        values.PushBack(rapidjson::Value(), a);
                        continue;
                    }
                    const FileBlockHead *child = Locate(childPtr);
                    if (child == nullptr || childPtr - child->address.val > child->size ||
                            property->size > child->size - static_cast<size_t>(childPtr - child->address.val) ||
                            !mVisited.insert(childPtr).second) {
                        values.PushBack(rapidjson::Value(), a);
                        unresolved = true;
                        continue;
                    }
                    rapidjson::Value value = DumpStruct(*property,
                            child->start + static_cast<size_t>(childPtr - child->address.val), depth + 1, a, nullptr);
                    mVisited.erase(childPtr);
                    values.PushBack(value, a);
                }
                o.AddMember("value", values, a);
                if (unresolved) o.AddMember("valueStatus", rapidjson::Value("unresolved", a), a);
                return;
            }
        } else if (type == 5) {
            o.AddMember("valueStatus", rapidjson::Value("unsupportedSubtype", a), a);
            return;
        }
        o.AddMember("valueStatus", rapidjson::Value("unresolved", a), a);
    }

    rapidjson::Value DumpStruct(const Structure &s, size_t pos, int depth, Alloc &a,
            const std::set<std::string> *only) {
        rapidjson::Value o(rapidjson::kObjectType);
        if (depth > kMaxDepth) {
            mTruncated = true;
            return o;
        }
        for (const Field &f : s.fields) {
            if (mBudget == 0) {
                mTruncated = true;
                break;
            }
            std::string cname = f.name;
            size_t stars = 0;
            while (stars < cname.size() && cname[stars] == '*') {
                ++stars;
            }
            if (cname.empty() || cname[0] == '(') {
                continue;
            }
            cname = cname.substr(stars);
            if (only != nullptr && !only->count(cname)) {
                continue;
            }
            const bool idPropertyPointer = stars == 1 && f.type == "IDProperty" &&
                                           (cname == "properties" || cname == "system_properties");
            if (IsSkipped(cname) && !idPropertyPointer && (only == nullptr || !only->count(cname))) {
                continue;
            }
            rapidjson::Value v;
            if (stars > 0) {
                const bool isArr = (f.flags & FieldFlag_Array) != 0;
                if (isArr) {
                    // Arrays of pointers are runtime caches except texture slot tables (mtex[18]).
                    if (stars != 1 || cname != "mtex" || f.array_sizes[1] != 1) {
                        continue;
                    }
                    const size_t ps = mDb.i64bit ? 8 : 4;
                    rapidjson::Value arr(rapidjson::kArrayType);
                    for (size_t i = 0; i < f.array_sizes[0]; ++i) {
                        rapidjson::Value e = DumpPointer(s, f, cname, 1, ReadPtr(pos + f.offset + i * ps), depth, a, pos);
                        arr.PushBack(e, a); // null keeps the slot index
                    }
                    o.AddMember(rapidjson::Value(cname.c_str(), a), arr, a);
                    continue;
                }
                v = DumpPointer(s, f, cname, static_cast<int>(stars), ReadPtr(pos + f.offset), depth, a, pos);
            } else {
                const bool filterList = depth == 0 && mListFilterField != nullptr && cname == mListFilterField;
                v = DumpEmbedded(f, pos + f.offset, depth, a, filterList);
            }
            if (v.IsNull()) {
                if (s.name == "ParticleSystem" && cname == "clmd" && stars == 1) {
                    o.AddMember("clmdStatus",
                            rapidjson::Value(ReadPtr(pos + f.offset) == 0 ? "null" : "unresolved", a), a);
                }
                if ((s.name == "bConstraint" || s.name == "FModifier") && cname == "data") {
                    o.AddMember(rapidjson::Value(cname.c_str(), a), rapidjson::Value(), a);
                    const bool nullPointer = ReadPtr(pos + f.offset) == 0;
                    o.AddMember("dataStatus",
                            rapidjson::Value(nullPointer ? "null" : "unresolved", a), a);
                }
                continue;
            }
            const bool typedData = (s.name == "bConstraint" || s.name == "FModifier") && cname == "data";
            const bool unresolvedTypedData = typedData && v.IsObject() &&
                                             v.HasMember("unresolvedType") &&
                                             v["unresolvedType"].IsBool() &&
                                             v["unresolvedType"].GetBool();
            o.AddMember(rapidjson::Value(cname.c_str(), a), v, a);
            if (s.name == "ParticleSystem" && cname == "clmd" && stars == 1) {
                o.AddMember("clmdStatus", rapidjson::Value("resolved", a), a);
            }
            if (typedData) {
                o.AddMember("dataStatus",
                        rapidjson::Value(unresolvedTypedData ? "unresolved" : "resolved", a), a);
            }
        }
        if (s.name == "IDProperty") {
            AddIdPropertyValue(s, pos, depth, o, a);
        } else if (s.name == "bConstraint") {
            const Field *flag = s.Get("flag");
            if (flag != nullptr) {
                rapidjson::Value rawFlag = ReadScalar(flag->type, flag->size, pos + flag->offset, a);
                if (rawFlag.IsInt()) {
                    o.AddMember("enabled", (rawFlag.GetInt() & (1 << 9)) == 0, a);
                }
            }
        } else if (s.name == "FModifier") {
            const Field *flag = s.Get("flag");
            if (flag != nullptr) {
                rapidjson::Value rawFlag = ReadScalar(flag->type, flag->size, pos + flag->offset, a);
                if (rawFlag.IsInt()) {
                    const int value = rawFlag.GetInt();
                    o.AddMember("disabled", (value & (1 << 0)) != 0, a);
                    o.AddMember("muted", (value & (1 << 3)) != 0, a);
                }
            }
        } else if (s.name == "NlaTrack" || s.name == "NlaStrip") {
            const Field *flag = s.Get("flag");
            if (flag != nullptr) {
                rapidjson::Value rawFlag = ReadScalar(flag->type, flag->size, pos + flag->offset, a);
                if (rawFlag.IsInt()) {
                    const int value = rawFlag.GetInt();
                    if (s.name == "NlaTrack") {
                        const bool muted = (value & (1 << 2)) != 0;
                        const bool protectedTrack = (value & (1 << 4)) != 0;
                        const auto nameIt = o.FindMember("name");
                        const bool stashName = nameIt != o.MemberEnd() && nameIt->value.IsString() &&
                                               std::string(nameIt->value.GetString()).rfind("[Action Stash]", 0) == 0;
                        o.AddMember("trackMuted", muted, a);
                        o.AddMember("trackActive", (value & 1) != 0, a);
                        o.AddMember("trackSolo", (value & (1 << 3)) != 0, a);
                        o.AddMember("trackProtected", protectedTrack, a);
                        o.AddMember("trackDisabled", (value & (1 << 10)) != 0, a);
                        o.AddMember("stashed", muted && protectedTrack && stashName, a);
                    } else {
                        o.AddMember("muted", (value & (1 << 12)) != 0, a);
                        o.AddMember("active", (value & 1) != 0, a);
                        o.AddMember("userInfluence", (value & (1 << 5)) != 0, a);
                        o.AddMember("userTime", (value & (1 << 6)) != 0, a);
                        o.AddMember("syncLength", (value & (1 << 9)) != 0, a);
                        o.AddMember("reverse", (value & (1 << 11)) != 0, a);
                    }
                }
            }
        } else if (s.name == "PTCacheMem" || s.name == "PTCacheExtra") {
            AttachPointCachePayload(s, pos, o, a);
        }
        return o;
    }
};

} // namespace Blender
} // namespace Assimp
