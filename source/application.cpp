#include "application.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include <imgui.h>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include "graphics_internal.hpp"
#include "scene.hpp"
#include "scene_ui.hpp"

namespace application {

namespace {

using graphics::internal::context;
using lab::Vertex;
using lab::SceneUniforms;
using lab::ModelUniforms;
using lab::PushConstants;

constexpr uint32_t kModelCount = lab::kModelCount;
constexpr uint32_t kCubeCount = lab::kCubeCount;
constexpr uint32_t kFloorModelIndex = lab::kFloorModelIndex;
constexpr uint32_t kWallModelIndex = lab::kWallModelIndex;
constexpr uint32_t kTextureCount = lab::kTextureCount;
constexpr uint32_t kShadowMapSize = 2048;

lab::Mesh mesh;
lab::Mesh floor_mesh;
lab::Mesh wall_mesh;
lab::Scene scene;

VkShaderModule vk_vertex_shader;
VkShaderModule vk_fragment_shader;
VkPipelineLayout vk_pipeline_layout;
VkPipeline vk_pipeline;
VkPipeline vk_shadow_pipeline;

VkBuffer vk_vertex_buffer;
VmaAllocation vk_vertex_buffer_allocation;

VkBuffer vk_index_buffer;
VmaAllocation vk_index_buffer_allocation;

VkBuffer vk_floor_vertex_buffer;
VmaAllocation vk_floor_vertex_buffer_allocation;
VkBuffer vk_floor_index_buffer;
VmaAllocation vk_floor_index_buffer_allocation;

VkBuffer vk_wall_vertex_buffer;
VmaAllocation vk_wall_vertex_buffer_allocation;
VkBuffer vk_wall_index_buffer;
VmaAllocation vk_wall_index_buffer_allocation;

struct Texture {
	VkImage image;
	VmaAllocation allocation;
	VkImageView view;
};

Texture vk_textures[kTextureCount];

Texture vk_specular_texture;
Texture vk_emissive_texture;

VkSampler vk_sampler;
VkSampler vk_shadow_sampler;

struct ShadowMap {
    VkImage image = VK_NULL_HANDLE;
    VmaAllocation allocation = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    bool initialized = false;
};

ShadowMap vk_directional_shadow_map;
ShadowMap vk_spot_shadow_map;
VkFormat vk_shadow_format = VK_FORMAT_UNDEFINED;

VkCommandPool vk_transfer_command_pool;

VkDescriptorSetLayout vk_descriptor_set_layout_scene;
VkDescriptorSetLayout vk_descriptor_set_layout_material;
VkDescriptorPool vk_descriptor_pool;

VkBuffer vk_uniform_buffer_scene;
VmaAllocation vk_uniform_buffer_scene_allocation;
SceneUniforms* vk_uniform_buffer_scene_memory;
VkDescriptorSet vk_descriptor_set_scene;

VkBuffer vk_uniform_buffer_model;
VmaAllocation vk_uniform_buffer_model_allocation;
uint8_t* vk_uniform_buffer_model_memory;
VkDeviceSize vk_uniform_buffer_model_stride;

VkDescriptorSet vk_descriptor_set_material[kTextureCount];

VkShaderModule loadShaderModule(const char path[]) {
	std::ifstream file(path, std::ios::binary | std::ios::ate);
	if (!file) {
		std::cerr << "Failed to open shader file " << path
				  << " (run the app from the project root)\n";
		return nullptr;
	}

	const size_t size = file.tellg();
	std::vector<uint32_t> buffer(size / sizeof(uint32_t));

	file.seekg(0);
	file.read(reinterpret_cast<char*>(buffer.data()), size);
	file.close();

	VkShaderModuleCreateInfo info{
		.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
		.codeSize = size,
		.pCode = buffer.data(),
	};

	VkShaderModule result;
	if (vkCreateShaderModule(context.device, &info, nullptr, &result) != VK_SUCCESS) {
		return nullptr;
	}

	return result;
}

bool createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkBuffer& buffer,
				  VmaAllocation& allocation, void** memory) {
	const VkBufferCreateInfo buffer_info = {
		.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
		.size = size,
		.usage = usage,
		.sharingMode = VK_SHARING_MODE_EXCLUSIVE,
	};

	const VmaAllocationCreateInfo allocation_info = {
		.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT |
				 VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT,
		.usage = VMA_MEMORY_USAGE_AUTO,
	};

	if (vmaCreateBuffer(context.allocator, &buffer_info, &allocation_info,
						&buffer, &allocation, nullptr) != VK_SUCCESS) {
		std::cerr << "Failed to create and allocate buffer\n";
		return false;
	}

	if (vmaMapMemory(context.allocator, allocation, memory) != VK_SUCCESS) {
		std::cerr << "Failed to map buffer memory\n";
		return false;
	}

	return true;
}

VkCommandBuffer beginOneTimeCommands() {
	const VkCommandBufferAllocateInfo allocate_info = {
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
		.commandPool = vk_transfer_command_pool,
		.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
		.commandBufferCount = 1,
	};

	VkCommandBuffer command_buffer;
	vkAllocateCommandBuffers(context.device, &allocate_info, &command_buffer);

	const VkCommandBufferBeginInfo begin_info = {
		.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
		.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
	};

	vkBeginCommandBuffer(command_buffer, &begin_info);
	return command_buffer;
}

void endOneTimeCommands(VkCommandBuffer command_buffer) {
	vkEndCommandBuffer(command_buffer);

	const VkSubmitInfo submit = {
		.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
		.commandBufferCount = 1,
		.pCommandBuffers = &command_buffer,
	};

	vkQueueSubmit(context.graphics_queue, 1, &submit, VK_NULL_HANDLE);
	vkQueueWaitIdle(context.graphics_queue);

	vkFreeCommandBuffers(context.device, vk_transfer_command_pool, 1, &command_buffer);
}

bool createDeviceBuffer(const void* data, VkDeviceSize size, VkBufferUsageFlags usage,
						VkBuffer& buffer, VmaAllocation& allocation) {
	VkBuffer staging_buffer;
	VmaAllocation staging_allocation;
	void* staging_memory;

	if (!createBuffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
					  staging_buffer, staging_allocation, &staging_memory)) {
		return false;
	}

	memcpy(staging_memory, data, size_t(size));
	vmaFlushAllocation(context.allocator, staging_allocation, 0, VK_WHOLE_SIZE);

	const VkBufferCreateInfo buffer_info = {
		.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
		.size = size,
		.usage = usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
		.sharingMode = VK_SHARING_MODE_EXCLUSIVE,
	};

