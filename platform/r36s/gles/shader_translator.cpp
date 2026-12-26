#include "shader_translator.h"

#include <algorithm>
#include <exception>
#include <unordered_set>
#include <utility>

#include <spirv_glsl.hpp>

namespace rex::graphics::gles {
namespace {

template <typename ResourceList>
std::vector<spirv_cross::Resource> SortResources(const ResourceList& resources,
                                                 const spirv_cross::CompilerGLSL& compiler) {
  std::vector<spirv_cross::Resource> sorted(resources.begin(), resources.end());
  std::sort(sorted.begin(), sorted.end(), [&compiler](const auto& a, const auto& b) {
    const uint32_t a_set = compiler.get_decoration(a.id, spv::DecorationDescriptorSet);
    const uint32_t b_set = compiler.get_decoration(b.id, spv::DecorationDescriptorSet);
    if (a_set != b_set) {
      return a_set < b_set;
    }
    const uint32_t a_binding = compiler.get_decoration(a.id, spv::DecorationBinding);
    const uint32_t b_binding = compiler.get_decoration(b.id, spv::DecorationBinding);
    if (a_binding != b_binding) {
      return a_binding < b_binding;
    }
    return compiler.get_name(a.id) < compiler.get_name(b.id);
  });
  return sorted;
}

bool RemapResources(const std::vector<spirv_cross::Resource>& resources,
                    spirv_cross::CompilerGLSL& compiler, GlesShaderResourceKind kind,
                    uint32_t max_bindings, std::vector<GlesShaderBinding>& output,
                    std::string& diagnostic) {
  if (resources.size() > max_bindings) {
    diagnostic = "GL resource binding limit exceeded";
    return false;
  }

  uint32_t next_binding = 0;
  for (const auto& resource : resources) {
    const uint32_t descriptor_set =
        compiler.get_decoration(resource.id, spv::DecorationDescriptorSet);
    const uint32_t source_binding =
        compiler.get_decoration(resource.id, spv::DecorationBinding);
    compiler.unset_decoration(resource.id, spv::DecorationDescriptorSet);
    compiler.set_decoration(resource.id, spv::DecorationBinding, next_binding);
    output.push_back({kind, compiler.get_name(resource.id), descriptor_set, source_binding,
                      next_binding});
    ++next_binding;
  }
  return true;
}

bool HasResourceExtensions(const std::vector<std::string>& supported,
                           const std::string& required) {
  return std::find(supported.begin(), supported.end(), required) != supported.end();
}

}  // namespace

bool GlesShaderTranslator::Translate(std::span<const uint32_t> spirv,
                                     spv::ExecutionModel expected_stage,
                                     const GlesShaderLimits& limits,
                                     GlesTranslatedShader& output,
                                     std::string& diagnostic) const {
  output = {};
  diagnostic.clear();

  if (spirv.size() < 5 || spirv.front() != 0x07230203u) {
    diagnostic = "Invalid or truncated SPIR-V module";
    return false;
  }

  try {
    std::vector<uint32_t> module(spirv.begin(), spirv.end());
    spirv_cross::CompilerGLSL compiler(std::move(module));

    const auto entry_points = compiler.get_entry_points_and_stages();
    auto selected_entry = entry_points.end();
    for (auto it = entry_points.begin(); it != entry_points.end(); ++it) {
      if (it->execution_model == expected_stage) {
        if (selected_entry != entry_points.end()) {
          diagnostic = "SPIR-V module has multiple entry points for the requested stage";
          return false;
        }
        selected_entry = it;
      }
    }
    if (selected_entry == entry_points.end()) {
      diagnostic = "SPIR-V module does not contain the requested shader stage";
      return false;
    }
    compiler.set_entry_point(selected_entry->name, selected_entry->execution_model);

    // GLES has combined sampler objects, unlike the separate image/sampler
    // resources emitted by the upstream Vulkan-oriented translator.
    compiler.build_dummy_sampler_for_combined_images();
    compiler.build_combined_image_samplers();
    const auto resources = compiler.get_shader_resources();

    if (!resources.atomic_counters.empty() || !resources.subpass_inputs.empty() ||
        !resources.acceleration_structures.empty() || !resources.tensors.empty() ||
        !resources.shader_record_buffers.empty()) {
      diagnostic = "SPIR-V uses a resource class not supported by the initial GLES backend";
      return false;
    }

    auto uniform_buffers = SortResources(resources.uniform_buffers, compiler);
    auto push_constants = SortResources(resources.push_constant_buffers, compiler);
    uniform_buffers.insert(uniform_buffers.end(), push_constants.begin(), push_constants.end());
    auto storage_buffers = SortResources(resources.storage_buffers, compiler);
    auto storage_images = SortResources(resources.storage_images, compiler);
    auto sampled_images = SortResources(resources.sampled_images, compiler);

    const uint32_t stage_storage_limit =
        expected_stage == spv::ExecutionModelVertex
            ? limits.vertex_storage_buffer_bindings
            : expected_stage == spv::ExecutionModelFragment
                  ? limits.fragment_storage_buffer_bindings
                  : limits.storage_buffer_bindings;
    const uint32_t stage_texture_limit =
        expected_stage == spv::ExecutionModelVertex
            ? limits.vertex_texture_units
            : expected_stage == spv::ExecutionModelFragment
                  ? limits.fragment_texture_units
                  : limits.texture_units;
    const uint32_t stage_image_limit =
        expected_stage == spv::ExecutionModelVertex
            ? limits.vertex_image_units
            : expected_stage == spv::ExecutionModelFragment
                  ? limits.fragment_image_units
                  : limits.image_units;
    if (!RemapResources(uniform_buffers, compiler, GlesShaderResourceKind::kUniformBuffer,
                        limits.uniform_buffer_bindings, output.bindings, diagnostic) ||
        !RemapResources(storage_buffers, compiler, GlesShaderResourceKind::kStorageBuffer,
                        stage_storage_limit, output.bindings, diagnostic) ||
        !RemapResources(storage_images, compiler, GlesShaderResourceKind::kStorageImage,
                        stage_image_limit, output.bindings, diagnostic)) {
      return false;
    }

    std::unordered_set<uint32_t> combined_ids;
    uint32_t texture_binding = 0;
    for (const auto& combined : compiler.get_combined_image_samplers()) {
      if (texture_binding >= stage_texture_limit) {
        diagnostic = "GL texture-unit limit exceeded by combined image samplers";
        return false;
      }
      combined_ids.insert(combined.combined_id);
      const uint32_t descriptor_set =
          compiler.get_decoration(combined.combined_id, spv::DecorationDescriptorSet);
      const uint32_t source_binding =
          compiler.get_decoration(combined.combined_id, spv::DecorationBinding);
      compiler.unset_decoration(combined.combined_id, spv::DecorationDescriptorSet);
      compiler.set_decoration(combined.combined_id, spv::DecorationBinding, texture_binding);
      compiler.set_name(combined.combined_id,
                        "r36s_combined_sampler_" + std::to_string(texture_binding));
      output.bindings.push_back({GlesShaderResourceKind::kSampledImage,
                                 compiler.get_name(combined.combined_id), descriptor_set,
                                 source_binding, texture_binding});
      ++texture_binding;
    }

    std::vector<spirv_cross::Resource> standalone_sampled_images;
    for (const auto& resource : sampled_images) {
      if (!combined_ids.contains(resource.id)) {
        standalone_sampled_images.push_back(resource);
      }
    }
    const size_t first_standalone_binding = output.bindings.size();
    if (!RemapResources(standalone_sampled_images, compiler,
                        GlesShaderResourceKind::kSampledImage,
                        stage_texture_limit - texture_binding, output.bindings, diagnostic)) {
      return false;
    }
    for (size_t i = first_standalone_binding; i < output.bindings.size(); ++i) {
      output.bindings[i].gl_binding += texture_binding;
    }

    spirv_cross::CompilerGLSL::Options options;
    options.version = 320;
    options.es = true;
    options.vulkan_semantics = false;
    options.emit_push_constant_as_uniform_buffer = true;
    options.vertex.fixup_clipspace = limits.fixup_clipspace;
    options.vertex.flip_vert_y = limits.flip_vert_y;
    compiler.set_common_options(options);

    output.source = compiler.compile();
    if (output.source.empty()) {
      diagnostic = "SPIRV-Cross produced an empty GLSL ES shader";
      return false;
    }

    for (const auto& extension : compiler.get_required_extensions()) {
      output.required_extensions.push_back(extension);
      if (!HasResourceExtensions(limits.supported_extensions, extension)) {
        diagnostic = "Required GLES extension is unavailable: " + extension;
        output = {};
        return false;
      }
    }
    return true;
  } catch (const std::exception& error) {
    diagnostic = error.what();
    output = {};
    return false;
  } catch (...) {
    diagnostic = "Unknown SPIRV-Cross translation failure";
    output = {};
    return false;
  }
}

}  // namespace rex::graphics::gles
