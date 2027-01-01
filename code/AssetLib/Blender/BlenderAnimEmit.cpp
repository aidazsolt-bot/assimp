/*
Open Asset Import Library (assimp)
----------------------------------------------------------------------
Typed BLEND animation emit (Object TRS, pose, morph). MeshCache MDD is Host-only.
----------------------------------------------------------------------
*/

#ifndef ASSIMP_BUILD_NO_BLEND_IMPORTER

#include "BlenderAnimEmit.h"
#include <assimp/CreateAnimMesh.h>
#include <rapidjson/document.h>
#include <algorithm>
#include <array>
#include <assimp/IOSystem.hpp>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>

using namespace Assimp;
using namespace Assimp::Blender;

namespace {

float BlendEvalFCurve(const FCurve &fc, float time) {
    if (fc.bezt.empty()) {
        return 0.f;
    }
    if (time <= fc.bezt.front().vec[1][0]) {
        return fc.bezt.front().vec[1][1];
    }
    if (time >= fc.bezt.back().vec[1][0]) {
        return fc.bezt.back().vec[1][1];
    }
    for (size_t i = 1; i < fc.bezt.size(); ++i) {
        const float t0 = fc.bezt[i - 1].vec[1][0];
        const float t1 = fc.bezt[i].vec[1][0];
        if (time <= t1) {
            const float v0 = fc.bezt[i - 1].vec[1][1];
            const float v1 = fc.bezt[i].vec[1][1];
            const float u = (t1 > t0) ? ((time - t0) / (t1 - t0)) : 0.f;
            return v0 + (v1 - v0) * u;
        }
    }
    return fc.bezt.back().vec[1][1];
}

const FCurve *BlendCastFCurve(const ElemBase *e) {
    if (e == nullptr) {
        return nullptr;
    }
    if (e->dna_type != nullptr && !BlendCStrEq(e->dna_type, "FCurve")) {
        return nullptr;
    }
    return static_cast<const FCurve *>(e);
}

void BlendCollectActionFCurves(const bAction &act, std::vector<const FCurve *> &out) {
    BlendPtrVisit blendVisit1;
    for (std::shared_ptr<ElemBase> cur = act.curves.first; cur && blendVisit1.enter(cur.get());) {
        const FCurve *fc = BlendCastFCurve(cur.get());
        if (fc == nullptr) {
            break;
        }
        out.push_back(fc);
        cur = fc->next;
    }
    for (const std::shared_ptr<ActionStripKeyframeData> &strip : act.strip_keyframe_data_array) {
        if (!strip) {
            continue;
        }
        for (const std::shared_ptr<ActionChannelBag> &bag : strip->channelbag_array) {
            if (!bag) {
                continue;
            }
            for (const std::shared_ptr<FCurve> &fc : bag->fcurve_array) {
                if (fc) {
                    out.push_back(fc.get());
                }
            }
        }
    }
}

aiAnimBehaviour BlendExtendToBehaviour(short extend) {
    if (extend == FCurve::Extend_Linear) {
        return aiAnimBehaviour_LINEAR;
    }
    if (extend == FCurve::Extend_Constant) {
        return aiAnimBehaviour_CONSTANT;
    }
    return aiAnimBehaviour_DEFAULT;
}

aiAnimBehaviour BlendMergeExtend(aiAnimBehaviour a, short extend) {
    const aiAnimBehaviour b = BlendExtendToBehaviour(extend);
    if (a == aiAnimBehaviour_DEFAULT) {
        return b;
    }
    if (b == aiAnimBehaviour_DEFAULT) {
        return a;
    }
    return (a == b) ? a : aiAnimBehaviour_DEFAULT;
}

void BlendIdentityM4(float m[4][4]) {
    for (unsigned i = 0; i < 4; ++i) {
        for (unsigned j = 0; j < 4; ++j) {
            m[i][j] = (i == j) ? 1.f : 0.f;
        }
    }
}

void BlendQuatToMat3(float m[3][3], const float q[4]) {
    const float w = q[0], x = q[1], y = q[2], z = q[3];
    const float xx = x * x, yy = y * y, zz = z * z;
    const float xy = x * y, xz = x * z, yz = y * z;
    const float wx = w * x, wy = w * y, wz = w * z;
    m[0][0] = 1.f - 2.f * (yy + zz);
    m[0][1] = 2.f * (xy - wz);
    m[0][2] = 2.f * (xz + wy);
    m[1][0] = 2.f * (xy + wz);
    m[1][1] = 1.f - 2.f * (xx + zz);
    m[1][2] = 2.f * (yz - wx);
    m[2][0] = 2.f * (xz - wy);
    m[2][1] = 2.f * (yz + wx);
    m[2][2] = 1.f - 2.f * (xx + yy);
}

void BlendEulXYZToMat3(float m[3][3], const float eul[3]) {
    const float cx = std::cos(eul[0]), sx = std::sin(eul[0]);
    const float cy = std::cos(eul[1]), sy = std::sin(eul[1]);
    const float cz = std::cos(eul[2]), sz = std::sin(eul[2]);
    m[0][0] = cy * cz;
    m[0][1] = -cy * sz;
    m[0][2] = sy;
    m[1][0] = cz * sx * sy + cx * sz;
    m[1][1] = cx * cz - sx * sy * sz;
    m[1][2] = -cy * sx;
    m[2][0] = -cx * cz * sy + sx * sz;
    m[2][1] = cz * sx + cx * sy * sz;
    m[2][2] = cx * cy;
}

void BlendSizeToMat3(float m[3][3], const float size[3]) {
    for (unsigned i = 0; i < 3; ++i) {
        for (unsigned j = 0; j < 3; ++j) {
            m[i][j] = (i == j) ? size[i] : 0.f;
        }
    }
}

void BlendMulM3(float r[3][3], const float a[3][3], const float b[3][3]) {
    float t[3][3];
    for (unsigned i = 0; i < 3; ++i) {
        for (unsigned j = 0; j < 3; ++j) {
            t[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j];
        }
    }
    for (unsigned i = 0; i < 3; ++i) {
        for (unsigned j = 0; j < 3; ++j) {
            r[i][j] = t[i][j];
        }
    }
}

void BlendCopyMat4ToAi(aiMatrix4x4 &out, const float m[4][4]) {
    // Blender m[col][row] -> Assimp row-major, same transpose as historic obmat path.
    out = aiMatrix4x4(
            m[0][0], m[1][0], m[2][0], m[3][0],
            m[0][1], m[1][1], m[2][1], m[3][1],
            m[0][2], m[1][2], m[2][2], m[3][2],
            m[0][3], m[1][3], m[2][3], m[3][3]);
}

struct ObjTrsCurves {
    const FCurve *loc[3];
    const FCurve *dloc[3];
    const FCurve *eul[3];
    const FCurve *deul[3];
    const FCurve *quat[4];
    const FCurve *dquat[4];
    const FCurve *scl[3];
    const FCurve *dscl[3];
    aiAnimBehaviour pre, post;

    ObjTrsCurves() :
            pre(aiAnimBehaviour_DEFAULT),
            post(aiAnimBehaviour_DEFAULT) {
        for (int i = 0; i < 3; ++i) {
            loc[i] = dloc[i] = eul[i] = deul[i] = scl[i] = dscl[i] = nullptr;
        }
        for (int i = 0; i < 4; ++i) {
            quat[i] = dquat[i] = nullptr;
        }
    }

    bool HasAny() const {
        for (int i = 0; i < 3; ++i) {
            if (loc[i] || dloc[i] || eul[i] || deul[i] || scl[i] || dscl[i]) {
                return true;
            }
        }
        for (int i = 0; i < 4; ++i) {
            if (quat[i] || dquat[i]) {
                return true;
            }
        }
        return false;
    }