	const VmaAllocationCreateInfo allocation_info = {
		.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE,
	};

	if (vmaCreateBuffer(context.allocator, &buffer_info, &allocation_info,
						&buffer, &allocation, nullptr) != VK_SUCCESS) {
		std::cerr << "Failed to create device-local buffer\n";
		vmaUnmapMemory(context.allocator, staging_allocation);
		vmaDestroyBuffer(context.allocator, staging_buffer, staging_allocation);
		return false;
	}

	VkCommandBuffer command_buffer = beginOneTimeCommands();

	const VkBufferCopy region = { .srcOffset = 0, .dstOffset = 0, .size = size };
	vkCmdCopyBuffer(command_buffer, staging_buffer, buffer, 1, &region);

	endOneTimeCommands(command_buffer);

	vmaUnmapMemory(context.allocator, staging_allocation);
	vmaDestroyBuffer(context.allocator, staging_buffer, staging_allocation);
	return true;
}

bool createTexture(const char* path, Texture& texture, VkFormat format) {
	int width, height, channels;
	stbi_uc* pixels = stbi_load(path, &width, &height, &channels, STBI_rgb_alpha);
	if (!pixels) {
		std::cerr << "Failed to load image " << path
				  << " (run the app from the project root)\n";
		return false;
	}

	const VkDeviceSize size = VkDeviceSize(width) * VkDeviceSize(height) * 4;

	VkBuffer staging_buffer;
	VmaAllocation staging_allocation;
	void* staging_memory;

	if (!createBuffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
					  staging_buffer, staging_allocation, &staging_memory)) {
		stbi_image_free(pixels);
		return false;
	}

	memcpy(staging_memory, pixels, size_t(size));
	vmaFlushAllocation(context.allocator, staging_allocation, 0, VK_WHOLE_SIZE);
	stbi_image_free(pixels);

	const VkImageCreateInfo image_info = {
		.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
		.imageType = VK_IMAGE_TYPE_2D,
		.format = format,
		.extent = { uint32_t(width), uint32_t(height), 1 },
		.mipLevels = 1,
		.arrayLayers = 1,
		.samples = VK_SAMPLE_COUNT_1_BIT,
		.tiling = VK_IMAGE_TILING_OPTIMAL,
		.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
		.sharingMode = VK_SHARING_MODE_EXCLUSIVE,
		.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
	};

	const VmaAllocationCreateInfo allocation_info = {
		.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE,
	};

	if (vmaCreateImage(context.allocator, &image_info, &allocation_info,
					   &texture.image, &texture.allocation, nullptr) != VK_SUCCESS) {
		std::cerr << "Failed to create image for " << path << '\n';
		vmaUnmapMemory(context.allocator, staging_allocation);
		vmaDestroyBuffer(context.allocator, staging_buffer, staging_allocation);
		return false;
	}

	const VkImageSubresourceRange subresource_range = {
		.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
		.baseMipLevel = 0,
		.levelCount = 1,
		.baseArrayLayer = 0,
		.layerCount = 1,
	};

	VkCommandBuffer command_buffer = beginOneTimeCommands();

	const VkImageMemoryBarrier to_transfer = {
		.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
		.srcAccessMask = 0,
		.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
		.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
		.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.image = texture.image,
		.subresourceRange = subresource_range,
	};

	vkCmdPipelineBarrier(command_buffer,
						 VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
						 0, 0, nullptr, 0, nullptr, 1, &to_transfer);

	const VkBufferImageCopy region = {
		.bufferOffset = 0,
		.bufferRowLength = 0,
		.bufferImageHeight = 0,
		.imageSubresource = {
			.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
			.mipLevel = 0,
			.baseArrayLayer = 0,
			.layerCount = 1,
		},
		.imageOffset = { 0, 0, 0 },
		.imageExtent = { uint32_t(width), uint32_t(height), 1 },
	};

	vkCmdCopyBufferToImage(command_buffer, staging_buffer, texture.image,
						   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

	const VkImageMemoryBarrier to_shader_read = {
		.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
		.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
		.dstAccessMask = VK_ACCESS_SHADER_READ_BIT,
		.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.image = texture.image,
		.subresourceRange = subresource_range,
	};

	vkCmdPipelineBarrier(command_buffer,
						 VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
						 0, 0, nullptr, 0, nullptr, 1, &to_shader_read);

	endOneTimeCommands(command_buffer);

	vmaUnmapMemory(context.allocator, staging_allocation);
	vmaDestroyBuffer(context.allocator, staging_buffer, staging_allocation);

	const VkImageViewCreateInfo view_info = {
		.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
		.image = texture.image,
		.viewType = VK_IMAGE_VIEW_TYPE_2D,
		.format = format,
		.subresourceRange = subresource_range,
	};

	if (vkCreateImageView(context.device, &view_info, nullptr, &texture.view) != VK_SUCCESS) {
		std::cerr << "Failed to create image view for " << path << '\n';
		return false;
	}

	return true;
}

bool createShadowMapImage(ShadowMap& shadow_map) {
    const VkImageCreateInfo image_info = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = vk_shadow_format,
        .extent = { kShadowMapSize, kShadowMapSize, 1 },
        .mipLevels = 1,
        .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
    };
    const VmaAllocationCreateInfo allocation_info = {
        .usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE,
    };
    if (vmaCreateImage(context.allocator, &image_info, &allocation_info,
                       &shadow_map.image, &shadow_map.allocation, nullptr) != VK_SUCCESS) {
        std::cerr << "Failed to create shadow map image\n";
        return false;
    }

    const VkImageViewCreateInfo view_info = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = shadow_map.image,
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = vk_shadow_format,
        .subresourceRange = {
            .aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT,
            .baseMipLevel = 0,
            .levelCount = 1,
            .baseArrayLayer = 0,
            .layerCount = 1,
        },
    };
    if (vkCreateImageView(context.device, &view_info, nullptr, &shadow_map.view) != VK_SUCCESS) {
        std::cerr << "Failed to create shadow map image view\n";
        return false;
    }
    return true;
}

