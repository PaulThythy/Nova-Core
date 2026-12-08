#ifndef TESTHELPERS_H
#define TESTHELPERS_H
#include <doctest/doctest.h>
#include <glm/glm.hpp>

namespace Nova::Tests {

    inline bool ApproxEqual(const glm::vec3& a, const glm::vec3& b, float epsilon = 1e-4f) {
        return glm::all(glm::lessThanEqual(glm::abs(a - b), glm::vec3(epsilon)));
    }

    inline bool ApproxEqual(const glm::mat4& a, const glm::mat4& b, float epsilon = 1e-4f) {
        for (int c = 0; c < 4; ++c) {
            if (!glm::all(glm::lessThanEqual(glm::abs(a[c] - b[c]), glm::vec4(epsilon))))
                return false;
        }
        return true;
    }

} // namespace Nova::Tests

#endif // TESTHELPERS_H