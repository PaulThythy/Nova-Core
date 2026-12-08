#include <glm/gtc/matrix_transform.hpp>

#include "Math/AABB.h"
#include "Math/Ray.h"
#include "Math/Transform.h"
#include "TestHelpers.h"

using namespace Nova::Core::Math;
using Nova::Tests::ApproxEqual;

TEST_SUITE("Math") {

    TEST_CASE("AABB center, extents and expansion") {
        AABB box({ -1.0f, 0.0f, 2.0f }, { 3.0f, 4.0f, 6.0f });
        CHECK(ApproxEqual(box.GetCenter(), { 1.0f, 2.0f, 4.0f }));
        CHECK(ApproxEqual(box.GetExtents(), { 2.0f, 2.0f, 2.0f }));

        box.Expand({ 10.0f, -5.0f, 4.0f });
        CHECK(ApproxEqual(box.m_Min, { -1.0f, -5.0f, 2.0f }));
        CHECK(ApproxEqual(box.m_Max, { 10.0f, 4.0f, 6.0f }));

        box.Merge(AABB({ -20.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }));
        CHECK(box.m_Min.x == doctest::Approx(-20.0f));
        CHECK(box.m_Min.z == doctest::Approx(0.0f));
    }

    TEST_CASE("Ray / AABB slab intersection") {
        const AABB unit({ -0.5f, -0.5f, -0.5f }, { 0.5f, 0.5f, 0.5f });

        float tMin = 0.0f;
        float tMax = 0.0f;
        REQUIRE(unit.IntersectRay(Ray({ 0.0f, 0.0f, 5.0f }, { 0.0f, 0.0f, -1.0f }), tMin, tMax));
        CHECK(tMin == doctest::Approx(4.5f));
        CHECK(tMax == doctest::Approx(5.5f));

        CHECK_FALSE(unit.IntersectRay(Ray({ 2.0f, 0.0f, 5.0f }, { 0.0f, 0.0f, -1.0f })));
        CHECK_FALSE(unit.IntersectRay(Ray({ 0.0f, 0.0f, 5.0f }, { 0.0f, 0.0f, 1.0f })));
    }

    TEST_CASE("Ray direction is normalized") {
        const Ray ray({ 0.0f, 0.0f, 0.0f }, { 0.0f, 3.0f, 4.0f });
        CHECK(glm::length(ray.m_Direction) == doctest::Approx(1.0f));
        CHECK(ApproxEqual(ray.At(5.0f), { 0.0f, 3.0f, 4.0f }));
    }

    TEST_CASE("TransformAABB stays axis-aligned and grows under rotation") {
        const AABB unit({ -0.5f, -0.5f, -0.5f }, { 0.5f, 0.5f, 0.5f });

        const AABB moved = TransformAABB(unit, glm::translate(glm::mat4(1.0f), { 10.0f, 0.0f, 0.0f }));
        CHECK(ApproxEqual(moved.GetCenter(), { 10.0f, 0.0f, 0.0f }));
        CHECK(ApproxEqual(moved.GetExtents(), { 0.5f, 0.5f, 0.5f }));

        const AABB rotated = TransformAABB(unit, glm::rotate(glm::mat4(1.0f), glm::radians(45.0f), { 0.0f, 1.0f, 0.0f }));
        const float halfDiagonal = 0.5f * glm::sqrt(2.0f);
        CHECK(rotated.GetExtents().x == doctest::Approx(halfDiagonal));
        CHECK(rotated.GetExtents().y == doctest::Approx(0.5f));
        CHECK(rotated.GetExtents().z == doctest::Approx(halfDiagonal));
    }

    TEST_CASE("AABBToModelMatrix maps the unit cube onto the bounds") {
        const AABB bounds({ 1.0f, 2.0f, 3.0f }, { 3.0f, 6.0f, 4.0f });
        const glm::mat4 model = AABBToModelMatrix(bounds);
        const AABB mapped = TransformAABB(AABB({ -0.5f, -0.5f, -0.5f }, { 0.5f, 0.5f, 0.5f }), model);
        CHECK(ApproxEqual(mapped.m_Min, bounds.m_Min));
        CHECK(ApproxEqual(mapped.m_Max, bounds.m_Max));
    }

    TEST_CASE("DecomposeMatrixToTRS round-trips a TRS matrix") {
        const glm::vec3 translation{ 1.0f, -2.0f, 3.0f };
        const glm::quat rotation = glm::angleAxis(glm::radians(30.0f), glm::normalize(glm::vec3(1.0f, 1.0f, 0.0f)));
        const glm::vec3 scale{ 2.0f, 0.5f, 1.5f };
        const glm::mat4 matrix = glm::translate(glm::mat4(1.0f), translation) * glm::mat4_cast(rotation) * glm::scale(glm::mat4(1.0f), scale);

        glm::vec3 outT{};
        glm::quat outR{};
        glm::vec3 outS{};
        DecomposeMatrixToTRS(matrix, outT, outR, outS);

        CHECK(ApproxEqual(outT, translation));
        CHECK(ApproxEqual(outS, scale));
        CHECK(glm::abs(glm::dot(outR, rotation)) == doctest::Approx(1.0f));
    }
}