bool createShadowResources() {
    const VkFormat candidates[] = {
        VK_FORMAT_D32_SFLOAT,
        VK_FORMAT_D24_UNORM_S8_UINT,
        VK_FORMAT_D16_UNORM,
    };
    for (VkFormat candidate : candidates) {
        VkFormatProperties properties{};
        vkGetPhysicalDeviceFormatProperties(context.physical_device, candidate, &properties);
        const VkFormatFeatureFlags required = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT |
            VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
        if ((properties.optimalTilingFeatures & required) == required) {
            vk_shadow_format = candidate;
            break;
        }
    }
    if (vk_shadow_format == VK_FORMAT_UNDEFINED) {
        std::cerr << "No depth format supports both depth attachment and sampling\n";
        return false;
    }

    if (!createShadowMapImage(vk_directional_shadow_map) ||
        !createShadowMapImage(vk_spot_shadow_map)) {
        return false;
    }

    // Comparison sampler: the sampled depth is compared with the reference depth
    // supplied to sampler2DShadow in the fragment shader.
    const VkSamplerCreateInfo sampler_info = {
        .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .magFilter = VK_FILTER_NEAREST,
        .minFilter = VK_FILTER_NEAREST,
        .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
        .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
        .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
        .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
        .mipLodBias = 0.f,
        .anisotropyEnable = VK_FALSE,
        .compareEnable = VK_TRUE,
        .compareOp = VK_COMPARE_OP_LESS,
        .minLod = 0.f,
        .maxLod = 0.f,
        .borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE,
    };
    if (vkCreateSampler(context.device, &sampler_info, nullptr, &vk_shadow_sampler) != VK_SUCCESS) {
        std::cerr << "Failed to create comparison shadow sampler\n";
        return false;
    }
    return true;
}

void transitionShadowMapToAttachment(VkCommandBuffer command_buffer, ShadowMap& shadow_map) {
    const VkImageMemoryBarrier barrier = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask = shadow_map.initialized ? VK_ACCESS_SHADER_READ_BIT : 0,
        .dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
        .oldLayout = shadow_map.initialized
            ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL
            : VK_IMAGE_LAYOUT_UNDEFINED,
        .newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = shadow_map.image,
        .subresourceRange = {
            .aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT,
            .baseMipLevel = 0,
            .levelCount = 1,
            .baseArrayLayer = 0,
            .layerCount = 1,
        },
    };
    const VkPipelineStageFlags source_stage = shadow_map.initialized
        ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT
        : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    vkCmdPipelineBarrier(command_buffer, source_stage,
        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
        0, 0, nullptr, 0, nullptr, 1, &barrier);
}

void transitionShadowMapToReadOnly(VkCommandBuffer command_buffer, ShadowMap& shadow_map) {
    const VkImageMemoryBarrier barrier = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
        .dstAccessMask = VK_ACCESS_SHADER_READ_BIT,
        .oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
        .newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = shadow_map.image,
        .subresourceRange = {
            .aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT,
            .baseMipLevel = 0,
            .levelCount = 1,
            .baseArrayLayer = 0,
            .layerCount = 1,
        },
    };
    vkCmdPipelineBarrier(command_buffer,
        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        0, 0, nullptr, 0, nullptr, 1, &barrier);
    shadow_map.initialized = true;
}

void renderShadowMap(VkCommandBuffer command_buffer, ShadowMap& shadow_map, uint32_t light_index) {
    transitionShadowMapToAttachment(command_buffer, shadow_map);

    const VkClearValue clear_value = { .depthStencil = { 1.f, 0 } };
    const VkRenderingAttachmentInfo depth_attachment = {
        .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .imageView = shadow_map.view,
        .imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
        .resolveMode = VK_RESOLVE_MODE_NONE,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
        .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
        .clearValue = clear_value,
    };
    const VkRenderingInfo rendering_info = {
        .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
        .renderArea = { .offset = {0, 0}, .extent = {kShadowMapSize, kShadowMapSize} },
        .layerCount = 1,
        .viewMask = 0,
        .colorAttachmentCount = 0,
        .pColorAttachments = nullptr,
        .pDepthAttachment = &depth_attachment,
        .pStencilAttachment = nullptr,
    };
    vkCmdBeginRendering(command_buffer, &rendering_info);

    const VkViewport viewport = {
        .x = 0.f, .y = 0.f,
        .width = float(kShadowMapSize), .height = float(kShadowMapSize),
        .minDepth = 0.f, .maxDepth = 1.f,
    };
    const VkRect2D scissor = { .extent = {kShadowMapSize, kShadowMapSize} };
    vkCmdSetViewport(command_buffer, 0, 1, &viewport);
    vkCmdSetScissor(command_buffer, 0, 1, &scissor);

    vkCmdBindPipeline(command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, vk_shadow_pipeline);
    vkCmdSetDepthBias(command_buffer,
        scene.shadows.depth_bias_constant, 0.f, scene.shadows.depth_bias_slope);
    vkCmdBindDescriptorSets(command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
        vk_pipeline_layout, 0, 1, &vk_descriptor_set_scene, 0, nullptr);

    const VkDeviceSize vertex_buffer_offset = 0;
    vkCmdBindVertexBuffers(command_buffer, 0, 1, &vk_vertex_buffer, &vertex_buffer_offset);
    vkCmdBindIndexBuffer(command_buffer, vk_index_buffer, 0, VK_INDEX_TYPE_UINT32);

    // Only the three cubes cast shadows. The floor and wall receive them in the main pass.
    for (uint32_t i = 0; i < kCubeCount; ++i) {
        const lab::Model& model = scene.models[i];
        int texture = model.texture;
        if (texture < 0) texture = 0;
        if (texture >= int(kTextureCount)) texture = int(kTextureCount) - 1;
        const uint32_t dynamic_offset = uint32_t(i * vk_uniform_buffer_model_stride);
        vkCmdBindDescriptorSets(command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
            vk_pipeline_layout, 1, 1, &vk_descriptor_set_material[texture], 1, &dynamic_offset);

        const PushConstants push_constants = {
            .effect_enabled = 0u,
            .time = 0.f,
            .shadow_pass = 1u,
            .light_index = light_index,
        };
        vkCmdPushConstants(command_buffer, vk_pipeline_layout, VK_SHADER_STAGE_VERTEX_BIT,
            0, sizeof(push_constants), &push_constants);
        vkCmdDrawIndexed(command_buffer, uint32_t(mesh.indices.size()), 1, 0, 0, 0);
    }

    vkCmdEndRendering(command_buffer);
    transitionShadowMapToReadOnly(command_buffer, shadow_map);
}

