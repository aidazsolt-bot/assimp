/*
Open Asset Import Library (assimp)
----------------------------------------------------------------------
Blender // relative path helpers (Image / Library / MeshCache).
----------------------------------------------------------------------
*/
#pragma once
#ifndef INCLUDED_AI_BLEND_PATH_H
#define INCLUDED_AI_BLEND_PATH_H

#include <cctype>
#include <string>
#include <vector>

namespace Assimp {
namespace Blender {

/** Map '\\' to '/' (Blender DNA often stores Windows separators). */
inline void BlendPathUnifySeparators(std::string &path) {
    for (char &c : path) {
        if (c == '\\') {
            c = '/';
        }
    }
}

inline bool BlendPathIsAbsolute(const std::string &path) {
    if (path.empty()) {
        return false;
    }
    if (path[0] == '/') {
        return true;
    }
    // Windows drive: "C:/..."
    if (path.size() >= 2 && std::isalpha(static_cast<unsigned char>(path[0])) && path[1] == ':') {
        return true;
    }
    return false;
}

/** Collapse "." / ".." segments. Separators must already be '/'. */
inline std::string BlendPathCollapse(const std::string &path) {
    if (path.empty()) {
        return {};
    }
    const bool absUnix = path[0] == '/';
    std::string drive;
    size_t start = 0;
    if (path.size() >= 2 && std::isalpha(static_cast<unsigned char>(path[0])) && path[1] == ':') {
        drive.assign(path, 0, 2);
        start = 2;
        if (start < path.size() && path[start] == '/') {
            ++start;
        }
    } else if (absUnix) {
        start = 1;
    }

    std::vector<std::string> parts;
    for (size_t i = start; i <= path.size(); ++i) {
        if (i == path.size() || path[i] == '/') {
            if (i > start) {
                const std::string seg(path, start, i - start);
                if (seg == ".") {
                    // skip
                } else if (seg == "..") {
                    if (!parts.empty() && parts.back() != "..") {
                        parts.pop_back();
                    } else if (!absUnix && drive.empty()) {
                        parts.push_back(seg);
                    }
                    // absolute: ".." above root is dropped
                } else {
                    parts.push_back(seg);
                }
            }
            start = i + 1;
        }
    }

    std::string out = drive;
    if (absUnix || (!drive.empty() && path.size() > 2 && (path[2] == '/' || path[2] == '\\'))) {
        out.push_back('/');
    }
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i != 0 || (!out.empty() && out.back() != '/')) {
            if (!out.empty() && out.back() != '/') {
                out.push_back('/');
            }
        }
        out += parts[i];
    }
    if (out.empty()) {
        return absUnix ? std::string("/") : std::string();
    }
    return out;
}

inline std::string BlendPathJoin(const std::string &dir, const std::string &file) {
    if (dir.empty()) {
        return file;
    }
    if (file.empty()) {
        return dir;
    }
    if (dir.back() == '/') {
        return dir + file;
    }
    return dir + "/" + file;
}

/**
 * Path of `toPath` relative to directory `fromDir`.
 * Both should use '/' and be collapsed. Returns empty when no common root.
 */
inline std::string BlendPathMakeRelative(const std::string &fromDir, const std::string &toPath) {
    if (toPath.empty()) {
        return {};
    }
    if (fromDir.empty()) {
        return toPath;
    }

    auto split = [](const std::string &p) {
        std::vector<std::string> parts;
        size_t start = 0;
        // Keep Windows drive as first segment when present.
        if (p.size() >= 2 && std::isalpha(static_cast<unsigned char>(p[0])) && p[1] == ':') {
            parts.emplace_back(p, 0, 2);
            start = 2;
            if (start < p.size() && p[start] == '/') {
                ++start;
            }
        } else if (!p.empty() && p[0] == '/') {
            start = 1;
        }
        for (size_t i = start; i <= p.size(); ++i) {
            if (i == p.size() || p[i] == '/') {
                if (i > start) {
                    parts.emplace_back(p, start, i - start);
                }
                start = i + 1;
            }
        }
        return parts;
    };

    const std::vector<std::string> base = split(fromDir);
    const std::vector<std::string> dest = split(toPath);
    if (!base.empty() && !dest.empty() && base[0].size() == 2 && base[0][1] == ':' &&
            (dest[0].size() != 2 || dest[0][1] != ':' || base[0][0] != dest[0][0])) {
        // Different Windows drives - cannot relativize.
        return {};
    }

    size_t common = 0;
    while (common < base.size() && common < dest.size() && base[common] == dest[common]) {
        ++common;
    }
    // Absolute unix paths with no shared prefix (different roots) -> fail.
    if (common == 0 && !fromDir.empty() && fromDir[0] == '/' && !toPath.empty() && toPath[0] == '/') {
        // still ok to emit ../ from root mismatch via remaining base parts
    }

    std::string out;
    for (size_t i = common; i < base.size(); ++i) {
        if (!out.empty()) {
            out.push_back('/');
        }
        out += "..";
    }
    for (size_t i = common; i < dest.size(); ++i) {
        if (!out.empty()) {
            out.push_back('/');
        }
        out += dest[i];
    }
    return out;
}

/**
 * Resolve a DNA filepath against the owning .blend directory.
 * `//rel` joins `sourceBlendDir/rel` and collapses "."/".."; absolute paths
 * collapse in place; other relative paths join like `//`. Result uses '/'.
 */
inline std::string BlendResolveAgainstBlendDir(const std::string &sourceBlendDir, const char *dnaPath) {
    if (dnaPath == nullptr || dnaPath[0] == '\0') {
        return {};
    }
    std::string p(dnaPath);
    BlendPathUnifySeparators(p);

    const bool blendRel = p.size() >= 2 && p[0] == '/' && p[1] == '/';
    if (blendRel) {
        p = p.substr(2);
    }

    if (!blendRel && BlendPathIsAbsolute(p)) {
        return BlendPathCollapse(p);
    }

    std::string source = sourceBlendDir;
    BlendPathUnifySeparators(source);
    source = BlendPathCollapse(source);
    if (source.empty()) {
        return BlendPathCollapse(p);
    }
    return BlendPathCollapse(BlendPathJoin(source, p));
}

/**
 * Emit an external Image filepath so the Host can resolve it against the
 * *host* .blend directory (classroom.blend), not the linked lib directory.
 *
 * DNA `//` paths are relative to `sourceBlendDir` (the .blend that owns the ID).
 * Result uses '/' separators. Absolute DNA paths stay absolute when they cannot
 * be made relative to the host (Presence - no invent).
 */
inline std::string BlendEmitHostRelativeExternalPath(
        const std::string &hostBlendDir,
        const std::string &sourceBlendDir,
        const char *dnaPath) {
    const std::string resolved = BlendResolveAgainstBlendDir(sourceBlendDir, dnaPath);
    if (resolved.empty()) {
        return {};
    }
    if (hostBlendDir.empty()) {
        // No host rematerialize (e.g. MeshCache open path): return joined/collapsed.
        return resolved;
    }

    std::string host = hostBlendDir;
    BlendPathUnifySeparators(host);
    host = BlendPathCollapse(host);
    const std::string rel = BlendPathMakeRelative(host, resolved);
    if (!rel.empty()) {
        return rel;
    }
    // Could not relativize - Presence: keep resolved (often absolute).
    return resolved;
}

} // namespace Blender
} // namespace Assimp

#endif // INCLUDED_AI_BLEND_PATH_H
