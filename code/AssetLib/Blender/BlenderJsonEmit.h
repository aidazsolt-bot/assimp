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

#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

#include <cstring>
#include <string>
#include <unordered_map>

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
    vv.SetString(val, static_cast<rapidjson::SizeType>(std::strlen(val)), a);
    obj.AddMember(k, vv, a);
}

inline void BlendJsonAddString(rapidjson::Value &obj, rapidjson::Document::AllocatorType &a,
        const char *key, const std::string &val) {
    BlendJsonAddString(obj, a, key, val.c_str());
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

/** Parse a JSON value string into @p dest (copy into allocator). Returns false on error. */
inline bool BlendJsonParseInto(rapidjson::Value &dest, rapidjson::Document::AllocatorType &a,
        const std::string &json) {
    if (json.empty()) {
        return false;
    }
    rapidjson::Document sub;
    sub.Parse(json.c_str());
    if (sub.HasParseError()) {
        return false;
    }
    dest.CopyFrom(sub, a);
    return true;
}

/** Add @p key : <parsed json> when parse succeeds. */
inline bool BlendJsonAddParsed(rapidjson::Value &obj, rapidjson::Document::AllocatorType &a,
        const char *key, const std::string &json) {
    rapidjson::Value parsed;
    if (!BlendJsonParseInto(parsed, a, json)) {
        return false;
    }
    rapidjson::Value k(key, a);
    obj.AddMember(k, parsed, a);
    return true;
}

/**
 * Merge object members from @p extras into @p dest.
 * Accepts a full object `{...}` or a property fragment `"a":1,"b":2`.
 */
inline bool BlendJsonMergeExtras(rapidjson::Value &dest, rapidjson::Document::AllocatorType &a,
        const std::string &extras) {
    if (extras.empty() || !dest.IsObject()) {
        return false;
    }
    std::string wrapped = extras;
    if (extras.front() != '{') {
        wrapped.insert(wrapped.begin(), '{');
        wrapped.push_back('}');
    }
    rapidjson::Document sub;
    sub.Parse(wrapped.c_str());
    if (sub.HasParseError() || !sub.IsObject()) {
        return false;
    }
    for (auto it = sub.MemberBegin(); it != sub.MemberEnd(); ++it) {
        rapidjson::Value name(it->name, a);
        auto found = dest.FindMember(name);
        if (found != dest.MemberEnd()) {
            dest.RemoveMember(found);
        }
        rapidjson::Value val(it->value, a);
        dest.AddMember(name, val, a);
    }
    return true;
}

/**
 * Merge @p patch object members into the stored extras string for @p key
 * (light/camera sidecar extras). Result is always a full JSON object string.
 * Fixes fragment overwrite when multiple emitters write the same name.
 */
inline void BlendJsonMergeExtraMap(std::unordered_map<std::string, std::string> &map,
        const std::string &key, const rapidjson::Value &patch) {
    if (!patch.IsObject() || patch.ObjectEmpty()) {
        return;
    }
    rapidjson::Document cur;
    const auto it = map.find(key);
    if (it != map.end() && !it->second.empty()) {
        std::string wrapped = it->second;
        if (wrapped.front() != '{') {
            wrapped.insert(wrapped.begin(), '{');
            wrapped.push_back('}');
        }
        cur.Parse(wrapped.c_str());
    }
    if (!cur.IsObject()) {
        cur.SetObject();
    }
    auto &a = cur.GetAllocator();
    for (auto mit = patch.MemberBegin(); mit != patch.MemberEnd(); ++mit) {
        rapidjson::Value name(mit->name, a);
        auto found = cur.FindMember(name);
        if (found != cur.MemberEnd()) {
            cur.RemoveMember(found);
        }
        rapidjson::Value val(mit->value, a);
        cur.AddMember(name, val, a);
    }
    map[key] = BlendJsonSerialize(cur);
}

} // namespace Blender
} // namespace Assimp