    bool PreferQuat() const {
        for (int i = 0; i < 4; ++i) {
            if (quat[i] || dquat[i]) {
                return true;
            }
        }
        return false;
    }
};

void BlendBagObjTrs(ObjTrsCurves &c, const FCurve *fc) {
    if (fc == nullptr || fc->rna_path.empty()) {
        return;
    }
    const std::string &p = fc->rna_path;
    auto take3 = [&](const FCurve *(&arr)[3]) {
        if (fc->array_index >= 0 && fc->array_index < 3) {
            arr[fc->array_index] = fc;
            c.pre = BlendMergeExtend(c.pre, fc->extend);
            c.post = BlendMergeExtend(c.post, fc->extend);
        }
    };
    auto take4 = [&](const FCurve *(&arr)[4]) {
        if (fc->array_index >= 0 && fc->array_index < 4) {
            arr[fc->array_index] = fc;
            c.pre = BlendMergeExtend(c.pre, fc->extend);
            c.post = BlendMergeExtend(c.post, fc->extend);
        }
    };
    if (p == "location") {
        take3(c.loc);
    } else if (p == "delta_location") {
        take3(c.dloc);
    } else if (p == "rotation_euler") {
        take3(c.eul);
    } else if (p == "delta_rotation_euler") {
        take3(c.deul);
    } else if (p == "rotation_quaternion") {
        take4(c.quat);
    } else if (p == "delta_rotation_quaternion") {
        take4(c.dquat);
    } else if (p == "scale") {
        take3(c.scl);
    } else if (p == "delta_scale") {
        take3(c.dscl);
    }
}

float BlendMapStripTime(float t, const NlaStrip *strip) {
    if (strip == nullptr) {
        return t;
    }
    // DNA defaults: scale=1, actstart=0. Map action time into strip window.
    const float sc = (strip->scale != 0.f) ? strip->scale : 1.f;
    return strip->start + (t - strip->actstart) * sc;
}

aiNodeAnim *BlendBuildObjectNodeAnim(const Object &obj, const bAction &act, const NlaStrip *strip) {
    std::vector<const FCurve *> fcurves;
    BlendCollectActionFCurves(act, fcurves);
    ObjTrsCurves c;
    for (const FCurve *fc : fcurves) {
        BlendBagObjTrs(c, fc);
    }
    if (!c.HasAny()) {
        return nullptr;
    }

    std::set<float> times;
    auto collect = [&](const FCurve *fc) {
        if (!fc) {
            return;
        }
        for (const BezTriple &b : fc->bezt) {
            times.insert(BlendMapStripTime(b.vec[1][0], strip));
        }
    };
    for (int i = 0; i < 3; ++i) {
        collect(c.loc[i]);
        collect(c.dloc[i]);
        collect(c.eul[i]);
        collect(c.deul[i]);
        collect(c.scl[i]);
        collect(c.dscl[i]);
    }
    for (int i = 0; i < 4; ++i) {
        collect(c.quat[i]);
        collect(c.dquat[i]);
    }
    if (times.empty()) {
        return nullptr;
    }
    if (strip != nullptr && strip->end > strip->start) {
        // Presence: clamp to strip window without inventing blend.
        std::set<float> clipped;
        for (float t : times) {
            if (t >= strip->start && t <= strip->end) {
                clipped.insert(t);
            }
        }
        if (!clipped.empty()) {
            times.swap(clipped);
        }
    }

    std::unique_ptr<aiNodeAnim> nd(new aiNodeAnim());
    nd->mNodeName.Set(obj.id.name + 2, MaxNameLen - 2);
    nd->mNumPositionKeys = nd->mNumRotationKeys = nd->mNumScalingKeys = static_cast<unsigned int>(times.size());
    nd->mPositionKeys = new aiVectorKey[nd->mNumPositionKeys];
    nd->mRotationKeys = new aiQuatKey[nd->mNumRotationKeys];
    nd->mScalingKeys = new aiVectorKey[nd->mNumScalingKeys];
    nd->mPreState = c.pre;
    nd->mPostState = c.post;

    unsigned int i = 0;
    for (float tOut : times) {
        // Inverse of strip map for FCurve eval (Presence: identity if no strip).
        float tEval = tOut;
        if (strip != nullptr) {
            const float sc = (strip->scale != 0.f) ? strip->scale : 1.f;
            tEval = strip->actstart + (tOut - strip->start) / sc;
        }

        float loc[3] = { obj.loc[0], obj.loc[1], obj.loc[2] };
        float dloc[3] = { obj.dloc[0], obj.dloc[1], obj.dloc[2] };
        float eul[3] = { obj.rot[0], obj.rot[1], obj.rot[2] };
        float deul[3] = { obj.drot[0], obj.drot[1], obj.drot[2] };
        float quat[4] = { obj.quat[0], obj.quat[1], obj.quat[2], obj.quat[3] };
        float dquat[4] = { obj.dquat[0], obj.dquat[1], obj.dquat[2], obj.dquat[3] };
        float scl[3] = { obj.scale[0], obj.scale[1], obj.scale[2] };
        float dscl[3] = { obj.dscale[0], obj.dscale[1], obj.dscale[2] };

        for (int a = 0; a < 3; ++a) {
            if (c.loc[a]) {
                loc[a] = BlendEvalFCurve(*c.loc[a], tEval);
            }
            if (c.dloc[a]) {
                dloc[a] = BlendEvalFCurve(*c.dloc[a], tEval);
            }
            if (c.eul[a]) {
                eul[a] = BlendEvalFCurve(*c.eul[a], tEval);
            }
            if (c.deul[a]) {
                deul[a] = BlendEvalFCurve(*c.deul[a], tEval);
            }
            if (c.scl[a]) {
                scl[a] = BlendEvalFCurve(*c.scl[a], tEval);
            }
            if (c.dscl[a]) {
                dscl[a] = BlendEvalFCurve(*c.dscl[a], tEval);
            }
        }
        for (int a = 0; a < 4; ++a) {
            if (c.quat[a]) {
                quat[a] = BlendEvalFCurve(*c.quat[a], tEval);
            }
            if (c.dquat[a]) {
                dquat[a] = BlendEvalFCurve(*c.dquat[a], tEval);
            }
        }

        const aiVector3D p(loc[0] + dloc[0], loc[1] + dloc[1], loc[2] + dloc[2]);
        const aiVector3D s(scl[0] * dscl[0], scl[1] * dscl[1], scl[2] * dscl[2]);

        aiQuaternion q;
        if (c.PreferQuat()) {
            // Blender quat is (w,x,y,z); multiply base * delta when delta curves present.
            aiQuaternion q0(quat[0], quat[1], quat[2], quat[3]);
            if (c.dquat[0] || c.dquat[1] || c.dquat[2] || c.dquat[3]) {
                aiQuaternion qd(dquat[0], dquat[1], dquat[2], dquat[3]);
                q = q0 * qd;
            } else {
                q = q0;
            }
        } else {
            float er[3] = { eul[0] + deul[0], eul[1] + deul[1], eul[2] + deul[2] };
            float rmat[3][3];
            BlendEulXYZToMat3(rmat, er);
            aiMatrix3x3 mat;
            mat.a1 = rmat[0][0];
            mat.a2 = rmat[0][1];
            mat.a3 = rmat[0][2];
            mat.b1 = rmat[1][0];
            mat.b2 = rmat[1][1];
            mat.b3 = rmat[1][2];
            mat.c1 = rmat[2][0];
            mat.c2 = rmat[2][1];
            mat.c3 = rmat[2][2];
            q = aiQuaternion(mat);
        }

        nd->mPositionKeys[i].mTime = tOut;
        nd->mPositionKeys[i].mValue = p;
        nd->mRotationKeys[i].mTime = tOut;
        nd->mRotationKeys[i].mValue = q;
        nd->mScalingKeys[i].mTime = tOut;
        nd->mScalingKeys[i].mValue = s;
        ++i;
    }
    return nd.release();
}

bool BlendParsePoseBoneRnaPath(const std::string &path, std::string &boneName, std::string &prop) {
    static const char kPrefix[] = "pose.bones[\"";
    constexpr size_t kPrefixLen = sizeof(kPrefix) - 1;
    if (path.size() <= kPrefixLen || path.compare(0, kPrefixLen, kPrefix) != 0) {
        return false;
    }
    const size_t endName = path.find("\"].", kPrefixLen);
    if (endName == std::string::npos) {
        return false;
    }
    boneName.assign(path, kPrefixLen, endName - kPrefixLen);
    prop.assign(path, endName + 3, std::string::npos);
    return !boneName.empty() && !prop.empty();
}

struct BlendPoseBoneCurves {
    const FCurve *loc[3];
    const FCurve *eul[3];
    const FCurve *quat[4];
    const FCurve *scl[3];
    aiAnimBehaviour pre, post;
    BlendPoseBoneCurves() :
            pre(aiAnimBehaviour_DEFAULT),
            post(aiAnimBehaviour_DEFAULT) {
        for (int i = 0; i < 3; ++i) {
            loc[i] = eul[i] = scl[i] = nullptr;
        }
        for (int i = 0; i < 4; ++i) {
            quat[i] = nullptr;
        }
    }
    bool HasAny() const {
        for (int i = 0; i < 3; ++i) {
            if (loc[i] || eul[i] || scl[i]) {
                return true;
            }
        }
        for (int i = 0; i < 4; ++i) {
            if (quat[i]) {
                return true;
            }
        }
        return false;
    }
    bool PreferQuat() const {
        for (int i = 0; i < 4; ++i) {
            if (quat[i]) {
                return true;
            }
        }
        return false;
    }
};

void BlendPoseBasisToMat4(const BlendPoseBoneCurves &c, float t, float r_mat[4][4]) {
    float loc[3] = { 0.f, 0.f, 0.f };
    float eul[3] = { 0.f, 0.f, 0.f };
    float quat[4] = { 1.f, 0.f, 0.f, 0.f };
    float scl[3] = { 1.f, 1.f, 1.f };
    for (int a = 0; a < 3; ++a) {
        if (c.loc[a]) {
            loc[a] = BlendEvalFCurve(*c.loc[a], t);
        }
        if (c.eul[a]) {
            eul[a] = BlendEvalFCurve(*c.eul[a], t);
        }
        if (c.scl[a]) {
            scl[a] = BlendEvalFCurve(*c.scl[a], t);
        }
    }
    for (int a = 0; a < 4; ++a) {
        if (c.quat[a]) {
            quat[a] = BlendEvalFCurve(*c.quat[a], t);
        }
    }
    float smat[3][3], rmat[3][3], tmat[3][3];
    BlendSizeToMat3(smat, scl);
    if (c.PreferQuat()) {
        BlendQuatToMat3(rmat, quat);
    } else {
        BlendEulXYZToMat3(rmat, eul);
    }
    BlendMulM3(tmat, rmat, smat);
    BlendIdentityM4(r_mat);
    for (unsigned i = 0; i < 3; ++i) {
        for (unsigned j = 0; j < 3; ++j) {
            r_mat[i][j] = tmat[i][j];
        }
        r_mat[i][3] = loc[i];
    }
}

const Bone *BlendCastBone(const ElemBase *e) {
    if (e == nullptr) {
        return nullptr;
    }
    if (e->dna_type != nullptr && !BlendCStrEq(e->dna_type, "Bone")) {
        return nullptr;
    }
    return static_cast<const Bone *>(e);
}

bool BlendArmatureBoneRestLocal(const bArmature &arm, const std::string &boneName, float out[4][4]) {
    const Bone *found = nullptr;
    const Bone *parent = nullptr;
    BlendPtrVisit bonesSeen;
    std::function<bool(const Bone *, const Bone *)> walk = [&](const Bone *b, const Bone *p) -> bool {
        if (b == nullptr || !bonesSeen.enter(b)) {
            return false;
        }
        if (boneName == (b->name[0] ? BlendBoundedString(b->name) : std::string())) {
            found = b;
            parent = p;
            return true;
        }
        BlendPtrVisit blendVisit2;
        for (std::shared_ptr<ElemBase> cur = b->childbase.first; cur && blendVisit2.enter(cur.get());) {
            const Bone *ch = BlendCastBone(cur.get());
            if (ch == nullptr) {
                break;
            }
            if (walk(ch, b)) {
                return true;
            }
            cur = ch->next;
        }
        return false;
    };
    BlendPtrVisit blendVisit3;
    for (std::shared_ptr<ElemBase> cur = arm.bonebase.first; cur && blendVisit3.enter(cur.get());) {
        const Bone *b = BlendCastBone(cur.get());
        if (b == nullptr) {
            break;
        }
        if (walk(b, nullptr)) {
            break;
        }
        cur = b->next;
    }
    if (found == nullptr) {
        return false;
    }
    if (parent == nullptr) {
        for (unsigned i = 0; i < 4; ++i) {
            for (unsigned j = 0; j < 4; ++j) {
                out[i][j] = found->arm_mat[i][j];
            }
        }
        return true;
    }
    aiMatrix4x4 parentAi, boneAi;
    BlendCopyMat4ToAi(parentAi, parent->arm_mat);
    BlendCopyMat4ToAi(boneAi, found->arm_mat);
    const aiMatrix4x4 localAi = parentAi.Inverse() * boneAi;
    for (unsigned i = 0; i < 4; ++i) {
        for (unsigned j = 0; j < 4; ++j) {
            out[i][j] = localAi[j][i];
        }
    }
    return true;
}

aiNodeAnim *BlendBuildPoseBoneNodeAnim(const std::string &nodeName, const float restLocal[4][4],
        const BlendPoseBoneCurves &c, const NlaStrip *strip) {
    std::set<float> times;
    auto collect = [&](const FCurve *fc) {
        if (!fc) {
            return;
        }
        for (const BezTriple &b : fc->bezt) {
            times.insert(BlendMapStripTime(b.vec[1][0], strip));
        }
    };
    for (int i = 0; i < 3; ++i) {
        collect(c.loc[i]);
        collect(c.eul[i]);
        collect(c.scl[i]);
    }
    for (int i = 0; i < 4; ++i) {
        collect(c.quat[i]);
    }
    if (times.empty()) {
        return nullptr;
    }
    if (strip != nullptr && strip->end > strip->start) {
        std::set<float> clipped;
        for (float t : times) {
            if (t >= strip->start && t <= strip->end) {
                clipped.insert(t);
            }
        }
        if (!clipped.empty()) {
            times.swap(clipped);
        }
    }

    std::unique_ptr<aiNodeAnim> nd(new aiNodeAnim());
    nd->mNodeName.Set(nodeName);
    nd->mNumPositionKeys = nd->mNumRotationKeys = nd->mNumScalingKeys = static_cast<unsigned int>(times.size());
    nd->mPositionKeys = new aiVectorKey[nd->mNumPositionKeys];
    nd->mRotationKeys = new aiQuatKey[nd->mNumRotationKeys];
    nd->mScalingKeys = new aiVectorKey[nd->mNumScalingKeys];
    nd->mPreState = c.pre;
    nd->mPostState = c.post;

    unsigned idx = 0;
    for (float tOut : times) {
        float tEval = tOut;
        if (strip != nullptr) {
            const float sc = (strip->scale != 0.f) ? strip->scale : 1.f;
            tEval = strip->actstart + (tOut - strip->start) / sc;
        }
        float pose[4][4];
        BlendPoseBasisToMat4(c, tEval, pose);
        aiMatrix4x4 rest, basis;
        BlendCopyMat4ToAi(rest, restLocal);
        for (unsigned row = 0; row < 4; ++row) {
            for (unsigned col = 0; col < 4; ++col) {
                basis[row][col] = pose[row][col];
            }
        }
        const aiMatrix4x4 ai = rest * basis;
        aiVector3D p, s;
        aiQuaternion q;
        ai.Decompose(s, q, p);
        nd->mPositionKeys[idx].mTime = tOut;
        nd->mPositionKeys[idx].mValue = p;
        nd->mRotationKeys[idx].mTime = tOut;
        nd->mRotationKeys[idx].mValue = q;
        nd->mScalingKeys[idx].mTime = tOut;
        nd->mScalingKeys[idx].mValue = s;
        ++idx;
    }
    return nd.release();
}

void BlendBuildArmatureActionChannels(std::vector<aiNodeAnim *> &channels, const Object &obj, const bAction &act,
        ConversionData &conv_data, const NlaStrip *strip) {
    if (!obj.data || (obj.data->dna_type != nullptr && !BlendCStrEq(obj.data->dna_type, "bArmature"))) {
        return;
    }
    const bArmature *arm = static_cast<const bArmature *>(obj.data.get());
    const std::string armName = BlendBoundedString(obj.id.name + 2, MaxNameLen - 2);
    const auto nameIt = conv_data.armatureBoneNodeNames.find(armName);
    if (nameIt == conv_data.armatureBoneNodeNames.end() || nameIt->second.empty()) {
        return;
    }

    std::vector<const FCurve *> fcurves;
    BlendCollectActionFCurves(act, fcurves);
    if (fcurves.empty()) {
        return;
    }

    std::unordered_map<std::string, BlendPoseBoneCurves> byBone;
    for (const FCurve *fc : fcurves) {
        if (fc == nullptr) {
            continue;
        }
        std::string boneName, prop;
        if (!BlendParsePoseBoneRnaPath(fc->rna_path, boneName, prop)) {
            continue;
        }
        if (nameIt->second.find(boneName) == nameIt->second.end()) {
            continue;
        }
        BlendPoseBoneCurves &bag = byBone[boneName];
        if (prop == "location" && fc->array_index >= 0 && fc->array_index < 3) {
            bag.loc[fc->array_index] = fc;
            bag.pre = BlendMergeExtend(bag.pre, fc->extend);
            bag.post = BlendMergeExtend(bag.post, fc->extend);
        } else if (prop == "rotation_euler" && fc->array_index >= 0 && fc->array_index < 3) {
            bag.eul[fc->array_index] = fc;
            bag.pre = BlendMergeExtend(bag.pre, fc->extend);
            bag.post = BlendMergeExtend(bag.post, fc->extend);
        } else if (prop == "rotation_quaternion" && fc->array_index >= 0 && fc->array_index < 4) {
            bag.quat[fc->array_index] = fc;
            bag.pre = BlendMergeExtend(bag.pre, fc->extend);
            bag.post = BlendMergeExtend(bag.post, fc->extend);
        } else if (prop == "scale" && fc->array_index >= 0 && fc->array_index < 3) {
            bag.scl[fc->array_index] = fc;
            bag.pre = BlendMergeExtend(bag.pre, fc->extend);
            bag.post = BlendMergeExtend(bag.post, fc->extend);
        }
    }
    if (byBone.empty()) {
        return;
    }

    for (const auto &kv : byBone) {
        float restLocal[4][4];
        if (!BlendArmatureBoneRestLocal(*arm, kv.first, restLocal)) {
            continue;
        }
        const auto nodeNameIt = nameIt->second.find(kv.first);
        if (nodeNameIt == nameIt->second.end()) {
            continue;
        }
        aiNodeAnim *ch = BlendBuildPoseBoneNodeAnim(nodeNameIt->second, restLocal, kv.second, strip);
        if (ch == nullptr) {
            continue;
        }
        channels.push_back(ch);
    }
}

void BlendForEachObjectAction(const Object &obj,
        const std::function<void(const std::shared_ptr<bAction> &, const NlaStrip *)> &fn) {
    if (!obj.adt) {
        return;
    }
    std::set<const bAction *> seen;
    auto tryAct = [&](const std::shared_ptr<bAction> &act, const NlaStrip *strip) {
        if (!act || !seen.insert(act.get()).second) {
            return;
        }
        fn(act, strip);
    };
    tryAct(obj.adt->action, nullptr);
    BlendPtrVisit blendVisit4;
    for (std::shared_ptr<ElemBase> tcur = obj.adt->nla_tracks.first; tcur && blendVisit4.enter(tcur.get());) {
        const NlaTrack *track = nullptr;
        if (tcur->dna_type == nullptr || BlendCStrEq(tcur->dna_type, "NlaTrack")) {
            track = static_cast<const NlaTrack *>(tcur.get());
        }
        if (track == nullptr) {
            break;
        }
        BlendPtrVisit blendVisit5;
        for (std::shared_ptr<ElemBase> scur = track->strips.first; scur && blendVisit5.enter(scur.get());) {
            const NlaStrip *strip = nullptr;
            if (scur->dna_type == nullptr || BlendCStrEq(scur->dna_type, "NlaStrip")) {
                strip = static_cast<const NlaStrip *>(scur.get());
            }
            if (strip == nullptr) {
                break;
            }
            tryAct(strip->act, strip);
            scur = strip->next;
        }
        tcur = track->next;
    }
}

std::vector<ConversionData::ActionOccurrence> BlendCollectActionOccurrences(const Object &obj, const bAction &act) {
    std::vector<ConversionData::ActionOccurrence> result;
    if (!obj.adt) {
        return result;
    }
    if (obj.adt->action.get() == &act) {
        ConversionData::ActionOccurrence occ;
        occ.source = "active";
        occ.influence = obj.adt->act_influence;
        occ.blendMode = obj.adt->act_blendmode;
        occ.extendMode = obj.adt->act_extendmode;
        result.push_back(occ);
    }
    int trackIndex = 0;
    BlendPtrVisit tracks;
    for (std::shared_ptr<ElemBase> tcur = obj.adt->nla_tracks.first; tcur && tracks.enter(tcur.get()); ++trackIndex) {
        if (tcur->dna_type != nullptr && !BlendCStrEq(tcur->dna_type, "NlaTrack")) {
            break;
        }
        const NlaTrack *track = static_cast<const NlaTrack *>(tcur.get());
        BlendPtrVisit blendVisit6;
        for (std::shared_ptr<ElemBase> scur = track->strips.first; scur && blendVisit6.enter(scur.get());) {
            if (scur->dna_type != nullptr && !BlendCStrEq(scur->dna_type, "NlaStrip")) {
                break;
            }
            const NlaStrip *strip = static_cast<const NlaStrip *>(scur.get());
            if (strip->act.get() == &act) {
                ConversionData::ActionOccurrence occ;
                occ.source = "nla_strip";
                occ.trackName = track->name;
                occ.stripName = strip->name;
                occ.trackIndex = trackIndex;
                occ.trackFlag = track->flag;
                occ.hasTrackFlag = track->hasFlag;
                occ.stripFlag = strip->flag;
                occ.hasStripFlag = strip->hasFlag;
                occ.stripStart = strip->start;
                occ.stripEnd = strip->end;
                occ.influence = strip->influence;
                occ.blendMode = strip->blendmode;
                occ.extendMode = strip->extendmode;
                occ.repeat = strip->repeat;
                occ.scale = strip->scale;
                result.push_back(occ);
            }
            scur = strip->next;
        }
        tcur = track->next;
    }
    return result;
}

std::vector<std::string> BlendCollectVGroupNames(const Object &obj, const Mesh &mesh) {
    std::vector<std::string> names;
    auto pushList = [&](const ListBase &lb) {
        BlendPtrVisit blendVisit7;
        for (std::shared_ptr<ElemBase> cur = lb.first; cur && blendVisit7.enter(cur.get());) {
            const bDeformGroup *dg = nullptr;
            if (cur->dna_type == nullptr || BlendCStrEq(cur->dna_type, "bDeformGroup")) {
                dg = static_cast<const bDeformGroup *>(cur.get());
            }
            if (dg == nullptr) {
                break;
            }
            names.emplace_back(dg->name);
            cur = dg->next;
        }
    };
    if (mesh.vertex_group_names.first) {
        pushList(mesh.vertex_group_names);
    } else if (obj.defbase.first) {
        pushList(obj.defbase);
    }
    return names;
}

struct BlendArmatureModifierInfo {
    struct Entry {
        const ModifierData *header;
        const ArmatureModifierData *data;
        int index;
    };
    std::vector<Entry> entries;
    const ModifierData *header = nullptr;
    const ArmatureModifierData *data = nullptr;
    int index = -1;
    int count = 0;
    bool unresolved = false;
};

BlendArmatureModifierInfo BlendFindArmatureModifier(const Object &obj) {
    BlendArmatureModifierInfo info;
    BlendPtrVisit mods;
    int index = 0;
    for (std::shared_ptr<ElemBase> node = obj.modifiers.first;
            node && mods.enter(node.get());
            node = BlendDnaListNext(*node), ++index) {
        const ModifierData *header = BlendModifierHeader(*node);
        const bool armatureType = header != nullptr && header->type == ModifierData::eModifierType_Armature;
        const bool armatureData = BlendElemConvertedHullIs(*node, "ArmatureModifierData");
        if (!armatureType && !armatureData) {
            continue;
        }
        info.entries.push_back({ header, armatureData ? static_cast<const ArmatureModifierData *>(node.get()) : nullptr, index });
        ++info.count;
        if (info.header == nullptr) {
            info.header = header;
            info.index = index;
        }
        if (armatureData) {
            if (info.data == nullptr) {
                info.data = static_cast<const ArmatureModifierData *>(node.get());
            } else {
                info.unresolved = true;
            }
        } else {
            info.unresolved = true;
        }
    }
    return info;
}

void BlendEmitMeshSkinningBinding(aiMesh *out, const Object &obj, const Mesh &mesh,
        ConversionData &conv_data, const BlendArmatureModifierInfo &info, const char *status) {
    if (out == nullptr) {
        return;
    }
    const auto &meshes = conv_data.meshes.get();
    const auto meshIt = std::find(meshes.begin(), meshes.end(), out);
    if (meshIt == meshes.end()) {
        ASSIMP_LOG_WARN("BLEND: cannot associate skin binding with an aiMesh for '", obj.id.name + 2, "'");
        conv_data.skippedCategories.push_back(
                std::string("BLEND_skinning_mesh_association_unresolved:") + (obj.id.name + 2));
        return;
    }
    const size_t meshIndex = static_cast<size_t>(std::distance(meshes.begin(), meshIt));
    if (meshIndex >= conv_data.meshSidecarJson.size()) {
        ASSIMP_LOG_WARN("BLEND: missing mesh sidecar for skin binding on '", obj.id.name + 2, "'");
        conv_data.skippedCategories.push_back(
                std::string("BLEND_skinning_sidecar_unresolved:") + (obj.id.name + 2));
        return;
    }

    rapidjson::Document &doc = conv_data.meshSidecarJson[meshIndex];
    if (!doc.IsObject()) {
        doc.SetObject();
    }
    if (doc.HasMember("BLEND_skinningBinding")) {
        doc.RemoveMember("BLEND_skinningBinding");
    }
    auto &allocator = doc.GetAllocator();
    rapidjson::Value binding(rapidjson::kObjectType);
    binding.AddMember("sourceObject", rapidjson::Value(obj.id.name + 2, allocator), allocator);
    binding.AddMember("meshData", rapidjson::Value(mesh.id.name + 2, allocator), allocator);
    binding.AddMember("bindingStatus", rapidjson::Value(status, allocator), allocator);
    binding.AddMember("finalWeightsStatus", rapidjson::Value("not_emitted", allocator), allocator);
    binding.AddMember("armatureModifierCount", info.count, allocator);
    rapidjson::Value modifiers(rapidjson::kArrayType);
    for (const auto &entry : info.entries) {
        rapidjson::Value item(rapidjson::kObjectType);
        item.AddMember("modifierIndex", entry.index, allocator);
        item.AddMember("modifierName", rapidjson::Value(entry.header != nullptr ? entry.header->name : "", allocator), allocator);
        item.AddMember("dataResolved", entry.data != nullptr, allocator);
        if (entry.data != nullptr) {
            item.AddMember("vertexGroupMask", rapidjson::Value(entry.data->defgrp_name, allocator), allocator);
            if (entry.data->hasDeformflag) {
                item.AddMember("deformflag", static_cast<int>(entry.data->deformflag), allocator);
            }
            const Object *target = entry.data->object;
            if (target != nullptr) {
                item.AddMember("armatureObject", rapidjson::Value(target->id.name + 2, allocator), allocator);
            }
        }
        modifiers.PushBack(item, allocator);
    }
    binding.AddMember("modifiers", modifiers, allocator);
    if (info.header != nullptr) {
        binding.AddMember("modifierIndex", info.index, allocator);
        binding.AddMember("modifierName", rapidjson::Value(info.header->name, allocator), allocator);
    }
    if (info.data != nullptr) {
        binding.AddMember("vertexGroupMask", rapidjson::Value(info.data->defgrp_name, allocator), allocator);
        if (info.data->hasDeformflag) {
            binding.AddMember("deformflag", static_cast<int>(info.data->deformflag), allocator);
        }
        const Object *target = info.data->object;
        if (target != nullptr) {
            binding.AddMember("armatureObject", rapidjson::Value(target->id.name + 2, allocator), allocator);
        }
    }
    doc.AddMember("BLEND_skinningBinding", binding, allocator);
}

static const bPoseChannel *BlendCastPoseChannel(const ElemBase *e) {
    if (e == nullptr) {
        return nullptr;
    }
    if (e->dna_type != nullptr && !BlendCStrEq(e->dna_type, "bPoseChannel")) {
        return nullptr;
    }
    return static_cast<const bPoseChannel *>(e);
}

/** True when Object.pose has any authored constraint DNA. */
static bool BlendArmatureHasPoseConstraints(const Object *armObj) {
    if (armObj == nullptr || !armObj->pose) {
        return false;
    }
    BlendPtrVisit blendVisit8;
    for (std::shared_ptr<ElemBase> cur = armObj->pose->chanbase.first; cur && blendVisit8.enter(cur.get());) {
        const bPoseChannel *ch = BlendCastPoseChannel(cur.get());
        if (ch == nullptr) {
            break;
        }
        if (ch->constraints.first) {
            return true;
        }
        cur = ch->next;
    }
    return false;
}

/**
 * Assimp typed aiBone is linear blend skinning from vertex groups.
 * Blender envelope, Preserve Volume (ARM_DEF_QUATERNION), and pose constraints
 * are Host deform from sidecar Presence. Unread deformflag is not treated as VGROUP.
 */
static bool BlendArmatureDeformIsAssimpLinearBlend(const ArmatureModifierData *amd, const Object *armObj) {
    constexpr short kArmDefVGroup = 1; // DNA_armature_types.h ARM_DEF_VGROUP
    constexpr short kArmDefEnvelope = 2; // ARM_DEF_ENVELOPE
    constexpr short kArmDefQuaternion = 4; // ARM_DEF_QUATERNION
    if (amd == nullptr || !amd->hasDeformflag) {
        return false;
    }
    const short flag = amd->deformflag;
    if ((flag & kArmDefQuaternion) != 0 || (flag & kArmDefEnvelope) != 0) {
        return false;
    }
    if ((flag & kArmDefVGroup) == 0) {
        return false;
    }
    if (BlendArmatureHasPoseConstraints(armObj)) {
        return false;
    }
    return true;
}

void BlendSetMeshSkinningBindingStatus(aiMesh *out, ConversionData &conv_data, const char *status) {
    if (out == nullptr) {
        return;
    }
    const auto &meshes = conv_data.meshes.get();
    const auto meshIt = std::find(meshes.begin(), meshes.end(), out);
    if (meshIt == meshes.end()) {
        return;
    }
    const size_t meshIndex = static_cast<size_t>(std::distance(meshes.begin(), meshIt));
    if (meshIndex >= conv_data.meshSidecarJson.size()) {
        return;
    }
    rapidjson::Document &doc = conv_data.meshSidecarJson[meshIndex];
    if (!doc.IsObject() || !doc.HasMember("BLEND_skinningBinding") ||
            !doc["BLEND_skinningBinding"].IsObject()) {
        return;
    }
    auto &allocator = doc.GetAllocator();
    rapidjson::Value &binding = doc["BLEND_skinningBinding"];
    if (binding.HasMember("bindingStatus")) {
        binding["bindingStatus"].SetString(status, allocator);
    } else {
        binding.AddMember("bindingStatus", rapidjson::Value(status, allocator), allocator);
    }
}

using BlendMat4d = std::array<double, 16>;

BlendMat4d BlendToMat4d(const aiMatrix4x4 &m) {
    return { m.a1, m.a2, m.a3, m.a4, m.b1, m.b2, m.b3, m.b4,
        m.c1, m.c2, m.c3, m.c4, m.d1, m.d2, m.d3, m.d4 };
}

BlendMat4d BlendMulMat4d(const BlendMat4d &a, const BlendMat4d &b) {
    BlendMat4d r{};
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            double v = 0.0;
            for (int k = 0; k < 4; ++k) {
                v += a[i * 4 + k] * b[k * 4 + j];
            }
            r[i * 4 + j] = v;
        }
    }
    return r;
}