void setupScene() {
    mesh = lab::makeHexahedron();
    floor_mesh = lab::makePlane(40.f, 32.f);
    wall_mesh = lab::makeWall(80.f, 7.f, 64.7f, 3.f);

    // Куб A: в центре, шахматная текстура
    lab::Model& a = scene.models[0];
    a.name = "Cube A - Checker";
    a.scale[0] = a.scale[1] = a.scale[2] = 1.5f;
    a.position[1] = 0.75f; // нижняя грань касается пола
    a.texture = 0;
    a.spin = true;

    // Куб B: слева, деревянная текстура
    lab::Model& b = scene.models[1];
    b.name = "Cube B - Wood";
    b.position[0] = -3.f;
    b.position[1] = 0.5f; // нижняя грань касается пола
    b.rotation[1] = 20.f;
    b.texture = 1;

    // Куб C: справа, анимированная водная текстура
    lab::Model& c = scene.models[2];
    c.name = "Cube C - Water";
    c.position[0] = 3.f;
    c.position[1] = 0.5f; // нижняя грань касается пола
    c.rotation[1] = -20.f;
    c.texture = 2;
    c.effect = true;

    // Отдельная модель пола с бетонной albedo-текстурой.
    lab::Model& floor = scene.models[kFloorModelIndex];
    floor.name = "Floor - Concrete";
    floor.texture = 3;
    floor.specular_strength = 0.f;
    floor.emissive_strength = 0.f;
    floor.spin = false;
    floor.effect = false;

    // Vertical concrete backdrop behind the cubes.
    lab::Model& wall = scene.models[kWallModelIndex];
    wall.name = "Back wall - Concrete";
    wall.position[2] = -9.f;
    wall.texture = 3;
    wall.specular_strength = 0.f;
    wall.emissive_strength = 0.f;
    wall.spin = false;
    wall.effect = false;
}

} // namespace

