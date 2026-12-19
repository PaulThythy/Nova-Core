#ifndef YAMLCONVERSIONS_H
#define YAMLCONVERSIONS_H

#include <filesystem>

#include <glm/glm.hpp>
#include <yaml-cpp/yaml.h>

#include "Core/FileSystem.h"

// glm <-> YAML flow sequences (`[x, y, z]`). Declared in namespace YAML so ADL finds the emitters.
namespace YAML {

    template <>
    struct convert<glm::vec2> {
        static Node encode(const glm::vec2& v) {
            Node node;
            node.push_back(v.x);
            node.push_back(v.y);
            node.SetStyle(EmitterStyle::Flow);
            return node;
        }

        static bool decode(const Node& node, glm::vec2& v) {
            if (!node.IsSequence() || node.size() != 2)
                return false;
            v.x = node[0].as<float>();
            v.y = node[1].as<float>();
            return true;
        }
    };

    template <>
    struct convert<glm::vec3> {
        static Node encode(const glm::vec3& v) {
            Node node;
            node.push_back(v.x);
            node.push_back(v.y);
            node.push_back(v.z);
            node.SetStyle(EmitterStyle::Flow);
            return node;
        }

        static bool decode(const Node& node, glm::vec3& v) {
            if (!node.IsSequence() || node.size() != 3)
                return false;
            v.x = node[0].as<float>();
            v.y = node[1].as<float>();
            v.z = node[2].as<float>();
            return true;
        }
    };

    template <>
    struct convert<glm::vec4> {
        static Node encode(const glm::vec4& v) {
            Node node;
            node.push_back(v.x);
            node.push_back(v.y);
            node.push_back(v.z);
            node.push_back(v.w);
            node.SetStyle(EmitterStyle::Flow);
            return node;
        }

        static bool decode(const Node& node, glm::vec4& v) {
            if (!node.IsSequence() || node.size() != 4)
                return false;
            v.x = node[0].as<float>();
            v.y = node[1].as<float>();
            v.z = node[2].as<float>();
            v.w = node[3].as<float>();
            return true;
        }
    };

    inline Emitter& operator<<(Emitter& out, const glm::vec2& v) {
        return out << Flow << BeginSeq << v.x << v.y << EndSeq;
    }

    inline Emitter& operator<<(Emitter& out, const glm::vec3& v) {
        return out << Flow << BeginSeq << v.x << v.y << v.z << EndSeq;
    }

    inline Emitter& operator<<(Emitter& out, const glm::vec4& v) {
        return out << Flow << BeginSeq << v.x << v.y << v.z << v.w << EndSeq;
    }

    inline Emitter& operator<<(Emitter& out, const std::filesystem::path& p) {
        // string(), not generic_string(): libstdc++ collapses the "//" of `Name://`.
        if (Nova::Core::FileSystem::IsVirtualPath(p))
            return out << Nova::Core::FileSystem::Normalize(p).string();
        return out << p.generic_string();
    }

} // namespace YAML

namespace Nova::Core::Serialization {

    /** `node[key]` as T, or `fallback` when missing or ill-typed (older files keep loading). */
    template <typename T>
    T Read(const YAML::Node& node, const char* key, const T& fallback) {
        if (!node)
            return fallback;
        const YAML::Node value = node[key];
        if (!value)
            return fallback;
        try {
            return value.as<T>();
        } catch (const YAML::Exception&) {
            return fallback;
        }
    }

} // namespace Nova::Core::Serialization

#endif // YAMLCONVERSIONS_H