bool BlendInvertMat4d(const BlendMat4d &m, BlendMat4d &out) {
    double a[4][8];
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            a[i][j] = m[i * 4 + j];
            a[i][j + 4] = i == j ? 1.0 : 0.0;
        }
    }
    for (int c = 0; c < 4; ++c) {
        int pivot = c;
        for (int r = c + 1; r < 4; ++r) {
            if (std::fabs(a[r][c]) > std::fabs(a[pivot][c])) {
                pivot = r;
            }
        }
        if (std::fabs(a[pivot][c]) < 1e-300) {
            return false;
        }
        if (pivot != c) {
            for (int j = 0; j < 8; ++j) {
                std::swap(a[c][j], a[pivot][j]);
            }
        }
        const double inv = 1.0 / a[c][c];
        for (int j = 0; j < 8; ++j) {
            a[c][j] *= inv;
        }
        for (int r = 0; r < 4; ++r) {
            if (r == c) {
                continue;
            }
            const double f = a[r][c];
            for (int j = 0; j < 8; ++j) {
                a[r][j] -= f * a[c][j];
            }
        }
    }
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            out[i * 4 + j] = a[i][j + 4];
        }
    }
    return true;
}

/** Bottom-row deviation from (0,0,0,1). */
double BlendAffineResidual(const BlendMat4d &m) {
    return std::max({ std::fabs(m[12]), std::fabs(m[13]), std::fabs(m[14]), std::fabs(m[15] - 1.0) });
}

