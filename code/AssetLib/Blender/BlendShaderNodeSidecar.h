/** @file BlendShaderNodeSidecar.h
 *  Shader-node category / RNA property Presence helpers (feature/blend-sidecar).
 */
#pragma once

#include "BlenderJsonEmit.h"
#include "BlenderScene.h"

#include <rapidjson/document.h>

namespace Assimp {
namespace Blender {

struct BlendShaderNodeCategory {
    const char *category;
    const char *menuPath;
};

/** Official blender.git shader add-menu category for @p n. */
BlendShaderNodeCategory BlendShaderNodeCategoryOf(const bNode &n);

/** eNodeSocketDatatype name, or nullptr when unknown (do not invent). */
const char *BlendSockDatatypeName(int type);

void BlendEmitShaderNodeCategory(rapidjson::Value &nj, rapidjson::Document::AllocatorType &a,
        const bNode &n);

/** RNA-named properties after DNA read / load-versioning already applied on storage. */
void BlendEmitShaderRnaProperties(rapidjson::Value &nj, rapidjson::Document::AllocatorType &a,
        const bNode &n);

/** Copy already-emitted RNA keys / storage scalars into properties{} for Host hashing. */
void BlendMergeShaderRnaProperties(rapidjson::Value &nj, rapidjson::Document::AllocatorType &a);

} // namespace Blender
} // namespace Assimp