bool initialize() {
	setupScene();

	vk_vertex_shader = loadShaderModule("shaders/lab.vert.spv");
	if (!vk_vertex_shader) {
		std::cerr << "Failed to load Vulkan vertex shader from file\n";
		return false;
	}

	vk_fragment_shader = loadShaderModule("shaders/lab.frag.spv");
	if (!vk_fragment_shader) {
		std::cerr << "Failed to load Vulkan fragment shader from file\n";
		return false;
	}

	const VkCommandPoolCreateInfo transfer_pool_info = {
		.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
		.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT,
		.queueFamilyIndex = context.graphics_queue_index,
	};

	if (vkCreateCommandPool(context.device, &transfer_pool_info, nullptr,
							&vk_transfer_command_pool) != VK_SUCCESS) {
		std::cerr << "Failed to create command pool for transfers\n";
		return false;
	}

	if (!createDeviceBuffer(mesh.vertices.data(), mesh.vertices.size() * sizeof(Vertex),
							VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
							vk_vertex_buffer, vk_vertex_buffer_allocation)) {
		return false;
	}

	if (!createDeviceBuffer(mesh.indices.data(), mesh.indices.size() * sizeof(uint32_t),
							VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
							vk_index_buffer, vk_index_buffer_allocation)) {
		return false;
	}

	// У пола отдельная геометрия и собственные GPU-буферы.
	if (!createDeviceBuffer(floor_mesh.vertices.data(),
							floor_mesh.vertices.size() * sizeof(Vertex),
							VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
							vk_floor_vertex_buffer, vk_floor_vertex_buffer_allocation)) {
		return false;
	}

	if (!createDeviceBuffer(floor_mesh.indices.data(),
							floor_mesh.indices.size() * sizeof(uint32_t),
							VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
							vk_floor_index_buffer, vk_floor_index_buffer_allocation)) {
		return false;
	}

	// The vertical backdrop has its own geometry buffers.
	if (!createDeviceBuffer(wall_mesh.vertices.data(),
							wall_mesh.vertices.size() * sizeof(Vertex),
							VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
							vk_wall_vertex_buffer, vk_wall_vertex_buffer_allocation)) {
		return false;
	}

	if (!createDeviceBuffer(wall_mesh.indices.data(),
							wall_mesh.indices.size() * sizeof(uint32_t),
							VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
							vk_wall_index_buffer, vk_wall_index_buffer_allocation)) {
		return false;
	}

	for (uint32_t i = 0; i < kTextureCount; ++i) {
		const std::string path =
			std::string("textures/") + lab::kTextureNames[i] + ".png";

		if (!createTexture(
				path.c_str(),
				vk_textures[i],
				VK_FORMAT_R8G8B8A8_SRGB
			)) {
			return false;
		}
	}

	// Карта бликов: линейные данные.
	if (!createTexture(
			"textures/specular.jpg",
			vk_specular_texture,
			VK_FORMAT_R8G8B8A8_UNORM
		)) {
		return false;
	}

	// Карта самостоятельного свечения.
	if (!createTexture(
			"textures/emissive.jpg",
			vk_emissive_texture,
			VK_FORMAT_R8G8B8A8_SRGB
		)) {
		return false;
	}

	const VkSamplerCreateInfo sampler_info = {
		.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
		.magFilter = VK_FILTER_LINEAR,
		.minFilter = VK_FILTER_LINEAR,
		.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR,
		.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT,
		.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT,
		.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT,
		.maxLod = VK_LOD_CLAMP_NONE,
	};

	if (vkCreateSampler(context.device, &sampler_info, nullptr, &vk_sampler) != VK_SUCCESS) {
		std::cerr << "Failed to create sampler\n";
		return false;
	}

	if (!createShadowResources()) {
		return false;
	}

	if (!createBuffer((sizeof(SceneUniforms) + 0xf) & ~size_t(0xf), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
					  vk_uniform_buffer_scene, vk_uniform_buffer_scene_allocation,
					  (void**)&vk_uniform_buffer_scene_memory)) {
		return false;
	}

	VkPhysicalDeviceProperties physical_device_properties;
	vkGetPhysicalDeviceProperties(context.physical_device, &physical_device_properties);

	const VkDeviceSize min_alignment = physical_device_properties.limits.minUniformBufferOffsetAlignment;
	vk_uniform_buffer_model_stride = (sizeof(ModelUniforms) + min_alignment - 1) & ~(min_alignment - 1);

	if (!createBuffer(vk_uniform_buffer_model_stride * kModelCount, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
					  vk_uniform_buffer_model, vk_uniform_buffer_model_allocation,
					  (void**)&vk_uniform_buffer_model_memory)) {
		return false;
	}

	const VkDescriptorSetLayoutBinding scene_bindings[] = {
		{
			.binding = 0,
			.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
			.descriptorCount = 1,
			.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
		},
		{
			.binding = 1,
			.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
			.descriptorCount = 1,
			.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT,
		},
		{
			.binding = 2,
			.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
			.descriptorCount = 1,
			.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT,
		},
	};

	const VkDescriptorSetLayoutCreateInfo scene_layout = {
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
		.bindingCount = sizeof(scene_bindings) / sizeof(scene_bindings[0]),
		.pBindings = scene_bindings,
	};

	if (vkCreateDescriptorSetLayout(context.device, &scene_layout, nullptr,
									&vk_descriptor_set_layout_scene) != VK_SUCCESS) {
		std::cerr << "Failed to create descriptor set layout (scene)\n";
		return false;
	}

	const VkDescriptorSetLayoutBinding material_bindings[] = {
		{
			.binding = 0,
			.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,
			.descriptorCount = 1,
			.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
		},
		{
			.binding = 1,
			.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
			.descriptorCount = 1,
			.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT,
		},
		{
			.binding = 2,
			.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
			.descriptorCount = 1,
			.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT,
		},
		{
			.binding = 3,
			.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
			.descriptorCount = 1,
			.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT,
		},
	};

	const VkDescriptorSetLayoutCreateInfo material_layout = {
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
		.bindingCount = sizeof(material_bindings) / sizeof(material_bindings[0]),
		.pBindings = material_bindings,
	};

	if (vkCreateDescriptorSetLayout(context.device, &material_layout, nullptr,
									&vk_descriptor_set_layout_material) != VK_SUCCESS) {
		std::cerr << "Failed to create descriptor set layout (material)\n";
		return false;
	}

	const VkDescriptorPoolSize descriptor_pool_sizes[] = {
		{
			.type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
			.descriptorCount = 1,
		},
		{
			.type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,
			.descriptorCount = kTextureCount,
		},
		{
			.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
    		.descriptorCount = kTextureCount * 3 + 2,
		},
	};

	const VkDescriptorPoolCreateInfo descriptor_pool = {
		.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
		.maxSets = 1 + kTextureCount,
		.poolSizeCount = sizeof(descriptor_pool_sizes) / sizeof(descriptor_pool_sizes[0]),
		.pPoolSizes = descriptor_pool_sizes,
	};

	if (vkCreateDescriptorPool(context.device, &descriptor_pool, nullptr,
							   &vk_descriptor_pool) != VK_SUCCESS) {
		std::cerr << "Failed to create descriptor pool\n";
		return false;
	}

	{
		const VkDescriptorSetAllocateInfo descriptor_set = {
			.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
			.descriptorPool = vk_descriptor_pool,
			.descriptorSetCount = 1,
			.pSetLayouts = &vk_descriptor_set_layout_scene,
		};

		if (vkAllocateDescriptorSets(context.device, &descriptor_set,
									 &vk_descriptor_set_scene) != VK_SUCCESS) {
			std::cerr << "Failed to allocate descriptor set (scene)\n";
			return false;
		}
	}

	for (uint32_t i = 0; i < kTextureCount; ++i) {
		const VkDescriptorSetAllocateInfo descriptor_set = {
			.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
			.descriptorPool = vk_descriptor_pool,
			.descriptorSetCount = 1,
			.pSetLayouts = &vk_descriptor_set_layout_material,
		};

		if (vkAllocateDescriptorSets(context.device, &descriptor_set,
									 &vk_descriptor_set_material[i]) != VK_SUCCESS) {
			std::cerr << "Failed to allocate descriptor set (material #" << i << ")\n";
			return false;
		}
	}

	{
		const VkDescriptorBufferInfo scene_uniform_descriptor = {
			.buffer = vk_uniform_buffer_scene,
			.offset = 0,
			.range = sizeof(SceneUniforms),
		};
		const VkDescriptorImageInfo directional_shadow_descriptor = {
			.sampler = vk_shadow_sampler,
			.imageView = vk_directional_shadow_map.view,
			.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
		};
		const VkDescriptorImageInfo spot_shadow_descriptor = {
			.sampler = vk_shadow_sampler,
			.imageView = vk_spot_shadow_map.view,
			.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
		};

		const VkWriteDescriptorSet descriptor_writes[] = {
			{
				.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
				.dstSet = vk_descriptor_set_scene,
				.dstBinding = 0,
				.descriptorCount = 1,
				.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
				.pBufferInfo = &scene_uniform_descriptor,
			},
			{
				.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
				.dstSet = vk_descriptor_set_scene,
				.dstBinding = 1,
				.descriptorCount = 1,
				.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
				.pImageInfo = &directional_shadow_descriptor,
			},
			{
				.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
				.dstSet = vk_descriptor_set_scene,
				.dstBinding = 2,
				.descriptorCount = 1,
				.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
				.pImageInfo = &spot_shadow_descriptor,
			},
		};

		vkUpdateDescriptorSets(context.device,
							   sizeof(descriptor_writes) / sizeof(descriptor_writes[0]),
							   descriptor_writes, 0, nullptr);
	}

	for (uint32_t i = 0; i < kTextureCount; ++i) {
		const VkDescriptorBufferInfo model_uniform_descriptor = {
			.buffer = vk_uniform_buffer_model,
			.offset = 0,
			.range = sizeof(ModelUniforms),
		};

		const VkDescriptorImageInfo albedo_descriptor = {
			.sampler = vk_sampler,
			.imageView = vk_textures[i].view,
			.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		};

		const VkDescriptorImageInfo specular_descriptor = {
			.sampler = vk_sampler,
			.imageView = vk_specular_texture.view,
			.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		};

		const VkDescriptorImageInfo emissive_descriptor = {
			.sampler = vk_sampler,
			.imageView = vk_emissive_texture.view,
			.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
		};

		const VkWriteDescriptorSet descriptor_writes[] = {
			{
				.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
				.dstSet = vk_descriptor_set_material[i],
				.dstBinding = 0,
				.descriptorCount = 1,
				.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,
				.pBufferInfo = &model_uniform_descriptor,
			},
			{
				.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
				.dstSet = vk_descriptor_set_material[i],
				.dstBinding = 1,
				.descriptorCount = 1,
				.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
				.pImageInfo = &albedo_descriptor,
			},
			{
				.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
				.dstSet = vk_descriptor_set_material[i],
				.dstBinding = 2,
				.descriptorCount = 1,
				.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
				.pImageInfo = &specular_descriptor,
			},
			{
				.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
				.dstSet = vk_descriptor_set_material[i],
				.dstBinding = 3,
				.descriptorCount = 1,
				.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
				.pImageInfo = &emissive_descriptor,
			},
		};

		vkUpdateDescriptorSets(
			context.device,
			sizeof(descriptor_writes) / sizeof(descriptor_writes[0]),
			descriptor_writes,
			0,
			nullptr
		);
	}

	const VkPipelineShaderStageCreateInfo stage_infos[2] = {
		{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_VERTEX_BIT,
			.module = vk_vertex_shader,
			.pName = "main",
		},
		{
			.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.stage = VK_SHADER_STAGE_FRAGMENT_BIT,
			.module = vk_fragment_shader,
			.pName = "main",
		},
	};

	const VkVertexInputBindingDescription vertex_bindings[] = {
		{
			.binding = 0,
			.stride = sizeof(Vertex),
			.inputRate = VK_VERTEX_INPUT_RATE_VERTEX,
		},
	};

	const VkVertexInputAttributeDescription vertex_attributes[] = {
		{
			.location = 0,
			.binding = 0,
			.format = VK_FORMAT_R32G32B32_SFLOAT,
			.offset = offsetof(Vertex, position),
		},
		{
			.location = 1,
			.binding = 0,
			.format = VK_FORMAT_R32G32B32_SFLOAT,
			.offset = offsetof(Vertex, normal),
		},
		{
			.location = 2,
			.binding = 0,
			.format = VK_FORMAT_R32G32_SFLOAT,
			.offset = offsetof(Vertex, uv),
		},
	};

	VkPipelineVertexInputStateCreateInfo input_state_info{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
		.vertexBindingDescriptionCount = sizeof(vertex_bindings) / sizeof(vertex_bindings[0]),
		.pVertexBindingDescriptions = vertex_bindings,
		.vertexAttributeDescriptionCount = sizeof(vertex_attributes) / sizeof(vertex_attributes[0]),
		.pVertexAttributeDescriptions = vertex_attributes,
	};

	VkPipelineInputAssemblyStateCreateInfo assembly_state_info{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
		.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
	};

	VkPipelineViewportStateCreateInfo viewport_info{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
		.viewportCount = 1,
		.scissorCount = 1,
	};

	VkPipelineRasterizationStateCreateInfo raster_info{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
		.polygonMode = VK_POLYGON_MODE_FILL,
		.cullMode = VK_CULL_MODE_BACK_BIT,
		.frontFace = VK_FRONT_FACE_CLOCKWISE,
		.lineWidth = 1.0f,
	};

	VkPipelineMultisampleStateCreateInfo sample_info{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
		.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
	};

	VkPipelineDepthStencilStateCreateInfo depth_info{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
		.depthTestEnable = true,
		.depthWriteEnable = true,
		.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL,
	};

	VkPipelineColorBlendAttachmentState attachment_info{
		.colorWriteMask = VK_COLOR_COMPONENT_R_BIT |
						  VK_COLOR_COMPONENT_G_BIT |
						  VK_COLOR_COMPONENT_B_BIT |
						  VK_COLOR_COMPONENT_A_BIT,
	};

	VkPipelineColorBlendStateCreateInfo blend_info{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,

		.attachmentCount = 1,
		.pAttachments = &attachment_info
	};

	const VkDynamicState dynamic_states[] = {
		VK_DYNAMIC_STATE_VIEWPORT,
		VK_DYNAMIC_STATE_SCISSOR,
	};

	VkPipelineDynamicStateCreateInfo dynamic_state = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
		.dynamicStateCount = sizeof(dynamic_states) / sizeof(dynamic_states[0]),
		.pDynamicStates = dynamic_states,
	};

	const VkDescriptorSetLayout descriptor_set_layouts[] = {
		vk_descriptor_set_layout_scene,
		vk_descriptor_set_layout_material,
	};

	const VkPushConstantRange push_constant_range = {
		.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
		.offset = 0,
		.size = sizeof(PushConstants),
	};

	VkPipelineLayoutCreateInfo layout_info{
		.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
		.setLayoutCount = sizeof(descriptor_set_layouts) / sizeof(descriptor_set_layouts[0]),
		.pSetLayouts = descriptor_set_layouts,
		.pushConstantRangeCount = 1,
		.pPushConstantRanges = &push_constant_range,
	};

	if (vkCreatePipelineLayout(context.device, &layout_info, nullptr,
							   &vk_pipeline_layout) != VK_SUCCESS) {
		std::cerr << "Failed to create pipeline layout\n";
		return false;
	}

	VkGraphicsPipelineCreateInfo info{
		.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
		.stageCount = 2,
		.pStages = stage_infos,
		.pVertexInputState = &input_state_info,
		.pInputAssemblyState = &assembly_state_info,
		.pViewportState = &viewport_info,
		.pRasterizationState = &raster_info,
		.pMultisampleState = &sample_info,
		.pDepthStencilState = &depth_info,
		.pColorBlendState = &blend_info,
		.pDynamicState = &dynamic_state,
		.layout = vk_pipeline_layout,
		.renderPass = context.render_pass,
	};

	if (vkCreateGraphicsPipelines(context.device, nullptr, 1,
								  &info, nullptr, &vk_pipeline) != VK_SUCCESS) {
		std::cerr << "Failed to create Vulkan pipeline\n";
		return false;
	}

	// The shadow pipeline uses Vulkan 1.3 Dynamic Rendering and only a vertex stage.
	// It writes directly into a depth image; no VkRenderPass or VkFramebuffer is created.
	const VkDynamicState shadow_dynamic_states[] = {
		VK_DYNAMIC_STATE_VIEWPORT,
		VK_DYNAMIC_STATE_SCISSOR,
		VK_DYNAMIC_STATE_DEPTH_BIAS,
	};
	const VkPipelineDynamicStateCreateInfo shadow_dynamic_state = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
		.dynamicStateCount = sizeof(shadow_dynamic_states) / sizeof(shadow_dynamic_states[0]),
		.pDynamicStates = shadow_dynamic_states,
	};
	const VkPipelineRenderingCreateInfo shadow_rendering_info = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
		.viewMask = 0,
		.colorAttachmentCount = 0,
		.pColorAttachmentFormats = nullptr,
		.depthAttachmentFormat = vk_shadow_format,
		.stencilAttachmentFormat = VK_FORMAT_UNDEFINED,
	};
	const VkPipelineShaderStageCreateInfo shadow_stage_info = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
		.stage = VK_SHADER_STAGE_VERTEX_BIT,
		.module = vk_vertex_shader,
		.pName = "main",
	};
	VkPipelineRasterizationStateCreateInfo shadow_raster_info = raster_info;
	shadow_raster_info.depthBiasEnable = VK_TRUE;
	shadow_raster_info.depthBiasConstantFactor = 1.25f;
	shadow_raster_info.depthBiasSlopeFactor = 1.75f;
	const VkPipelineDepthStencilStateCreateInfo shadow_depth_info = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
		.depthTestEnable = VK_TRUE,
		.depthWriteEnable = VK_TRUE,
		.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL,
	};
	const VkPipelineColorBlendStateCreateInfo shadow_blend_info = {
		.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
		.attachmentCount = 0,
		.pAttachments = nullptr,
	};
	VkGraphicsPipelineCreateInfo shadow_pipeline_info = info;
	shadow_pipeline_info.stageCount = 1;
	shadow_pipeline_info.pStages = &shadow_stage_info;
	shadow_pipeline_info.pRasterizationState = &shadow_raster_info;
	shadow_pipeline_info.pDepthStencilState = &shadow_depth_info;
	shadow_pipeline_info.pColorBlendState = &shadow_blend_info;
	shadow_pipeline_info.pDynamicState = &shadow_dynamic_state;
	shadow_pipeline_info.pNext = &shadow_rendering_info;
	shadow_pipeline_info.renderPass = VK_NULL_HANDLE;
	shadow_pipeline_info.subpass = 0;
	if (vkCreateGraphicsPipelines(context.device, nullptr, 1,
								  &shadow_pipeline_info, nullptr, &vk_shadow_pipeline) != VK_SUCCESS) {
		std::cerr << "Failed to create shadow map pipeline\n";
		return false;
	}

	return true;
}