rapidjson::Value *BlendFindSkinningBinding(aiMesh *out, ConversionData &conv_data, rapidjson::Document **docOut) {
    const auto &meshes = conv_data.meshes.get();
    const auto meshIt = std::find(meshes.begin(), meshes.end(), out);
    if (meshIt == meshes.end()) {
        return nullptr;
    }
    const size_t meshIndex = static_cast<size_t>(std::distance(meshes.begin(), meshIt));
    if (meshIndex >= conv_data.meshSidecarJson.size()) {
        return nullptr;
    }
    rapidjson::Document &doc = conv_data.meshSidecarJson[meshIndex];
    if (!doc.IsObject() || !doc.HasMember("BLEND_skinningBinding") || !doc["BLEND_skinningBinding"].IsObject()) {
        return nullptr;
    }
    *docOut = &doc;
    return &doc["BLEND_skinningBinding"];
}

bool BlendParseShapeKeyValuePath(const std::string &path, std::string &keyName) {
    // data.shape_keys.key_blocks["Name"].value  OR  key_blocks["Name"].value
    static const char kDq[] = "key_blocks[\"";
    static const char kSq[] = "key_blocks['";
    const char *markers[] = { kDq, kSq };
    const size_t markerLens[] = { sizeof(kDq) - 1, sizeof(kSq) - 1 };
    for (size_t mi = 0; mi < 2; ++mi) {
        const char *m = markers[mi];
        const size_t pos = path.find(m);
        if (pos == std::string::npos) {
            continue;
        }
        const size_t start = pos + markerLens[mi];
        const char endCh = (m[markerLens[mi] - 1] == '"') ? '"' : '\'';
        const size_t end = path.find(endCh, start);
        if (end == std::string::npos) {
            continue;
        }
        if (path.find(".value", end) == std::string::npos) {
            continue;
        }
        keyName.assign(path, start, end - start);
        return !keyName.empty();
    }
    return false;
}

} // namespace

