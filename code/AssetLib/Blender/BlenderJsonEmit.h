/*
Open Asset Import Library (assimp)
----------------------------------------------------------------------

Copyright (c) 2006-2026, assimp team

All rights reserved.

Redistribution and use of this software in source and binary forms,
with or without modification, are permitted provided that the
following conditions are met:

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
----------------------------------------------------------------------
*/

/** @file BlenderJsonEmit.h
 *  RapidJSON helpers for BLEND Presence sidecar emit (write path only).
 *  DNA / binary parsing stays hand-rolled — RapidJSON is for JSON bags.
 */
#pragma once

#include "BlenderDNA.h"

#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace Assimp {
namespace Blender {

inline std::string BlendJsonSerialize(const rapidjson::Value &v) {
    rapidjson::StringBuffer buf;
    rapidjson::Writer<rapidjson::StringBuffer> writer(buf);
    v.Accept(writer);
    return std::string(buf.GetString(), buf.GetSize());
}

inline void BlendJsonAddString(rapidjson::Value &obj, rapidjson::Document::AllocatorType &a,
        const char *key, const char *val) {
    if (key == nullptr || val == nullptr) {
        return;
    }
    rapidjson::Value k(key, a);
    rapidjson::Value vv;
    vv.SetString(val, static_cast<rapidjson::SizeType>(BlendStrnlen(val, kBlendDnaCStringMax)), a);
    obj.AddMember(k, vv, a);
}

inline void BlendJsonAddStringN(rapidjson::Value &obj, rapidjson::Document::AllocatorType &a,
        const char *key, const char *val, size_t maxLen) {
    if (key == nullptr || val == nullptr || maxLen == 0) {
        return;
    }
    const size_t n = BlendStrnlen(val, maxLen);
    if (n == maxLen) {
        return;
    }
    rapidjson::Value k(key, a);
    rapidjson::Value vv;
    vv.SetString(val, static_cast<rapidjson::SizeType>(n), a);
    obj.AddMember(k, vv, a);
}

template <size_t M>
inline void BlendJsonAddString(rapidjson::Value &obj, rapidjson::Document::AllocatorType &a,
        const char *key, const char (&val)[M]) {
    BlendJsonAddStringN(obj, a, key, val, M);
}

inline void BlendJsonAddString(rapidjson::Value &obj, rapidjson::Document::AllocatorType &a,
        const char *key, const std::string &val) {
    if (key == nullptr) {
        return;
    }
    rapidjson::Value k(key, a);
    rapidjson::Value vv;
    vv.SetString(val.c_str(), static_cast<rapidjson::SizeType>(val.size()), a);
    obj.AddMember(k, vv, a);
}

inline void BlendJsonAddBool(rapidjson::Value &obj, rapidjson::Document::AllocatorType &a,
        const char *key, bool val) {
    rapidjson::Value k(key, a);
    obj.AddMember(k, val, a);
}

inline void BlendJsonAddInt(rapidjson::Value &obj, rapidjson::Document::AllocatorType &a,
        const char *key, int val) {
    rapidjson::Value k(key, a);
    obj.AddMember(k, val, a);
}

inline void BlendJsonAddUint(rapidjson::Value &obj, rapidjson::Document::AllocatorType &a,
        const char *key, unsigned int val) {
    rapidjson::Value k(key, a);
    obj.AddMember(k, val, a);
}

inline void BlendJsonAddDouble(rapidjson::Value &obj, rapidjson::Document::AllocatorType &a,
        const char *key, double val) {
    rapidjson::Value k(key, a);
    obj.AddMember(k, val, a);
}

inline void BlendJsonAddFloat2(rapidjson::Value &obj, rapidjson::Document::AllocatorType &a,
        const char *key, float x, float y) {
    rapidjson::Value arr(rapidjson::kArrayType);
    arr.PushBack(x, a);
    arr.PushBack(y, a);
    rapidjson::Value k(key, a);
    obj.AddMember(k, arr, a);
}

inline void BlendJsonAddFloat3(rapidjson::Value &obj, rapidjson::Document::AllocatorType &a,
        const char *key, float x, float y, float z) {
    rapidjson::Value arr(rapidjson::kArrayType);
    arr.PushBack(x, a);
    arr.PushBack(y, a);
    arr.PushBack(z, a);
    rapidjson::Value k(key, a);
    obj.AddMember(k, arr, a);
}

inline void BlendJsonAddFloat4(rapidjson::Value &obj, rapidjson::Document::AllocatorType &a,
        const char *key, float x, float y, float z, float w) {
    rapidjson::Value arr(rapidjson::kArrayType);
    arr.PushBack(x, a);
    arr.PushBack(y, a);
    arr.PushBack(z, a);
    arr.PushBack(w, a);
    rapidjson::Value k(key, a);
    obj.AddMember(k, arr, a);
}

inline bool BlendJsonHasContent(const rapidjson::Value &v) {
    if (v.IsNull()) {
        return false;
    }
    if (v.IsObject()) {
        return v.MemberCount() > 0;
    }
    if (v.IsArray()) {
        return !v.Empty();
    }
    if (v.IsString()) {
        return v.GetStringLength() > 0;
    }
    return true;
}

inline rapidjson::Value BlendJsonMakeStringArray(rapidjson::Document::AllocatorType &a,
        const std::vector<std::string> &v) {
    rapidjson::Value arr(rapidjson::kArrayType);
    for (const std::string &s : v) {
        rapidjson::Value sv;
        sv.SetString(s.c_str(), static_cast<rapidjson::SizeType>(s.size()), a);
        arr.PushBack(sv, a);
    }
    return arr;
}

inline rapidjson::Value BlendJsonMakeFloatArray(rapidjson::Document::AllocatorType &a,
        const std::vector<float> &v) {
    rapidjson::Value arr(rapidjson::kArrayType);
    for (float x : v) {
        arr.PushBack(x, a);
    }
    return arr;
}

inline rapidjson::Value BlendJsonMakeIntArray(rapidjson::Document::AllocatorType &a,
        const std::vector<int> &v) {
    rapidjson::Value arr(rapidjson::kArrayType);
    for (int x : v) {
        arr.PushBack(x, a);
    }
    return arr;
}

inline void BlendJsonAddStringArray(rapidjson::Value &obj, rapidjson::Document::AllocatorType &a,
        const char *key, const std::vector<std::string> &v) {
    if (key == nullptr || v.empty()) {
        return;
    }
    rapidjson::Value k(key, a);
    obj.AddMember(k, BlendJsonMakeStringArray(a, v), a);
}

inline void BlendJsonAddFloatArray(rapidjson::Value &obj, rapidjson::Document::AllocatorType &a,
        const char *key, const std::vector<float> &v) {
    if (key == nullptr || v.empty()) {
        return;
    }
    rapidjson::Value k(key, a);
    obj.AddMember(k, BlendJsonMakeFloatArray(a, v), a);
}

inline void BlendJsonAddIntArray(rapidjson::Value &obj, rapidjson::Document::AllocatorType &a,
        const char *key, const std::vector<int> &v) {
    if (key == nullptr || v.empty()) {
        return;
    }
    rapidjson::Value k(key, a);
    obj.AddMember(k, BlendJsonMakeIntArray(a, v), a);
}

inline void BlendJsonPushString(rapidjson::Value &arr, rapidjson::Document::AllocatorType &a,
        const char *s) {
    if (!arr.IsArray() || s == nullptr) {
        return;
    }
    rapidjson::Value sv;
    sv.SetString(s, static_cast<rapidjson::SizeType>(BlendStrnlen(s, kBlendDnaCStringMax)), a);
    arr.PushBack(sv, a);
}

inline void BlendJsonPushString(rapidjson::Value &arr, rapidjson::Document::AllocatorType &a,
        const std::string &s) {
    if (!arr.IsArray()) {
        return;
    }
    rapidjson::Value sv;
    sv.SetString(s.c_str(), static_cast<rapidjson::SizeType>(s.size()), a);
    arr.PushBack(sv, a);
}

/** Copy @p src under @p key when it has content. Values stay RapidJSON (no string roundtrip). */
inline void BlendJsonAddCopied(rapidjson::Value &obj, rapidjson::Document::AllocatorType &a,
        const char *key, const rapidjson::Value &src) {
    if (key == nullptr || !BlendJsonHasContent(src)) {
        return;
    }
    rapidjson::Value k(key, a);
    obj.AddMember(k, rapidjson::Value(src, a), a);
}

inline void BlendJsonMergeObject(rapidjson::Value &dest, rapidjson::Document::AllocatorType &a,
        const rapidjson::Value &src) {
    if (!dest.IsObject() || !src.IsObject()) {
        return;
    }
    for (auto it = src.MemberBegin(); it != src.MemberEnd(); ++it) {
        rapidjson::Value name(it->name, a);
        auto found = dest.FindMember(name);
        if (found != dest.MemberEnd()) {
            dest.RemoveMember(found);
        }
        dest.AddMember(name, rapidjson::Value(it->value, a), a);
    }
}

inline bool BlendJsonMergeExtras(rapidjson::Value &dest, rapidjson::Document::AllocatorType &a,
        const rapidjson::Value &extras) {
    if (!dest.IsObject() || !extras.IsObject()) {
        return false;
    }
    BlendJsonMergeObject(dest, a, extras);
    return true;
}

using BlendJsonExtraMap = std::unordered_map<std::string, rapidjson::Document>;

inline void BlendJsonMergeExtraMap(BlendJsonExtraMap &map, const std::string &key,
        const rapidjson::Value &patch) {
    if (!patch.IsObject() || patch.ObjectEmpty()) {
        return;
    }
    rapidjson::Document &cur = map[key];
    if (!cur.IsObject()) {
        cur.SetObject();
    }
    BlendJsonMergeObject(cur, cur.GetAllocator(), patch);
}

inline rapidjson::Document BlendJsonNewObject() {
    rapidjson::Document d;
    d.SetObject();
    return d;
}

inline rapidjson::Document BlendJsonNewArray() {
    rapidjson::Document d;
    d.SetArray();
    return d;
}

inline void BlendJsonAddMember(rapidjson::Value &obj, rapidjson::Document::AllocatorType &a,
        const char *key, rapidjson::Value &&val) {
    if (key == nullptr) {
        return;
    }
    rapidjson::Value k(key, a);
    obj.AddMember(k, val, a);
}

} // namespace Blender
} // namespace Assimp
