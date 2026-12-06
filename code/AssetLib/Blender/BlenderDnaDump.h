/** @file BlenderDnaDump.h
 *  Generic SDNA-reflective JSON dump of DNA struct instances (write path only).
 *
 *  Walks the *file's* SDNA field list, so every field the .blend actually carries is emitted
 *  (policy: every implemented DNA type parses and emits all its fields). Fields missing from
 *  the file's SDNA are simply absent. Skipped on purpose: `next`/`prev`/`last` links (lists are
 *  emitted as arrays), `_pad*` members, runtime/cache pointers, function pointers, and truly
 *  untyped `void *` data. Constraint `void *data` is resolved from its DNA type code.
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
     * fields are emitted. @p listFilterField/@p listFilter (optional) keep only list elements
     * whose struct name is in the set for that top-level ListBase field.
     */
    rapidjson::Value DumpIdBlock(const FileBlockHead &b, const std::set<std::string> *only,
            Alloc &a, const char *listFilterField = nullptr,
            const std::set<std::string> *listFilter = nullptr) {
        mVisited.clear();
        mBudget = kMaxNodes;
        mListFilterField = listFilterField;
        mListFilter = listFilter;
        const Pointer prevScope = mDb.active_id_scope;
        mDb.active_id_scope = b.address;
        rapidjson::Value v = DumpStruct(mDb.dna[b.dna_index], b.start, 0, a, only);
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
        mListFilterField = nullptr;
        mListFilter = nullptr;
        const StreamReaderAny::pos oldPos = mDb.reader->GetCurrentPos();
        rapidjson::Value v = DumpStruct(*st, blk->start + static_cast<size_t>(addr - blk->address.val), 0, a, nullptr);
        mDb.reader->SetCurrentPos(oldPos);
        mDb.active_id_scope = prevScope;
        return v;
    }

private:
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
    static constexpr size_t kMaxNodes = 600000;
    static constexpr size_t kMaxScalarArray = 65536;
    static constexpr int kMaxDepth = 24;

    const FileDatabase &mDb;
    std::unordered_set<uint64_t> mVisited;
    size_t mBudget = kMaxNodes;
    const char *mListFilterField = nullptr;
    const std::set<std::string> *mListFilter = nullptr;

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
        if (count > kMaxScalarArray) {
            count = kMaxScalarArray;
            truncated = true;
        }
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
            for (size_t i = 0; i < total && mBudget > 0; ++i) {
                arr.PushBack(DumpStruct(*st, pos + i * st->size, depth + 1, a, nullptr), a);
            }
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
        while (cur != 0 && guard++ < 200000 && mBudget > 0) {
            const FileBlockHead *blk = Locate(cur);
            if (blk == nullptr || blk->dna_index >= mDb.dna.structures.size() || !seen.insert(cur).second) {
                break;
            }
            const Structure &es = mDb.dna[blk->dna_index];
            const size_t off = static_cast<size_t>(cur - blk->address.val);
            rapidjson::Value e;
            if (IsIdBlock(*blk)) {
                const std::string n = ReadIdName(*blk, off);
                e.SetString(n.c_str(), static_cast<rapidjson::SizeType>(n.size()), a);
            } else {
                e = DumpStruct(es, blk->start + off, depth + 1, a, nullptr);
                e.AddMember("_dna", rapidjson::Value(es.name.c_str(), a), a);
            }
            bool keep = true;
            if (filterList && mListFilter != nullptr && !mListFilter->count(es.name)) {
                keep = false;
            }
            if (keep) {
                arr.PushBack(e, a);
            }
            const Field *nf = es.Get("*next");
            if (nf == nullptr) {
                break;
            }
            cur = ReadPtr(blk->start + off + nf->offset);
        }
        return arr;
    }

    /** Value for a data pointer; returns kNullType when unresolved/skipped. */
    rapidjson::Value DumpPointer(const Structure &owner, const Field &f, const std::string &cname,
            int stars, uint64_t ptr, int depth, Alloc &a, size_t ownerPos, bool forceSingle = false) {
        rapidjson::Value none;
        if (ptr == 0 || depth > kMaxDepth || mBudget == 0) {
            return none;
        }
        if (owner.name == "bConstraint" && cname == "data" && f.type == "void") {
            const Field *typeField = owner.Get("type");
            rapidjson::Value rawType = typeField != nullptr ?
                                               ReadScalar(typeField->type, typeField->size,
                                                       ownerPos + typeField->offset, a) :
                                               rapidjson::Value();
            const int typeCode = rawType.IsInt() ? rawType.GetInt() : -1;
            const char *typeName = ConstraintDataType(typeCode);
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
            Field typedField = f;
            typedField.type = typeName;
            rapidjson::Value data = DumpPointer(owner, typedField, cname, stars, ptr, depth, a, ownerPos, true);
            if (data.IsObject() && !data.HasMember("_dna")) {
                data.AddMember("_dna", rapidjson::Value(typeName, a), a);
            }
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
            const size_t n = std::min<size_t>(avail / PtrSize(), kMaxScalarArray);
            for (size_t i = 0; i < n && mBudget > 0; ++i) {
                const uint64_t p = ReadPtr(blk->start + off + i * PtrSize());
                Field sub = f;
                rapidjson::Value v = DumpPointer(owner, sub, std::string(), 1, p, depth + 1, a, ownerPos);
                if (!v.IsNull()) {
                    arr.PushBack(v, a);
                }
            }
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
        const bool asArray = !forceSingle && (count > 1 || IsForceArray(owner.name, cname));
        const size_t n = std::min<size_t>(asArray ? count : 1, kMaxScalarArray);
        for (size_t i = 0; i < n && mBudget > 0; ++i) {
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
        return asArray ? std::move(arr) : std::move(none);
    }

    rapidjson::Value DumpStruct(const Structure &s, size_t pos, int depth, Alloc &a,
            const std::set<std::string> *only) {
        rapidjson::Value o(rapidjson::kObjectType);
        if (depth > kMaxDepth) {
            return o;
        }
        for (const Field &f : s.fields) {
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
            if (IsSkipped(cname) && (only == nullptr || !only->count(cname))) {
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
                if (s.name == "bConstraint" && cname == "data") {
                    o.AddMember(rapidjson::Value(cname.c_str(), a), rapidjson::Value(), a);
                    const bool nullPointer = ReadPtr(pos + f.offset) == 0;
                    o.AddMember("dataStatus",
                            rapidjson::Value(nullPointer ? "null" : "unresolved", a), a);
                }
                continue;
            }
            const bool constraintData = s.name == "bConstraint" && cname == "data";
            const bool unresolvedConstraintData = constraintData && v.IsObject() &&
                                                  v.HasMember("unresolvedType") &&
                                                  v["unresolvedType"].IsBool() &&
                                                  v["unresolvedType"].GetBool();
            o.AddMember(rapidjson::Value(cname.c_str(), a), v, a);
            if (constraintData) {
                o.AddMember("dataStatus",
                        rapidjson::Value(unresolvedConstraintData ? "unresolved" : "resolved", a), a);
            }
        }
        if (s.name == "bConstraint") {
            const Field *flag = s.Get("flag");
            if (flag != nullptr) {
                rapidjson::Value rawFlag = ReadScalar(flag->type, flag->size, pos + flag->offset, a);
                if (rawFlag.IsInt()) {
                    o.AddMember("enabled", (rawFlag.GetInt() & (1 << 9)) == 0, a);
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
        }
        return o;
    }
};

} // namespace Blender
} // namespace Assimp