void Assimp::Blender::BlendEmitMeshDeformSidecar(aiMesh *out, const Object *obj, const Mesh &mesh,
        ConversionData &conv_data) {
    if (out == nullptr) {
        return;
    }
    const auto &meshes = conv_data.meshes.get();
    const auto meshIt = std::find(meshes.begin(), meshes.end(), out);
    if (meshIt == meshes.end()) {
        return;
    }
    const size_t meshIndex = static_cast<size_t>(std::distance(meshes.begin(), meshIt));
    if (meshIndex >= conv_data.meshSidecarJson.size()) {
        return;
    }
    rapidjson::Document &doc = conv_data.meshSidecarJson[meshIndex];
    if (!doc.IsObject()) {
        doc.SetObject();
    }
    auto &allocator = doc.GetAllocator();

    std::vector<std::string> names;
    if (obj != nullptr) {
        names = BlendCollectVGroupNames(*obj, mesh);
    } else if (mesh.vertex_group_names.first) {
        BlendPtrVisit blendVisit9;
        for (std::shared_ptr<ElemBase> cur = mesh.vertex_group_names.first; cur && blendVisit9.enter(cur.get());) {
            const bDeformGroup *dg = nullptr;
            if (cur->dna_type == nullptr || BlendCStrEq(cur->dna_type, "bDeformGroup")) {
                dg = static_cast<const bDeformGroup *>(cur.get());
            }
            if (dg == nullptr) {
                break;
            }
            names.emplace_back(dg->name);
            cur = dg->next;
        }
    }
    if (!names.empty()) {
        rapidjson::Value arr(rapidjson::kArrayType);
        for (const std::string &n : names) {
            arr.PushBack(rapidjson::Value(n.c_str(), allocator), allocator);
        }
        if (doc.HasMember("vertex_group_names")) {
            doc.RemoveMember("vertex_group_names");
        }
        doc.AddMember("vertex_group_names", arr, allocator);
    }

    if (mesh.dvert.size() == static_cast<size_t>(mesh.totvert) && mesh.totvert > 0) {
        rapidjson::Value verts(rapidjson::kArrayType);
        for (int vi = 0; vi < mesh.totvert; ++vi) {
            const MDeformVert &dv = mesh.dvert[static_cast<size_t>(vi)];
            rapidjson::Value dw(rapidjson::kArrayType);
            for (const MDeformWeight &w : dv.dw) {
                rapidjson::Value item(rapidjson::kObjectType);
                item.AddMember("def_nr", w.def_nr, allocator);
                item.AddMember("weight", w.weight, allocator);
                dw.PushBack(item, allocator);
            }
            verts.PushBack(dw, allocator);
        }
        if (doc.HasMember("deformVerts")) {
            doc.RemoveMember("deformVerts");
        }
        doc.AddMember("deformVerts", verts, allocator);
        if (doc.HasMember("deformVertCount")) {
            doc.RemoveMember("deformVertCount");
        }
        doc.AddMember("deformVertCount", mesh.totvert, allocator);
    }
}

