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

/** @file SceneAnimator.h
 *  Manages animations for a given scene and calculates present
 *  transformations for all nodes
 */

#ifndef AV_SCENEANIMATOR_H_INCLUDED
#define AV_SCENEANIMATOR_H_INCLUDED

#include <map>
#include <vector>

namespace AssimpView {

// ---------------------------------------------------------------------------------
/// @brief A little tree structure to match the scene's node structure, but holding
/// additional data. Needs to be public to allow using it in templates at
///  certain compilers.
// ---------------------------------------------------------------------------------
struct SceneAnimNode {
    /// The name of the node. This is the same as the name of the corresponding aiNode.
    std::string mName;

    /// Pointer to the parent node.
    SceneAnimNode *mParent{ nullptr };

    /// Pointers to the child nodes.
    std::vector<SceneAnimNode *> mChildren;

    /// Most recently calculated local transform
    aiMatrix4x4 mLocalTransform;

    /// Same, but in world space
    aiMatrix4x4 mGlobalTransform;

    /// The index in the current animation's channel array. -1 if not animated.
    int mChannelIndex{ -1 };

    /// Default construction
    SceneAnimNode() = default;

    //! Construction from a given name
    explicit SceneAnimNode(const std::string &pName) :
            mName(pName) {
        // empty
    }

    //! Destruct all children recursively
    ~SceneAnimNode() {
        for (std::vector<SceneAnimNode *>::iterator it = mChildren.begin(); it != mChildren.end(); ++it) {
            delete *it;
        }
    }
};

// ---------------------------------------------------------------------------------
/// Per-mesh pose evaluated from aiMeshAnim / aiMeshMorphAnim for the last Calculate().
// ---------------------------------------------------------------------------------
struct MeshVertexAnimPose {
    enum Mode {
        None = 0,
        MorphWeights, ///< Blend base with mAnimMeshes via weights
        MeshKeys ///< Replace/blend absolute aiAnimMesh attachments from aiMeshAnim
    };

    Mode mode{ None };

    /// Morph: weight per aiMesh::mAnimMeshes entry (0 = unused)
    std::vector<float> morphWeights;

    /// Mesh-key: blend between two attachment indices
    int meshKeyA{ -1 };
    int meshKeyB{ -1 };
    float meshKeyBlend{ 0.f };
};

// ---------------------------------------------------------------------------------
/// @brief Calculates the animated node transformations for a given scene and timestamp.
///
///  Also evaluates typed mesh / morph mesh animation channels into per-mesh poses
///  that the viewer uploads into dynamic vertex buffers.
// ---------------------------------------------------------------------------------
class SceneAnimator {
public:
    // ----------------------------------------------------------------------------
    /// @brief Constructor for a given scene.
    SceneAnimator(const aiScene *pScene, size_t pAnimIndex = 0);

    ///@brief Destructor
    ~SceneAnimator();

    // ----------------------------------------------------------------------------
    /// @brief Sets the animation to use for playback.
    void SetAnimIndex(size_t pAnimIndex);

    // ----------------------------------------------------------------------------
    /// @brief Calculates node transforms and mesh/morph vertex poses for pTime
    ///        (seconds).
    void Calculate(double pTime);

    // ----------------------------------------------------------------------------
    const aiMatrix4x4 &GetLocalTransform(const aiNode *node) const;

    // ----------------------------------------------------------------------------
    const aiMatrix4x4 &GetGlobalTransform(const aiNode *node) const;

    // ----------------------------------------------------------------------------
    const std::vector<aiMatrix4x4> &GetBoneMatrices(const aiNode *pNode,
            size_t pMeshIndex = 0);

    // ----------------------------------------------------------------------------
    size_t CurrentAnimIndex() const {
        return mCurrentAnimIndex;
    }

    // ----------------------------------------------------------------------------
    aiAnimation *CurrentAnim() const {
        return static_cast<unsigned int>(mCurrentAnimIndex) < mScene->mNumAnimations ? mScene->mAnimations[mCurrentAnimIndex] : nullptr;
    }

    // ----------------------------------------------------------------------------
    /// @brief Vertex-animation pose for a scene mesh index after the last Calculate().
    const MeshVertexAnimPose &GetMeshVertexPose(unsigned int meshIndex) const;

    // ----------------------------------------------------------------------------
    /// @return true if the current animation has mesh or morph channels.
    bool HasVertexAnimation() const;

    // ----------------------------------------------------------------------------
    /// @brief Dirty flag: Calculate() produced new vertex poses to upload.
    bool ConsumeVertexPoseDirty() {
        const bool dirty = mVertexPoseDirty;
        mVertexPoseDirty = false;
        return dirty;
    }

protected:
    SceneAnimNode *CreateNodeTree(aiNode *pNode, SceneAnimNode *pParent);
    void UpdateTransforms(SceneAnimNode *pNode, const std::vector<aiMatrix4x4> &pTransforms);
    void CalculateGlobalTransform(SceneAnimNode *pInternalNode);

    void EvaluateVertexChannels(double timeInTicks);
    void ClearVertexPoses();

    bool ChannelMatchesMesh(const aiString &channelName, unsigned int meshIndex) const;
    const aiNode *FindNodeByName(const aiNode *node, const char *name) const;

protected:
    const aiScene *mScene{ nullptr };
    int mCurrentAnimIndex{ -1 };
    AnimEvaluator *mAnimEvaluator{ nullptr };
    SceneAnimNode *mRootNode{ nullptr };
    using NodeMap = std::map<const aiNode *, SceneAnimNode *>;
    NodeMap mNodesByName;
    using BoneMap = std::map<const char *, const aiNode *>;
    BoneMap mBoneNodesByName;

    /// Array to return transformations results inside.
    std::vector<aiMatrix4x4> mTransforms;

    std::vector<MeshVertexAnimPose> mVertexPoses;
    bool mVertexPoseDirty{ false };
};

} // end of namespace AssimpView

#endif // AV_SCENEANIMATOR_H_INCLUDED