void shutdown() {
	vkQueueWaitIdle(context.graphics_queue);

	vkDestroyPipeline(context.device, vk_shadow_pipeline, nullptr);
	vkDestroyPipeline(context.device, vk_pipeline, nullptr);
	vkDestroyPipelineLayout(context.device, vk_pipeline_layout, nullptr);

	vkDestroyDescriptorPool(context.device, vk_descriptor_pool, nullptr);
	vkDestroyDescriptorSetLayout(context.device, vk_descriptor_set_layout_material, nullptr);
	vkDestroyDescriptorSetLayout(context.device, vk_descriptor_set_layout_scene, nullptr);

	vmaUnmapMemory(context.allocator, vk_uniform_buffer_model_allocation);
	vmaDestroyBuffer(context.allocator, vk_uniform_buffer_model,
					 vk_uniform_buffer_model_allocation);
	vmaUnmapMemory(context.allocator, vk_uniform_buffer_scene_allocation);
	vmaDestroyBuffer(context.allocator, vk_uniform_buffer_scene,
					 vk_uniform_buffer_scene_allocation);

	vkDestroySampler(context.device, vk_sampler, nullptr);
	vkDestroySampler(context.device, vk_shadow_sampler, nullptr);
	vkDestroyImageView(context.device, vk_directional_shadow_map.view, nullptr);
	vmaDestroyImage(context.allocator, vk_directional_shadow_map.image,
		vk_directional_shadow_map.allocation);
	vkDestroyImageView(context.device, vk_spot_shadow_map.view, nullptr);
	vmaDestroyImage(context.allocator, vk_spot_shadow_map.image,
		vk_spot_shadow_map.allocation);
	for (uint32_t i = 0; i < kTextureCount; ++i) {
		vkDestroyImageView(context.device, vk_textures[i].view, nullptr);
		vmaDestroyImage(context.allocator, vk_textures[i].image, vk_textures[i].allocation);
	}
	
	vkDestroyImageView(
		context.device,
		vk_specular_texture.view,
		nullptr
	);

	vmaDestroyImage(
		context.allocator,
		vk_specular_texture.image,
		vk_specular_texture.allocation
	);

	vkDestroyImageView(
		context.device,
		vk_emissive_texture.view,
		nullptr
	);

	vmaDestroyImage(
		context.allocator,
		vk_emissive_texture.image,
		vk_emissive_texture.allocation
	);

	vmaDestroyBuffer(context.allocator, vk_floor_index_buffer, vk_floor_index_buffer_allocation);
	vmaDestroyBuffer(context.allocator, vk_floor_vertex_buffer, vk_floor_vertex_buffer_allocation);
	vmaDestroyBuffer(context.allocator, vk_wall_index_buffer, vk_wall_index_buffer_allocation);
	vmaDestroyBuffer(context.allocator, vk_wall_vertex_buffer, vk_wall_vertex_buffer_allocation);
	vmaDestroyBuffer(context.allocator, vk_index_buffer, vk_index_buffer_allocation);
	vmaDestroyBuffer(context.allocator, vk_vertex_buffer, vk_vertex_buffer_allocation);

	vkDestroyCommandPool(context.device, vk_transfer_command_pool, nullptr);

	vkDestroyShaderModule(context.device, vk_fragment_shader, nullptr);
	vkDestroyShaderModule(context.device, vk_vertex_shader, nullptr);
}