void Assimp::Blender::BlendConvertObjectAnimations(std::vector<aiAnimation *> &anims, ConversionData &conv_data) {
    for (const Object *obj : conv_data.trs_anim_objects) {
        if (obj == nullptr) {
            continue;
        }
        BlendForEachObjectAction(*obj, [&](const std::shared_ptr<bAction> &act, const NlaStrip *strip) {
            std::vector<aiNodeAnim *> channels;
            if (aiNodeAnim *objectChannel = BlendBuildObjectNodeAnim(*obj, *act, strip)) {
                channels.push_back(objectChannel);
            }
            if (obj->type == Object::Type_ARMATURE) {
                BlendBuildArmatureActionChannels(channels, *obj, *act, conv_data, strip);
            }
            if (channels.empty()) {
                return;
            }
            std::unique_ptr<aiAnimation> anim(new aiAnimation());
            anim->mName.Set(act->id.name[0] ? act->id.name + 2 : obj->id.name + 2, MaxNameLen - 2);
            anim->mNumChannels = static_cast<unsigned int>(channels.size());
            anim->mChannels = new aiNodeAnim *[anim->mNumChannels];
            std::copy(channels.begin(), channels.end(), anim->mChannels);
            double tmax = 0.0;
            for (const aiNodeAnim *channel : channels) {
                for (unsigned int k = 0; k < channel->mNumPositionKeys; ++k) {
                    tmax = std::max(tmax, channel->mPositionKeys[k].mTime);
                }
            }
            if (strip != nullptr && strip->end > strip->start) {
                tmax = std::max(tmax, static_cast<double>(strip->end));
            }
            anim->mDuration = tmax;
            conv_data.typedActionSources.push_back({ obj, act.get(), anim.get(), BlendCollectActionOccurrences(*obj, *act) });
            anims.push_back(anim.release());
        });
    }
}

void Assimp::Blender::BlendConvertShapeKeyAnimations(std::vector<aiAnimation *> &anims, ConversionData &conv_data) {
    for (const ConversionData::ShapeKeyMeshRef &ref : conv_data.shapeKeyMeshes) {
        if (ref.key == nullptr || ref.keyNames.empty()) {
            continue;
        }
        std::vector<const FCurve *> fcurves;
        auto collectFromAdt = [&](const std::shared_ptr<AnimData> &adt) {
            if (!adt) {
                return;
            }
            auto grab = [&](const std::shared_ptr<bAction> &act) {
                if (!act) {
                    return;
                }
                BlendCollectActionFCurves(*act, fcurves);
            };
            grab(adt->action);
            BlendPtrVisit blendVisit10;
            for (std::shared_ptr<ElemBase> tcur = adt->nla_tracks.first; tcur && blendVisit10.enter(tcur.get());) {
                const NlaTrack *track = (tcur->dna_type == nullptr || BlendCStrEq(tcur->dna_type, "NlaTrack")) ?
                                                static_cast<const NlaTrack *>(tcur.get()) :
                                                nullptr;
                if (track == nullptr) {
                    break;
                }
                BlendPtrVisit blendVisit11;
                for (std::shared_ptr<ElemBase> scur = track->strips.first; scur && blendVisit11.enter(scur.get());) {
                    const NlaStrip *strip = (scur->dna_type == nullptr || BlendCStrEq(scur->dna_type, "NlaStrip")) ?
                                                    static_cast<const NlaStrip *>(scur.get()) :
                                                    nullptr;
                    if (strip == nullptr) {
                        break;
                    }
                    grab(strip->act);
                    scur = strip->next;
                }
                tcur = track->next;
            }
        };
        collectFromAdt(ref.key->adt);
        if (ref.obj) {
            collectFromAdt(ref.obj->adt);
        }

        std::unordered_map<std::string, const FCurve *> byKey;
        for (const FCurve *fc : fcurves) {
            if (fc == nullptr) {
                continue;
            }
            std::string kn;
            if (!BlendParseShapeKeyValuePath(fc->rna_path, kn)) {
                continue;
            }
            byKey[kn] = fc;
        }
        if (byKey.empty()) {
            continue;
        }

        std::set<float> times;
        for (const auto &kv : byKey) {
            for (const BezTriple &b : kv.second->bezt) {
                times.insert(b.vec[1][0]);
            }
        }
        if (times.empty()) {
            continue;
        }

        std::unique_ptr<aiMeshMorphAnim> morph(new aiMeshMorphAnim());
        morph->mName.Set(ref.meshName);
        morph->mNumKeys = static_cast<unsigned int>(times.size());
        morph->mKeys = new aiMeshMorphKey[morph->mNumKeys];
        unsigned ki = 0;
        double tmax = 0.0;
        for (float t : times) {
            aiMeshMorphKey &mk = morph->mKeys[ki++];
            mk.mTime = t;
            mk.mNumValuesAndWeights = static_cast<unsigned int>(ref.keyNames.size());
            mk.mValues = new unsigned int[mk.mNumValuesAndWeights];
            mk.mWeights = new double[mk.mNumValuesAndWeights];
            for (unsigned ti = 0; ti < mk.mNumValuesAndWeights; ++ti) {
                mk.mValues[ti] = ti;
                mk.mWeights[ti] = 0.0;
                const auto it = byKey.find(ref.keyNames[ti]);
                if (it != byKey.end()) {
                    mk.mWeights[ti] = BlendEvalFCurve(*it->second, t);
                }
            }
            tmax = std::max(tmax, static_cast<double>(t));
        }

        aiAnimation *anim = new aiAnimation();
        anim->mName.Set(ref.meshName + "_ShapeKeys");
        // mTicksPerSecond: DNA RenderData.frs_sec only (ConvertBlend applies when Present).
        anim->mDuration = tmax;
        anim->mNumMorphMeshChannels = 1;
        anim->mMorphMeshChannels = new aiMeshMorphAnim *[1];
        anim->mMorphMeshChannels[0] = morph.release();
        anims.push_back(anim);
    }
}

