#include <algorithm>
#include <string>
#include <vector>

#include "Renderer/RHI/RHI_RenderGraphBuilder.h"
#include "Renderer/RHI/RHI_RenderGraphCompiler.h"
#include "TestHelpers.h"

namespace RHI = Nova::Core::Renderer::RHI;

namespace {

    RHI::RHI_TextureDesc ColorDesc() {
        return { 64, 64, RHI::RHI_TextureFormat::RGBA8, RHI::RHI_TextureUsage::ColorAttachment | RHI::RHI_TextureUsage::Sampled };
    }

    std::vector<std::string> ExecutionOrder(const RHI::RHI_RenderGraphBuilder& builder, bool* outValid = nullptr) {
        const RHI::RHI_CompiledRenderGraph compiled = RHI::RHI_RenderGraphCompiler::Compile(builder.GetData());
        if (outValid)
            *outValid = compiled.m_Valid;

        std::vector<std::string> names;
        for (size_t index : compiled.m_ExecutionOrder)
            names.push_back(compiled.m_Data.m_Passes[index].m_Name);
        return names;
    }

    size_t IndexOf(const std::vector<std::string>& order, const std::string& name) {
        return static_cast<size_t>(std::find(order.begin(), order.end(), name) - order.begin());
    }

    void NoOp(RHI::IPassContext&) {}

} // namespace

TEST_SUITE("RenderGraph") {

    TEST_CASE("Read-after-write chains execute in dependency order") {
        RHI::RHI_RenderGraphBuilder fg;
        const auto a = fg.CreateTexture(ColorDesc());
        const auto b = fg.CreateTexture(ColorDesc());

        fg.AddPass("Producer", [&](RHI::RHI_PassBuilder& p) { p.Write(a); }, NoOp);
        fg.AddPass("Filter", [&](RHI::RHI_PassBuilder& p) { p.Read(a); p.Write(b); }, NoOp);
        fg.AddPass("Consumer", [&](RHI::RHI_PassBuilder& p) { p.Read(b); }, NoOp);

        bool valid = false;
        const auto order = ExecutionOrder(fg, &valid);
        CHECK(valid);
        REQUIRE(order.size() == 3);
        CHECK(IndexOf(order, "Producer") < IndexOf(order, "Filter"));
        CHECK(IndexOf(order, "Filter") < IndexOf(order, "Consumer"));

        const auto& passes = fg.GetData().m_Passes;
        CHECK(std::find(passes[1].m_DependsOn.begin(), passes[1].m_DependsOn.end(), 0u) != passes[1].m_DependsOn.end());
    }

    TEST_CASE("A write after a read waits for the reader") {
        RHI::RHI_RenderGraphBuilder fg;
        const auto color = fg.CreateTexture(ColorDesc());

        fg.AddPass("Write1", [&](RHI::RHI_PassBuilder& p) { p.Write(color); }, NoOp);
        fg.AddPass("Read", [&](RHI::RHI_PassBuilder& p) { p.Read(color); }, NoOp);
        fg.AddPass("Write2", [&](RHI::RHI_PassBuilder& p) { p.Write(color); }, NoOp);

        const auto order = ExecutionOrder(fg);
        CHECK(IndexOf(order, "Write1") < IndexOf(order, "Read"));
        CHECK(IndexOf(order, "Read") < IndexOf(order, "Write2"));
    }

    TEST_CASE("SceneRenderer-style read+write passes keep declaration order") {
        // Mirrors SceneRenderer: Clear, extension passes and Scene all load the shared color/depth.
        RHI::RHI_RenderGraphBuilder fg;
        const auto color = fg.CreateTexture(ColorDesc());
        const auto depth = fg.CreateTexture({ 64, 64, RHI::RHI_TextureFormat::Depth32, RHI::RHI_TextureUsage::DepthAttachment });

        auto readWrite = [&](RHI::RHI_PassBuilder& p) { p.Read(color); p.Write(color); p.Read(depth); p.Write(depth); };
        fg.AddPass("Clear", [&](RHI::RHI_PassBuilder& p) { p.Write(color); p.Write(depth); }, NoOp);
        fg.AddPass("Grid", readWrite, NoOp);
        fg.AddPass("Scene", readWrite, NoOp);
        fg.AddPass("Outline", readWrite, NoOp);

        const auto order = ExecutionOrder(fg);
        CHECK(order == std::vector<std::string>{ "Clear", "Grid", "Scene", "Outline" });
    }

    TEST_CASE("Independent passes are all scheduled and present passes are flagged") {
        RHI::RHI_RenderGraphBuilder fg;
        const auto a = fg.CreateTexture(ColorDesc());
        const auto b = fg.CreateTexture(ColorDesc());
        const auto backbuffer = fg.ImportTexture(ColorDesc(), RHI::RHI_ResourceState::Present);

        fg.AddPass("A", [&](RHI::RHI_PassBuilder& p) { p.Write(a); }, NoOp);
        fg.AddPass("B", [&](RHI::RHI_PassBuilder& p) { p.Write(b); }, NoOp);
        fg.AddPass("UI", [&](RHI::RHI_PassBuilder& p) { p.Write(backbuffer); p.PresentOnly(); }, NoOp);

        const auto order = ExecutionOrder(fg);
        CHECK(order.size() == 3);
        CHECK(fg.GetData().m_Passes[2].m_PresentOnly);
        CHECK(fg.GetData().m_Textures[2].m_Imported);
    }
}