void update([[maybe_unused]] double time) {
	const float dt = ImGui::GetIO().DeltaTime;
	for (lab::Model& m : scene.models) {
		if (m.spin) m.rotation[1] = std::fmod(m.rotation[1] + 40.f * dt, 360.f);
	}

	ImGui::SetNextWindowPos(ImVec2(20.f, 20.f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize(ImVec2(460.f, 820.f), ImGuiCond_FirstUseEver);
	ImGui::Begin("Lab 4: Shadow mapping");
	ImGui::Text("%.1f FPS", double(ImGui::GetIO().Framerate));

	ImGui::SeparatorText("Camera");
	lab::drawCameraUI(scene.camera);

	ImGui::SeparatorText("Light");
	lab::drawLightUI(scene);
	lab::drawShadowUI(scene.shadows);
	lab::drawSpotLightUI(scene.spot);

	ImGui::SeparatorText("Models");
	for (uint32_t i = 0; i < kCubeCount; ++i) {
		lab::drawModelUI(scene.models[i]);
	}
	ImGui::End();

	const VkExtent2D extent = context.swapchain_extent;
	const float aspect = float(extent.width) / float(extent.height);

	const SceneUniforms scene_uniforms = lab::makeSceneUniforms(scene, aspect);
	memcpy(vk_uniform_buffer_scene_memory, &scene_uniforms, sizeof(scene_uniforms));
	vmaFlushAllocation(context.allocator, vk_uniform_buffer_scene_allocation, 0, VK_WHOLE_SIZE);

	for (uint32_t i = 0; i < kModelCount; ++i) {
		const ModelUniforms model_uniforms = lab::makeModelUniforms(scene.models[i]);
		memcpy(vk_uniform_buffer_model_memory + i * vk_uniform_buffer_model_stride,
			   &model_uniforms, sizeof(model_uniforms));
	}
	vmaFlushAllocation(context.allocator, vk_uniform_buffer_model_allocation, 0, VK_WHOLE_SIZE);
}

void render(const graphics::internal::FrameData& fd) {
    vkResetCommandBuffer(fd.command_buffer, 0);

    const VkCommandBufferBeginInfo command_buffer_begin = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    vkBeginCommandBuffer(fd.command_buffer, &command_buffer_begin);

    const float time_seconds = float(ImGui::GetTime());

    // Pass 1: build the directional-light shadow map with Dynamic Rendering.
    renderShadowMap(fd.command_buffer, vk_directional_shadow_map, 0u);

    // Pass 2: build the spotlight shadow map with the same depth-only pipeline.
    renderShadowMap(fd.command_buffer, vk_spot_shadow_map, 1u);

    // Pass 3: regular scene rendering. The application's main render pass remains unchanged.
    const VkClearValue clear_values[] = {
        { .color = { .float32 = { 0.1f, 0.1f, 0.1f, 1.0f } } },
        { .depthStencil = { 1.0f, 0 } },
    };
    const VkRenderPassBeginInfo render_pass_begin = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
        .renderPass = context.render_pass,
        .framebuffer = fd.framebuffer,
        .renderArea = { .extent = context.swapchain_extent },
        .clearValueCount = sizeof(clear_values) / sizeof(clear_values[0]),
        .pClearValues = clear_values,
    };
    vkCmdBeginRenderPass(fd.command_buffer, &render_pass_begin, VK_SUBPASS_CONTENTS_INLINE);

    const VkViewport viewport = {
        .x = 0.f, .y = 0.f,
        .width = float(context.swapchain_extent.width),
        .height = float(context.swapchain_extent.height),
        .minDepth = 0.f, .maxDepth = 1.f,
    };
    const VkRect2D scissor = { .extent = context.swapchain_extent };
    vkCmdSetViewport(fd.command_buffer, 0, 1, &viewport);
    vkCmdSetScissor(fd.command_buffer, 0, 1, &scissor);

    const VkDeviceSize vertex_buffer_offset = 0;
    vkCmdBindPipeline(fd.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, vk_pipeline);
    vkCmdBindDescriptorSets(fd.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
        vk_pipeline_layout, 0, 1, &vk_descriptor_set_scene, 0, nullptr);

    // Draw the concrete floor.
    {
        const uint32_t floor_index = kFloorModelIndex;
        const lab::Model& floor = scene.models[floor_index];
        const uint32_t floor_texture = uint32_t(floor.texture);
        const uint32_t dynamic_offset = uint32_t(floor_index * vk_uniform_buffer_model_stride);
        vkCmdBindVertexBuffers(fd.command_buffer, 0, 1,
            &vk_floor_vertex_buffer, &vertex_buffer_offset);
        vkCmdBindIndexBuffer(fd.command_buffer, vk_floor_index_buffer, 0, VK_INDEX_TYPE_UINT32);
        vkCmdBindDescriptorSets(fd.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
            vk_pipeline_layout, 1, 1, &vk_descriptor_set_material[floor_texture],
            1, &dynamic_offset);
        const PushConstants push_constants = {
            .effect_enabled = 0u, .time = time_seconds,
            .shadow_pass = 0u, .light_index = 0u,
        };
        vkCmdPushConstants(fd.command_buffer, vk_pipeline_layout,
            VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
            0, sizeof(push_constants), &push_constants);
        vkCmdDrawIndexed(fd.command_buffer, uint32_t(floor_mesh.indices.size()), 1, 0, 0, 0);
    }

    // Draw the concrete back wall.
    {
        const uint32_t wall_index = kWallModelIndex;
        const lab::Model& wall = scene.models[wall_index];
        const uint32_t wall_texture = uint32_t(wall.texture);
        const uint32_t dynamic_offset = uint32_t(wall_index * vk_uniform_buffer_model_stride);
        vkCmdBindVertexBuffers(fd.command_buffer, 0, 1,
            &vk_wall_vertex_buffer, &vertex_buffer_offset);
        vkCmdBindIndexBuffer(fd.command_buffer, vk_wall_index_buffer, 0, VK_INDEX_TYPE_UINT32);
        vkCmdBindDescriptorSets(fd.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
            vk_pipeline_layout, 1, 1, &vk_descriptor_set_material[wall_texture],
            1, &dynamic_offset);
        const PushConstants push_constants = {
            .effect_enabled = 0u, .time = time_seconds,
            .shadow_pass = 0u, .light_index = 0u,
        };
        vkCmdPushConstants(fd.command_buffer, vk_pipeline_layout,
            VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
            0, sizeof(push_constants), &push_constants);
        vkCmdDrawIndexed(fd.command_buffer, uint32_t(wall_mesh.indices.size()), 1, 0, 0, 0);
    }

    // Draw the three textured cubes.
    vkCmdBindVertexBuffers(fd.command_buffer, 0, 1, &vk_vertex_buffer, &vertex_buffer_offset);
    vkCmdBindIndexBuffer(fd.command_buffer, vk_index_buffer, 0, VK_INDEX_TYPE_UINT32);
    for (uint32_t i = 0; i < kCubeCount; ++i) {
        const lab::Model& model = scene.models[i];
        int texture = model.texture;
        if (texture < 0) texture = 0;
        if (texture >= int(kTextureCount)) texture = int(kTextureCount) - 1;
        const uint32_t dynamic_offset = uint32_t(i * vk_uniform_buffer_model_stride);
        vkCmdBindDescriptorSets(fd.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
            vk_pipeline_layout, 1, 1, &vk_descriptor_set_material[texture],
            1, &dynamic_offset);
        const PushConstants push_constants = {
            .effect_enabled = model.effect ? 1u : 0u,
            .time = time_seconds,
            .shadow_pass = 0u,
            .light_index = 0u,
        };
        vkCmdPushConstants(fd.command_buffer, vk_pipeline_layout,
            VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
            0, sizeof(push_constants), &push_constants);
        vkCmdDrawIndexed(fd.command_buffer, uint32_t(mesh.indices.size()), 1, 0, 0, 0);
    }

    vkCmdEndRenderPass(fd.command_buffer);
    vkEndCommandBuffer(fd.command_buffer);
}

} // namespace application