std::string Assimp::Blender::BlendArmatureBoneNodeName(const std::string &armName, const std::string &boneName) {
    return armName + "|" + boneName;
}

void Assimp::Blender::BlendAttachMeshBones(aiMesh *out, const Object &obj, const Mesh &mesh,
        ConversionData &conv_data, const std::vector<int> &outToSrcVert) {
    if (out == nullptr) {
        return;
    }

    const BlendArmatureModifierInfo modifier = BlendFindArmatureModifier(obj);
    const char *bindingStatus = modifier.count == 0                             ? "no_armature_modifier" :
                                modifier.count > 1                              ? "multiple_armature_modifiers_unsupported" :
                                modifier.unresolved || modifier.data == nullptr ? "armature_modifier_data_unresolved" :
                                                                                  "modifier_present";
    BlendEmitMeshSkinningBinding(out, obj, mesh, conv_data, modifier, bindingStatus);
    if (modifier.count == 0) {
        return;
    }
    if (modifier.count != 1 || modifier.unresolved || modifier.data == nullptr) {
        conv_data.skippedCategories.push_back(
                std::string("BLEND_skinning_armature_modifier_unresolved:") + (obj.id.name + 2));
        return;
    }

    const ArmatureModifierData *amd = modifier.data;
    const Object *armObj = amd->object;
    if (armObj == nullptr || !armObj->data ||
            !BlendElemConvertedHullIs(*armObj->data, "bArmature")) {
        BlendSetMeshSkinningBindingStatus(out, conv_data, "armature_target_unresolved");
        conv_data.skippedCategories.push_back(
                std::string("BLEND_skinning_armature_target_unresolved:") + (obj.id.name + 2));
        return;
    }
    if (mesh.dvert.empty()) {
        BlendSetMeshSkinningBindingStatus(out, conv_data, "source_weights_unavailable");
        return;
    }
    if (outToSrcVert.empty()) {
        BlendSetMeshSkinningBindingStatus(out, conv_data, "vertex_mapping_unavailable");
        return;
    }
    if (!BlendArmatureDeformIsAssimpLinearBlend(amd, armObj)) {
        BlendSetMeshSkinningBindingStatus(out, conv_data, "blender_deform_host");
        rapidjson::Document *docPtr = nullptr;
        if (rapidjson::Value *binding = BlendFindSkinningBinding(out, conv_data, &docPtr)) {
            auto &ba = docPtr->GetAllocator();
            if (binding->HasMember("finalWeightsStatus")) {
                (*binding)["finalWeightsStatus"].SetString("sidecar_source_weights", ba);
            }
        }
        return;
    }
    const bArmature *arm = static_cast<const bArmature *>(armObj->data.get());
    const std::vector<std::string> vgroups = BlendCollectVGroupNames(obj, mesh);
    if (vgroups.empty()) {
        BlendSetMeshSkinningBindingStatus(out, conv_data, "vertex_groups_unavailable");
        return;
    }

    // Diagnostic reminder: if a Blender comparison appears to lack bones, verify whether the
    // reference export used "Only Deform Bones" before changing this importer's armature filtering.
    // Map bone name -> rest arm_mat
    std::unordered_map<std::string, const Bone *> bones;
    BlendPtrVisit bonesSeen;
    std::function<void(const Bone *)> walk = [&](const Bone *b) {
        if (b == nullptr || !bonesSeen.enter(b)) {
            return;
        }
        bones[BlendBoundedString(b->name)] = b;
        BlendPtrVisit blendVisit12;
        for (std::shared_ptr<ElemBase> cur = b->childbase.first; cur && blendVisit12.enter(cur.get());) {
            const Bone *ch = BlendCastBone(cur.get());
            if (ch == nullptr) {
                break;
            }
            walk(ch);
            cur = ch->next;
        }
    };
    BlendPtrVisit blendVisit13;
    for (std::shared_ptr<ElemBase> cur = arm->bonebase.first; cur && blendVisit13.enter(cur.get());) {
        const Bone *b = BlendCastBone(cur.get());
        if (b == nullptr) {
            break;
        }
        walk(b);
        cur = b->next;
    }

    aiMatrix4x4 meshWorld, armatureWorld;
    if (!BlendGetObjectWorldMatrix(obj, meshWorld) ||
            !BlendGetObjectWorldMatrix(*armObj, armatureWorld)) {
        ASSIMP_LOG_WARN("BLEND: cannot resolve mesh/armature world transforms for skin binding on '",
                obj.id.name + 2, "'; omitting bones rather than guessing inverse-bind matrices");
        conv_data.skippedCategories.push_back(
                std::string("BLEND_skinning_bind_matrix_unresolved:") + (obj.id.name + 2));
        BlendSetMeshSkinningBindingStatus(out, conv_data, "bind_matrices_unresolved");
        return;
    }

    std::vector<std::vector<aiVertexWeight>> weights(vgroups.size());
    bool invalidGroupIndex = false;
    bool invalidWeight = false;
    bool invalidVertexMapping = outToSrcVert.size() < out->mNumVertices;
    for (unsigned outVi = 0; outVi < outToSrcVert.size() && outVi < out->mNumVertices; ++outVi) {
        const int src = outToSrcVert[outVi];
        if (src < 0 || static_cast<size_t>(src) >= mesh.dvert.size()) {
            invalidVertexMapping = true;
            continue;
        }
        const MDeformVert &dv = mesh.dvert[static_cast<size_t>(src)];
        for (const MDeformWeight &w : dv.dw) {
            if (w.def_nr < 0 || static_cast<size_t>(w.def_nr) >= vgroups.size()) {
                invalidGroupIndex = true;
                continue;
            }
            if (!std::isfinite(w.weight) || w.weight <= 0.f) {
                invalidWeight = invalidWeight || !std::isfinite(w.weight) || w.weight < 0.f;
                continue;
            }
            weights[static_cast<size_t>(w.def_nr)].push_back(aiVertexWeight(outVi, w.weight));
        }
    }
    if (invalidGroupIndex) {
        conv_data.skippedCategories.push_back(
                std::string("BLEND_skinning_vertex_group_index_unresolved:") + (obj.id.name + 2));
    }
    if (invalidWeight) {
        conv_data.skippedCategories.push_back(
                std::string("BLEND_skinning_invalid_weight:") + (obj.id.name + 2));
    }
    if (invalidVertexMapping) {
        conv_data.skippedCategories.push_back(
                std::string("BLEND_skinning_vertex_mapping_unresolved:") + (obj.id.name + 2));
    }

    struct BindMatrixReport {
        std::string bone;
        std::string status;
        double residual = 0.0;
        double bottomRow[4] = {};
        bool invertible = true;
    };
    std::vector<BindMatrixReport> bindReports;
    std::vector<aiBone *> boneList;
    for (size_t gi = 0; gi < vgroups.size(); ++gi) {
        if (weights[gi].empty()) {
            continue;
        }
        const auto bit = bones.find(vgroups[gi]);
        if (bit == bones.end()) {
            continue;
        }
        aiBone *bone = new aiBone();
        // Same name BlendEmitBoneNodeTree writes, even if the mesh is converted first.
        const std::string armName = BlendBoundedString(armObj->id.name + 2, MaxNameLen - 2);
        bone->mName.Set(BlendArmatureBoneNodeName(armName, vgroups[gi]));
        bone->mNumWeights = static_cast<unsigned int>(weights[gi].size());
        bone->mWeights = new aiVertexWeight[bone->mNumWeights];
        std::copy(weights[gi].begin(), weights[gi].end(), bone->mWeights);
        // aiBone maps mesh-local vertices into the bone's rest-local space.
        aiMatrix4x4 armMat;
        BlendCopyMat4ToAi(armMat, bit->second->arm_mat);
        // Affine product in double precision; float inversion alone leaves ~1 ulp in the bottom row.
        BlendMat4d bind{};
        BlendMat4d inverse{};
        const bool invertible = BlendInvertMat4d(BlendMulMat4d(BlendToMat4d(armatureWorld), BlendToMat4d(armMat)), inverse);
        if (invertible) {
            bind = BlendMulMat4d(inverse, BlendToMat4d(meshWorld));
        } else {
            bind = BlendToMat4d((armatureWorld * armMat).Inverse() * meshWorld);
        }
        const double residual = BlendAffineResidual(bind);
        BindMatrixReport report;
        report.bone = bone->mName.C_Str();
        report.residual = residual;
        report.invertible = invertible;
        for (int c = 0; c < 4; ++c) {
            report.bottomRow[c] = bind[12 + c];
        }
        if (residual == 0.0) {
            report.status = "affine_exact";
        } else {
            report.status = "non_affine_authored";
        }
        bindReports.push_back(report);
        bone->mOffsetMatrix = aiMatrix4x4(
                static_cast<ai_real>(bind[0]), static_cast<ai_real>(bind[1]), static_cast<ai_real>(bind[2]), static_cast<ai_real>(bind[3]),
                static_cast<ai_real>(bind[4]), static_cast<ai_real>(bind[5]), static_cast<ai_real>(bind[6]), static_cast<ai_real>(bind[7]),
                static_cast<ai_real>(bind[8]), static_cast<ai_real>(bind[9]), static_cast<ai_real>(bind[10]), static_cast<ai_real>(bind[11]),
                static_cast<ai_real>(bind[12]), static_cast<ai_real>(bind[13]), static_cast<ai_real>(bind[14]), static_cast<ai_real>(bind[15]));
        boneList.push_back(bone);
    }
    if (boneList.empty()) {
        BlendSetMeshSkinningBindingStatus(out, conv_data, "no_matching_weighted_bones");
        return;
    }

    out->mNumBones = static_cast<unsigned int>(boneList.size());
    out->mBones = new aiBone *[out->mNumBones];
    std::copy(boneList.begin(), boneList.end(), out->mBones);
    const bool unresolvedWeights = invalidGroupIndex || invalidWeight || invalidVertexMapping;
    {
        rapidjson::Document *bdoc = nullptr;
        if (rapidjson::Value *binding = BlendFindSkinningBinding(out, conv_data, &bdoc)) {
            auto &ba = bdoc->GetAllocator();
            unsigned exact = 0, nonAffine = 0;
            double maxResidual = 0.0;
            rapidjson::Value nonAffineBones(rapidjson::kArrayType);
            for (const BindMatrixReport &r : bindReports) {
                maxResidual = std::max(maxResidual, r.residual);
                if (r.status == "affine_exact") {
                    ++exact;
                } else {
                    ++nonAffine;
                    rapidjson::Value e(rapidjson::kObjectType);
                    e.AddMember("bone", rapidjson::Value(r.bone.c_str(), ba), ba);
                    e.AddMember("invertible", r.invertible, ba);
                    e.AddMember("residual", r.residual, ba);
                    rapidjson::Value row(rapidjson::kArrayType);
                    for (double v : r.bottomRow) {
                        row.PushBack(v, ba);
                    }
                    e.AddMember("bottomRow", row, ba);
                    nonAffineBones.PushBack(e, ba);
                }
            }
            rapidjson::Value bm(rapidjson::kObjectType);
            bm.AddMember("space", "inverse(armatureWorld*bone.arm_mat)*meshWorld", ba);
            bm.AddMember("computedIn", "double", ba);
            bm.AddMember("boneCount", static_cast<unsigned>(bindReports.size()), ba);
            bm.AddMember("affineExact", exact, ba);
            bm.AddMember("nonAffine", nonAffine, ba);
            bm.AddMember("maxBottomRowResidual", maxResidual, ba);
            bm.AddMember("nonAffineBones", nonAffineBones, ba);
            if (binding->HasMember("bindMatrices")) {
                binding->RemoveMember("bindMatrices");
            }
            binding->AddMember("bindMatrices", bm, ba);
        }
    }
    BlendSetMeshSkinningBindingStatus(out, conv_data,
            unresolvedWeights ? "bound_with_unresolved_weights" : "bound");
    const auto &meshes = conv_data.meshes.get();
    const auto meshIt = std::find(meshes.begin(), meshes.end(), out);
    if (meshIt != meshes.end()) {
        const size_t meshIndex = static_cast<size_t>(std::distance(meshes.begin(), meshIt));
        if (meshIndex < conv_data.meshSidecarJson.size()) {
            rapidjson::Document &doc = conv_data.meshSidecarJson[meshIndex];
            if (doc.IsObject() && doc.HasMember("BLEND_skinningBinding")) {
                doc["BLEND_skinningBinding"]["finalWeightsStatus"].SetString(
                        unresolvedWeights ? "unresolved_source_weights" : "source_weights",
                        doc.GetAllocator());
            }
        }
    }
}

void Assimp::Blender::BlendAttachShapeKeyTargets(aiMesh *out, const Object *obj, const Mesh &mesh,
        const std::vector<int> &outToSrcVert, ConversionData &conv_data) {
    if (out == nullptr || !mesh.key || outToSrcVert.empty()) {
        return;
    }
    const Key &key = *mesh.key;
    std::vector<const KeyBlock *> blocks;
    BlendPtrVisit blendVisit14;
    for (std::shared_ptr<ElemBase> cur = key.block.first; cur && blendVisit14.enter(cur.get());) {
        const KeyBlock *kb = nullptr;
        if (cur->dna_type == nullptr || BlendCStrEq(cur->dna_type, "KeyBlock")) {
            kb = static_cast<const KeyBlock *>(cur.get());
        }
        if (kb == nullptr) {
            break;
        }
        blocks.push_back(kb);
        cur = kb->next;
    }
    if (blocks.size() < 2) {
        return; // need basis + at least one target
    }

    std::vector<aiAnimMesh *> targets;
    std::vector<std::string> names;
    // Skip basis (first block).
    for (size_t bi = 1; bi < blocks.size(); ++bi) {
        const KeyBlock *kb = blocks[bi];
        if (kb->co.size() < static_cast<size_t>(mesh.totvert) * 3u) {
            continue; // incomplete DNA - skip (no invent)
        }
        aiAnimMesh *am = aiCreateAnimMesh(out);
        if (am == nullptr) {
            continue;
        }
        am->mName.Set(kb->name, sizeof(kb->name));
        am->mWeight = kb->curval;
        for (unsigned vi = 0; vi < out->mNumVertices && vi < outToSrcVert.size(); ++vi) {
            const int src = outToSrcVert[vi];
            if (src < 0 || src >= mesh.totvert) {
                continue;
            }
            const size_t o = static_cast<size_t>(src) * 3u;
            am->mVertices[vi] = aiVector3D(kb->co[o], kb->co[o + 1], kb->co[o + 2]);
        }
        targets.push_back(am);
        names.emplace_back(BlendBoundedString(kb->name));
    }
    if (targets.empty()) {
        return;
    }
    out->mNumAnimMeshes = static_cast<unsigned int>(targets.size());
    out->mAnimMeshes = new aiAnimMesh *[out->mNumAnimMeshes];
    std::copy(targets.begin(), targets.end(), out->mAnimMeshes);
    out->mMethod = aiMorphingMethod_MORPH_RELATIVE;

    ConversionData::ShapeKeyMeshRef ref;
    ref.meshName = out->mName.C_Str();
    ref.keyNames = std::move(names);
    ref.key = mesh.key.get();
    ref.obj = obj;
    conv_data.shapeKeyMeshes.push_back(std::move(ref));
}

void Assimp::Blender::BlendAttachMeshCacheAnim(aiMesh * /*out*/, const Object & /*obj*/,
        const Mesh & /*mesh*/, ConversionData & /*conv_data*/,
        const std::vector<int> & /*outToSrcVert*/, std::vector<aiAnimation *> & /*anims*/) {
    // Assimp does not decode MDD/PC2 today. Host bind = BLEND_mesh_cache.cachePath
    // + mesh sidecar srcVert (BLEND_srcVert): pos[i] = MDD[frame][srcVert[i]].
    //
    // A future typed decode could be correct IF it does not clash with that Host
    // path, e.g.:
    // - do not dump every MDD frame as aiAnimMesh morph targets (Host morph is
    //   shape-keys / mMorphMeshChannels only; absolute MDD frames as morphs
    //   inflate targets and can double-deform with mesh_cache);
    // - do not invent a parallel *_MeshCache aiMeshAnim that Host ignores while
    //   still polluting mAnimMeshes;
    // - if emitting typed morph/mesh anim, gate so Host mesh_cache OR typed is
    //   sole consumer (Presence flag / skip when BLEND_mesh_cache already binds
    //   the same object), and map verts via the same DNA corner indices as
    //   srcVert; drive timing from MeshCache eval_frame / AnimSC, not a second
    //   clock.
    // Until then: leave this a no-op; Sidecar + Host MDD load is the contract.
}

#endif // ASSIMP_BUILD_NO_BLEND_IMPORTER
