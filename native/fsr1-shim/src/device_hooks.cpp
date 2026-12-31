#include "fsr_wsi_common.h"

namespace radv_fsr {

namespace {

bool IsBlockedRtExtension(const char* name) {
    return std::strcmp(name, "VK_KHR_ray_tracing_pipeline") == 0 ||
           std::strcmp(name, "VK_KHR_ray_query") == 0 ||
           std::strcmp(name, "VK_KHR_acceleration_structure") == 0 ||
           std::strcmp(name, "VK_KHR_deferred_host_operations") == 0 ||
           std::strcmp(name, "VK_KHR_ray_tracing_maintenance1") == 0 ||
           std::strcmp(name, "VK_KHR_ray_tracing_position_fetch") == 0 ||
           std::strcmp(name, "VK_EXT_opacity_micromap") == 0 ||
           std::strcmp(name, "VK_EXT_pipeline_library_group_handles") == 0;
}

size_t KnownFeatureStructSize(VkStructureType sType) {
    switch (sType) {
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2:
            return sizeof(VkPhysicalDeviceFeatures2);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES:
            return sizeof(VkPhysicalDeviceVulkan11Features);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES:
            return sizeof(VkPhysicalDeviceVulkan12Features);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES:
            return sizeof(VkPhysicalDeviceVulkan13Features);
#ifdef VK_VERSION_1_4
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_4_FEATURES:
            return sizeof(VkPhysicalDeviceVulkan14Features);
#endif
        case VK_STRUCTURE_TYPE_DEVICE_GROUP_DEVICE_CREATE_INFO:
            return sizeof(VkDeviceGroupDeviceCreateInfo);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_16BIT_STORAGE_FEATURES:
            return sizeof(VkPhysicalDevice16BitStorageFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_8BIT_STORAGE_FEATURES:
            return sizeof(VkPhysicalDevice8BitStorageFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES:
            return sizeof(VkPhysicalDeviceShaderFloat16Int8Features);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VARIABLE_POINTERS_FEATURES:
            return sizeof(VkPhysicalDeviceVariablePointersFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTIVIEW_FEATURES:
            return sizeof(VkPhysicalDeviceMultiviewFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROTECTED_MEMORY_FEATURES:
            return sizeof(VkPhysicalDeviceProtectedMemoryFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SAMPLER_YCBCR_CONVERSION_FEATURES:
            return sizeof(VkPhysicalDeviceSamplerYcbcrConversionFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_FEATURES:
            return sizeof(VkPhysicalDeviceDescriptorIndexingFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES:
            return sizeof(VkPhysicalDeviceTimelineSemaphoreFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES:
            return sizeof(VkPhysicalDeviceBufferDeviceAddressFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES:
            return sizeof(VkPhysicalDeviceSynchronization2Features);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES:
            return sizeof(VkPhysicalDeviceDynamicRenderingFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAINTENANCE_4_FEATURES:
            return sizeof(VkPhysicalDeviceMaintenance4Features);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_HOST_QUERY_RESET_FEATURES:
            return sizeof(VkPhysicalDeviceHostQueryResetFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SCALAR_BLOCK_LAYOUT_FEATURES:
            return sizeof(VkPhysicalDeviceScalarBlockLayoutFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_UNIFORM_BUFFER_STANDARD_LAYOUT_FEATURES:
            return sizeof(VkPhysicalDeviceUniformBufferStandardLayoutFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGELESS_FRAMEBUFFER_FEATURES:
            return sizeof(VkPhysicalDeviceImagelessFramebufferFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SEPARATE_DEPTH_STENCIL_LAYOUTS_FEATURES:
            return sizeof(VkPhysicalDeviceSeparateDepthStencilLayoutsFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_ATOMIC_INT64_FEATURES:
            return sizeof(VkPhysicalDeviceShaderAtomicInt64Features);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_SUBGROUP_EXTENDED_TYPES_FEATURES:
            return sizeof(VkPhysicalDeviceShaderSubgroupExtendedTypesFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_MEMORY_MODEL_FEATURES:
            return sizeof(VkPhysicalDeviceVulkanMemoryModelFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_INLINE_UNIFORM_BLOCK_FEATURES:
            return sizeof(VkPhysicalDeviceInlineUniformBlockFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRIVATE_DATA_FEATURES:
            return sizeof(VkPhysicalDevicePrivateDataFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TEXTURE_COMPRESSION_ASTC_HDR_FEATURES:
            return sizeof(VkPhysicalDeviceTextureCompressionASTCHDRFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_TERMINATE_INVOCATION_FEATURES:
            return sizeof(VkPhysicalDeviceShaderTerminateInvocationFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_DEMOTE_TO_HELPER_INVOCATION_FEATURES:
            return sizeof(VkPhysicalDeviceShaderDemoteToHelperInvocationFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ZERO_INITIALIZE_WORKGROUP_MEMORY_FEATURES:
            return sizeof(VkPhysicalDeviceZeroInitializeWorkgroupMemoryFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_CREATION_CACHE_CONTROL_FEATURES:
            return sizeof(VkPhysicalDevicePipelineCreationCacheControlFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_ROBUSTNESS_FEATURES:
            return sizeof(VkPhysicalDeviceImageRobustnessFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_FEATURES:
            return sizeof(VkPhysicalDeviceSubgroupSizeControlFeatures);
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_INTEGER_DOT_PRODUCT_FEATURES:
            return sizeof(VkPhysicalDeviceShaderIntegerDotProductFeatures);
#ifdef VK_EXT_extended_dynamic_state
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceExtendedDynamicStateFeaturesEXT);
#endif
#ifdef VK_EXT_extended_dynamic_state2
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_2_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceExtendedDynamicState2FeaturesEXT);
#endif
#ifdef VK_EXT_extended_dynamic_state3
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_3_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceExtendedDynamicState3FeaturesEXT);
#endif
#ifdef VK_EXT_vertex_input_dynamic_state
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VERTEX_INPUT_DYNAMIC_STATE_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceVertexInputDynamicStateFeaturesEXT);
#endif
#ifdef VK_EXT_custom_border_color
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_CUSTOM_BORDER_COLOR_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceCustomBorderColorFeaturesEXT);
#endif
#ifdef VK_EXT_robustness2
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceRobustness2FeaturesEXT);
#endif
#ifdef VK_EXT_transform_feedback
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TRANSFORM_FEEDBACK_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceTransformFeedbackFeaturesEXT);
#endif
#ifdef VK_EXT_depth_clip_enable
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DEPTH_CLIP_ENABLE_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceDepthClipEnableFeaturesEXT);
#endif
#ifdef VK_EXT_provoking_vertex
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROVOKING_VERTEX_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceProvokingVertexFeaturesEXT);
#endif
#ifdef VK_EXT_line_rasterization
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_LINE_RASTERIZATION_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceLineRasterizationFeaturesEXT);
#endif
#ifdef VK_EXT_index_type_uint8
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_INDEX_TYPE_UINT8_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceIndexTypeUint8FeaturesEXT);
#endif
#ifdef VK_EXT_color_write_enable
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COLOR_WRITE_ENABLE_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceColorWriteEnableFeaturesEXT);
#endif
#ifdef VK_EXT_primitive_topology_list_restart
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRIMITIVE_TOPOLOGY_LIST_RESTART_FEATURES_EXT:
            return sizeof(VkPhysicalDevicePrimitiveTopologyListRestartFeaturesEXT);
#endif
#ifdef VK_EXT_4444_formats
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_4444_FORMATS_FEATURES_EXT:
            return sizeof(VkPhysicalDevice4444FormatsFeaturesEXT);
#endif
#ifdef VK_EXT_graphics_pipeline_library
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceGraphicsPipelineLibraryFeaturesEXT);
#endif
#ifdef VK_EXT_shader_object
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_OBJECT_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceShaderObjectFeaturesEXT);
#endif
#ifdef VK_KHR_maintenance5
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAINTENANCE_5_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceMaintenance5FeaturesKHR);
#endif
#ifdef VK_KHR_dynamic_rendering_local_read
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_LOCAL_READ_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceDynamicRenderingLocalReadFeaturesKHR);
#endif
#ifdef VK_KHR_shader_expect_assume
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_EXPECT_ASSUME_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceShaderExpectAssumeFeaturesKHR);
#endif
#ifdef VK_KHR_ray_tracing_pipeline
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceRayTracingPipelineFeaturesKHR);
#endif
#ifdef VK_KHR_ray_query
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceRayQueryFeaturesKHR);
#endif
#ifdef VK_KHR_acceleration_structure
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceAccelerationStructureFeaturesKHR);
#endif
#ifdef VK_KHR_ray_tracing_maintenance1
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_MAINTENANCE_1_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceRayTracingMaintenance1FeaturesKHR);
#endif
#ifdef VK_KHR_ray_tracing_position_fetch
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_POSITION_FETCH_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceRayTracingPositionFetchFeaturesKHR);
#endif
#ifdef VK_EXT_pipeline_library_group_handles
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_LIBRARY_GROUP_HANDLES_FEATURES_EXT:
            return sizeof(VkPhysicalDevicePipelineLibraryGroupHandlesFeaturesEXT);
#endif
#ifdef VK_KHR_fragment_shading_rate
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_SHADING_RATE_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceFragmentShadingRateFeaturesKHR);
#endif
#ifdef VK_EXT_opacity_micromap
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_OPACITY_MICROMAP_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceOpacityMicromapFeaturesEXT);
#endif
#ifdef VK_EXT_vertex_attribute_divisor
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VERTEX_ATTRIBUTE_DIVISOR_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceVertexAttributeDivisorFeaturesEXT);
#endif
#ifdef VK_EXT_depth_clip_control
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DEPTH_CLIP_CONTROL_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceDepthClipControlFeaturesEXT);
#endif
#ifdef VK_EXT_multi_draw
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTI_DRAW_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceMultiDrawFeaturesEXT);
#endif
#ifdef VK_EXT_border_color_swizzle
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BORDER_COLOR_SWIZZLE_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceBorderColorSwizzleFeaturesEXT);
#endif
#ifdef VK_EXT_mutable_descriptor_type
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MUTABLE_DESCRIPTOR_TYPE_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceMutableDescriptorTypeFeaturesEXT);
#endif
#ifdef VK_EXT_legacy_dithering
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_LEGACY_DITHERING_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceLegacyDitheringFeaturesEXT);
#endif
#ifdef VK_KHR_shader_clock
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_CLOCK_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceShaderClockFeaturesKHR);
#endif
#ifdef VK_EXT_swapchain_maintenance1
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SWAPCHAIN_MAINTENANCE_1_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceSwapchainMaintenance1FeaturesEXT);
#endif
#ifdef VK_EXT_mesh_shader
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MESH_SHADER_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceMeshShaderFeaturesEXT);
#endif
#ifdef VK_EXT_dynamic_rendering_unused_attachments
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_UNUSED_ATTACHMENTS_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceDynamicRenderingUnusedAttachmentsFeaturesEXT);
#endif
#ifdef VK_KHR_maintenance6
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAINTENANCE_6_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceMaintenance6FeaturesKHR);
#endif
#ifdef VK_EXT_nested_command_buffer
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_NESTED_COMMAND_BUFFER_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceNestedCommandBufferFeaturesEXT);
#endif
#ifdef VK_EXT_pipeline_robustness
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_ROBUSTNESS_FEATURES_EXT:
            return sizeof(VkPhysicalDevicePipelineRobustnessFeaturesEXT);
#endif
#ifdef VK_KHR_line_rasterization
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_LINE_RASTERIZATION_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceLineRasterizationFeaturesKHR);
#endif
#ifdef VK_KHR_index_type_uint8
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_INDEX_TYPE_UINT8_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceIndexTypeUint8FeaturesKHR);
#endif
#ifdef VK_KHR_shader_maximal_reconvergence
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_MAXIMAL_RECONVERGENCE_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceShaderMaximalReconvergenceFeaturesKHR);
#endif
#ifdef VK_KHR_shader_quad_control
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_QUAD_CONTROL_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceShaderQuadControlFeaturesKHR);
#endif
#ifdef VK_EXT_attachment_feedback_loop_layout
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ATTACHMENT_FEEDBACK_LOOP_LAYOUT_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceAttachmentFeedbackLoopLayoutFeaturesEXT);
#endif
#ifdef VK_EXT_shader_module_identifier
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_MODULE_IDENTIFIER_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceShaderModuleIdentifierFeaturesEXT);
#endif
#ifdef VK_EXT_primitives_generated_query
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRIMITIVES_GENERATED_QUERY_FEATURES_EXT:
            return sizeof(VkPhysicalDevicePrimitivesGeneratedQueryFeaturesEXT);
#endif
#ifdef VK_EXT_non_seamless_cube_map
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_NON_SEAMLESS_CUBE_MAP_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceNonSeamlessCubeMapFeaturesEXT);
#endif
#ifdef VK_EXT_image_2d_view_of_3d
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_2D_VIEW_OF_3D_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceImage2DViewOf3DFeaturesEXT);
#endif
#ifdef VK_EXT_multisampled_render_to_single_sampled
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTISAMPLED_RENDER_TO_SINGLE_SAMPLED_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceMultisampledRenderToSingleSampledFeaturesEXT);
#endif
#ifdef VK_VERSION_1_3
        case VK_STRUCTURE_TYPE_DEVICE_PRIVATE_DATA_CREATE_INFO:
            return sizeof(VkDevicePrivateDataCreateInfo);
#endif
#ifdef VK_KHR_global_priority
        case VK_STRUCTURE_TYPE_DEVICE_QUEUE_GLOBAL_PRIORITY_CREATE_INFO_KHR:
            return sizeof(VkDeviceQueueGlobalPriorityCreateInfoKHR);
#endif
#ifdef VK_AMD_memory_overallocation_behavior
        case VK_STRUCTURE_TYPE_DEVICE_MEMORY_OVERALLOCATION_CREATE_INFO_AMD:
            return sizeof(VkDeviceMemoryOverallocationCreateInfoAMD);
#endif
#ifdef VK_EXT_device_memory_report
        case VK_STRUCTURE_TYPE_DEVICE_DEVICE_MEMORY_REPORT_CREATE_INFO_EXT:
            return sizeof(VkDeviceDeviceMemoryReportCreateInfoEXT);
#endif
#ifdef VK_NV_device_diagnostics_config
        case VK_STRUCTURE_TYPE_DEVICE_DIAGNOSTICS_CONFIG_CREATE_INFO_NV:
            return sizeof(VkDeviceDiagnosticsConfigCreateInfoNV);
#endif
#ifdef VK_EXT_shader_atomic_float
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_ATOMIC_FLOAT_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceShaderAtomicFloatFeaturesEXT);
#endif
#ifdef VK_EXT_shader_atomic_float2
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_ATOMIC_FLOAT_2_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceShaderAtomicFloat2FeaturesEXT);
#endif
#ifdef VK_EXT_shader_image_atomic_int64
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_IMAGE_ATOMIC_INT64_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceShaderImageAtomicInt64FeaturesEXT);
#endif
#ifdef VK_KHR_workgroup_memory_explicit_layout
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_WORKGROUP_MEMORY_EXPLICIT_LAYOUT_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceWorkgroupMemoryExplicitLayoutFeaturesKHR);
#endif
#ifdef VK_EXT_depth_bias_control
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DEPTH_BIAS_CONTROL_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceDepthBiasControlFeaturesEXT);
#endif
#ifdef VK_EXT_image_compression_control
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_COMPRESSION_CONTROL_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceImageCompressionControlFeaturesEXT);
#endif
#ifdef VK_EXT_image_compression_control_swapchain
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_COMPRESSION_CONTROL_SWAPCHAIN_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceImageCompressionControlSwapchainFeaturesEXT);
#endif
#ifdef VK_EXT_host_image_copy
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_HOST_IMAGE_COPY_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceHostImageCopyFeaturesEXT);
#endif
#ifdef VK_KHR_maintenance7
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAINTENANCE_7_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceMaintenance7FeaturesKHR);
#endif
#ifdef VK_KHR_fragment_shader_barycentric
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_SHADER_BARYCENTRIC_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceFragmentShaderBarycentricFeaturesKHR);
#endif
#ifdef VK_KHR_shader_subgroup_uniform_control_flow
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_SUBGROUP_UNIFORM_CONTROL_FLOW_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceShaderSubgroupUniformControlFlowFeaturesKHR);
#endif
#ifdef VK_EXT_rgba10x6_formats
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RGBA10X6_FORMATS_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceRGBA10X6FormatsFeaturesEXT);
#endif
#ifdef VK_EXT_ycbcr_2plane_444_formats
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_YCBCR_2_PLANE_444_FORMATS_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceYcbcr2Plane444FormatsFeaturesEXT);
#endif
#ifdef VK_EXT_image_view_min_lod
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_VIEW_MIN_LOD_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceImageViewMinLodFeaturesEXT);
#endif
#ifdef VK_EXT_pageable_device_local_memory
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PAGEABLE_DEVICE_LOCAL_MEMORY_FEATURES_EXT:
            return sizeof(VkPhysicalDevicePageableDeviceLocalMemoryFeaturesEXT);
#endif
#ifdef VK_EXT_memory_priority
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PRIORITY_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceMemoryPriorityFeaturesEXT);
#endif
#ifdef VK_EXT_attachment_feedback_loop_dynamic_state
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ATTACHMENT_FEEDBACK_LOOP_DYNAMIC_STATE_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceAttachmentFeedbackLoopDynamicStateFeaturesEXT);
#endif
#ifdef VK_EXT_device_generated_commands
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DEVICE_GENERATED_COMMANDS_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceDeviceGeneratedCommandsFeaturesEXT);
#endif
#ifdef VK_KHR_present_id
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR:
            return sizeof(VkPhysicalDevicePresentIdFeaturesKHR);
#endif
#ifdef VK_KHR_present_wait
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_WAIT_FEATURES_KHR:
            return sizeof(VkPhysicalDevicePresentWaitFeaturesKHR);
#endif
#ifdef VK_KHR_cooperative_matrix
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COOPERATIVE_MATRIX_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceCooperativeMatrixFeaturesKHR);
#endif
#ifdef VK_KHR_compute_shader_derivatives
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COMPUTE_SHADER_DERIVATIVES_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceComputeShaderDerivativesFeaturesKHR);
#endif
#ifdef VK_EXT_shader_replicated_composites
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_REPLICATED_COMPOSITES_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceShaderReplicatedCompositesFeaturesEXT);
#endif
#ifdef VK_EXT_legacy_vertex_attributes
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_LEGACY_VERTEX_ATTRIBUTES_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceLegacyVertexAttributesFeaturesEXT);
#endif
#ifdef VK_KHR_shader_float_controls2
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT_CONTROLS_2_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceShaderFloatControls2FeaturesKHR);
#endif
#ifdef VK_KHR_shader_draw_parameters
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_DRAW_PARAMETERS_FEATURES:
            return sizeof(VkPhysicalDeviceShaderDrawParametersFeatures);
#endif
#ifdef VK_EXT_conditional_rendering
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_CONDITIONAL_RENDERING_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceConditionalRenderingFeaturesEXT);
#endif
#if defined(VK_KHR_vertex_attribute_divisor) && !defined(VK_EXT_vertex_attribute_divisor)
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VERTEX_ATTRIBUTE_DIVISOR_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceVertexAttributeDivisorFeaturesKHR);
#endif
#ifdef VK_EXT_texel_buffer_alignment
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TEXEL_BUFFER_ALIGNMENT_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceTexelBufferAlignmentFeaturesEXT);
#endif
#ifdef VK_EXT_fragment_shader_interlock
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_SHADER_INTERLOCK_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceFragmentShaderInterlockFeaturesEXT);
#endif
#ifdef VK_EXT_rasterization_order_attachment_access
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceRasterizationOrderAttachmentAccessFeaturesEXT);
#endif
#ifdef VK_EXT_blend_operation_advanced
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BLEND_OPERATION_ADVANCED_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceBlendOperationAdvancedFeaturesEXT);
#endif
#ifdef VK_KHR_shader_subgroup_rotate
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_SUBGROUP_ROTATE_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceShaderSubgroupRotateFeaturesKHR);
#endif
#ifdef VK_KHR_shader_relaxed_extended_instruction
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_RELAXED_EXTENDED_INSTRUCTION_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceShaderRelaxedExtendedInstructionFeaturesKHR);
#endif
#ifdef VK_KHR_maintenance8
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAINTENANCE_8_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceMaintenance8FeaturesKHR);
#endif
#ifdef VK_KHR_global_priority
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GLOBAL_PRIORITY_QUERY_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceGlobalPriorityQueryFeaturesKHR);
#endif
#ifdef VK_EXT_ycbcr_image_arrays
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_YCBCR_IMAGE_ARRAYS_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceYcbcrImageArraysFeaturesEXT);
#endif
#if defined(VK_KHR_swapchain_maintenance1) && !defined(VK_EXT_swapchain_maintenance1)
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SWAPCHAIN_MAINTENANCE_1_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceSwapchainMaintenance1FeaturesKHR);
#endif
#ifdef VK_EXT_descriptor_buffer
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_BUFFER_FEATURES_EXT:
            return sizeof(VkPhysicalDeviceDescriptorBufferFeaturesEXT);
#endif
#ifdef VK_KHR_unified_image_layouts
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_UNIFIED_IMAGE_LAYOUTS_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceUnifiedImageLayoutsFeaturesKHR);
#endif
#ifdef VK_KHR_present_id2
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_2_FEATURES_KHR:
            return sizeof(VkPhysicalDevicePresentId2FeaturesKHR);
#endif
#ifdef VK_KHR_present_wait2
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_WAIT_2_FEATURES_KHR:
            return sizeof(VkPhysicalDevicePresentWait2FeaturesKHR);
#endif
#ifdef VK_KHR_maintenance9
        case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAINTENANCE_9_FEATURES_KHR:
            return sizeof(VkPhysicalDeviceMaintenance9FeaturesKHR);
#endif
        default:
            return 0;
    }
}

void SanitizeRtFeaturesChain(void* pNext) {
    auto* cur = static_cast<VkBaseOutStructure*>(pNext);
    while (cur != nullptr) {
        switch (cur->sType) {
#ifdef VK_KHR_ray_tracing_pipeline
            case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_FEATURES_KHR: {
                auto* f = reinterpret_cast<VkPhysicalDeviceRayTracingPipelineFeaturesKHR*>(cur);
                f->rayTracingPipeline = VK_FALSE;
                f->rayTracingPipelineShaderGroupHandleCaptureReplay = VK_FALSE;
                f->rayTracingPipelineShaderGroupHandleCaptureReplayMixed = VK_FALSE;
                f->rayTracingPipelineTraceRaysIndirect = VK_FALSE;
                f->rayTraversalPrimitiveCulling = VK_FALSE;
                break;
            }
#endif
#ifdef VK_KHR_ray_query
            case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR: {
                auto* f = reinterpret_cast<VkPhysicalDeviceRayQueryFeaturesKHR*>(cur);
                f->rayQuery = VK_FALSE;
                break;
            }
#endif
#ifdef VK_KHR_acceleration_structure
            case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR: {
                auto* f = reinterpret_cast<VkPhysicalDeviceAccelerationStructureFeaturesKHR*>(cur);
                f->accelerationStructure = VK_FALSE;
                f->accelerationStructureCaptureReplay = VK_FALSE;
                f->accelerationStructureIndirectBuild = VK_FALSE;
                f->accelerationStructureHostCommands = VK_FALSE;
                f->descriptorBindingAccelerationStructureUpdateAfterBind = VK_FALSE;
                break;
            }
#endif
#ifdef VK_KHR_ray_tracing_maintenance1
            case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_MAINTENANCE_1_FEATURES_KHR: {
                auto* f =
                    reinterpret_cast<VkPhysicalDeviceRayTracingMaintenance1FeaturesKHR*>(cur);
                f->rayTracingMaintenance1 = VK_FALSE;
                f->rayTracingPipelineTraceRaysIndirect2 = VK_FALSE;
                break;
            }
#endif
#ifdef VK_KHR_ray_tracing_position_fetch
            case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_POSITION_FETCH_FEATURES_KHR: {
                auto* f =
                    reinterpret_cast<VkPhysicalDeviceRayTracingPositionFetchFeaturesKHR*>(cur);
                f->rayTracingPositionFetch = VK_FALSE;
                break;
            }
#endif
#ifdef VK_EXT_pipeline_library_group_handles
            case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_LIBRARY_GROUP_HANDLES_FEATURES_EXT: {
                auto* f =
                    reinterpret_cast<VkPhysicalDevicePipelineLibraryGroupHandlesFeaturesEXT*>(cur);
                f->pipelineLibraryGroupHandles = VK_FALSE;
                break;
            }
#endif
#ifdef VK_EXT_opacity_micromap
            case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_OPACITY_MICROMAP_FEATURES_EXT: {
                auto* f = reinterpret_cast<VkPhysicalDeviceOpacityMicromapFeaturesEXT*>(cur);
                f->micromap = VK_FALSE;
                f->micromapCaptureReplay = VK_FALSE;
                f->micromapHostCommands = VK_FALSE;
                break;
            }
#endif
            default:
                break;
        }
        cur = cur->pNext;
    }
}

struct ClonedPNextChain {
    struct NodeStorage {
        alignas(std::max_align_t) uint8_t bytes[512]{};
    };
    std::vector<std::unique_ptr<NodeStorage>> nodes;
    void* head = nullptr;

    void* FindMutable(VkStructureType sType) {
        auto* cur = static_cast<VkBaseOutStructure*>(head);
        while (cur != nullptr) {
            if (cur->sType == sType) {
                return cur;
            }
            cur = cur->pNext;
        }
        return nullptr;
    }
};

bool ClonePNextPrefixThroughTargets(const void* origHead,
                                    const VkStructureType* targets,
                                    size_t targetCount,
                                    ClonedPNextChain& outChain) {
    std::vector<const VkBaseInStructure*> prefix;
    size_t lastTargetIdx = 0;
    bool foundAny = false;

    const auto* cur = static_cast<const VkBaseInStructure*>(origHead);
    while (cur != nullptr) {
        prefix.push_back(cur);
        for (size_t t = 0; t < targetCount; ++t) {
            if (cur->sType == targets[t]) {
                lastTargetIdx = prefix.size() - 1;
                foundAny = true;
            }
        }
        cur = cur->pNext;
        if (prefix.size() >= 256) {
            if (cur != nullptr) {
                return false;
            }
            break;
        }
    }

    if (!foundAny) {
        outChain.head = const_cast<void*>(origHead);
        return true;
    }

    const size_t cloneCount = lastTargetIdx + 1;
    outChain.nodes.reserve(cloneCount);
    for (size_t i = 0; i < cloneCount; ++i) {
        const size_t sz = KnownFeatureStructSize(prefix[i]->sType);
        if (sz == 0 || sz > sizeof(ClonedPNextChain::NodeStorage::bytes)) {
            LogWarn("Unknown VkDeviceCreateInfo pNext sType=%lld (size=%zu); skipping clone "
                    "(FP16/Wave32/SAFE_RT feature patching bypassed)",
                    static_cast<long long>(prefix[i]->sType),
                    sz);
            return false;
        }
        auto node = std::make_unique<ClonedPNextChain::NodeStorage>();
        std::memcpy(node->bytes, prefix[i], sz);
        outChain.nodes.push_back(std::move(node));
    }

    for (size_t i = 0; i < cloneCount; ++i) {
        auto* base = reinterpret_cast<VkBaseOutStructure*>(outChain.nodes[i]->bytes);
        base->pNext = (i + 1 < cloneCount)
                          ? reinterpret_cast<VkBaseOutStructure*>(outChain.nodes[i + 1]->bytes)
                          : const_cast<VkBaseOutStructure*>(
                                reinterpret_cast<const VkBaseOutStructure*>(prefix[lastTargetIdx]->pNext));
    }
    outChain.head = outChain.nodes[0]->bytes;
    return true;
}

template <typename Fn>
void LoadDeviceFn(const DeviceState& dev, const char* name, Fn& outFn) {
    if (!dev.getDeviceProcAddr) {
        outFn = nullptr;
        return;
    }
    outFn = reinterpret_cast<Fn>(dev.getDeviceProcAddr(dev.device, name));
}

void ResolveDeviceFunctions(DeviceState& dev) {
    LoadDeviceFn(dev, "vkDestroyDevice", dev.destroyDevice);
    LoadDeviceFn(dev, "vkGetDeviceQueue", dev.getDeviceQueue);
    LoadDeviceFn(dev, "vkGetDeviceQueue2", dev.getDeviceQueue2);
    LoadDeviceFn(dev, "vkQueueSubmit", dev.queueSubmit);
    LoadDeviceFn(dev, "vkQueueWaitIdle", dev.queueWaitIdle);
    LoadDeviceFn(dev, "vkDeviceWaitIdle", dev.deviceWaitIdle);
    LoadDeviceFn(dev, "vkWaitForFences", dev.waitForFences);
    LoadDeviceFn(dev, "vkResetFences", dev.resetFences);
    LoadDeviceFn(dev, "vkCreateSemaphore", dev.createSemaphore);
    LoadDeviceFn(dev, "vkDestroySemaphore", dev.destroySemaphore);
    LoadDeviceFn(dev, "vkCreateFence", dev.createFence);
    LoadDeviceFn(dev, "vkDestroyFence", dev.destroyFence);

    LoadDeviceFn(dev, "vkCreateSwapchainKHR", dev.createSwapchainKHR);
    LoadDeviceFn(dev, "vkDestroySwapchainKHR", dev.destroySwapchainKHR);
    LoadDeviceFn(dev, "vkGetSwapchainImagesKHR", dev.getSwapchainImagesKHR);
    LoadDeviceFn(dev, "vkAcquireNextImageKHR", dev.acquireNextImageKHR);
    LoadDeviceFn(dev, "vkAcquireNextImage2KHR", dev.acquireNextImage2KHR);
    LoadDeviceFn(dev, "vkQueuePresentKHR", dev.queuePresentKHR);

    LoadDeviceFn(dev, "vkGetSwapchainGrallocUsageANDROID", dev.getSwapchainGrallocUsageANDROID);
    LoadDeviceFn(dev, "vkGetSwapchainGrallocUsage2ANDROID", dev.getSwapchainGrallocUsage2ANDROID);
    LoadDeviceFn(dev, "vkAcquireImageANDROID", dev.acquireImageANDROID);
    LoadDeviceFn(dev, "vkQueueSignalReleaseImageANDROID", dev.queueSignalReleaseImageANDROID);

    LoadDeviceFn(dev, "vkCreateImage", dev.createImage);
    LoadDeviceFn(dev, "vkDestroyImage", dev.destroyImage);
    LoadDeviceFn(dev, "vkGetImageMemoryRequirements", dev.getImageMemoryRequirements);
    LoadDeviceFn(dev, "vkAllocateMemory", dev.allocateMemory);
    LoadDeviceFn(dev, "vkFreeMemory", dev.freeMemory);
    LoadDeviceFn(dev, "vkBindImageMemory", dev.bindImageMemory);
    LoadDeviceFn(dev, "vkCreateImageView", dev.createImageView);
    LoadDeviceFn(dev, "vkDestroyImageView", dev.destroyImageView);
    LoadDeviceFn(dev, "vkCreateFramebuffer", dev.createFramebuffer);
    LoadDeviceFn(dev, "vkDestroyFramebuffer", dev.destroyFramebuffer);

    LoadDeviceFn(dev, "vkCreateShaderModule", dev.createShaderModule);
    LoadDeviceFn(dev, "vkDestroyShaderModule", dev.destroyShaderModule);
    LoadDeviceFn(dev, "vkCreateSampler", dev.createSampler);
    LoadDeviceFn(dev, "vkDestroySampler", dev.destroySampler);
    LoadDeviceFn(dev, "vkCreateDescriptorSetLayout", dev.createDescriptorSetLayout);
    LoadDeviceFn(dev, "vkDestroyDescriptorSetLayout", dev.destroyDescriptorSetLayout);
    LoadDeviceFn(dev, "vkCreatePipelineLayout", dev.createPipelineLayout);
    LoadDeviceFn(dev, "vkDestroyPipelineLayout", dev.destroyPipelineLayout);
    LoadDeviceFn(dev, "vkCreatePipelineCache", dev.createPipelineCache);
    LoadDeviceFn(dev, "vkDestroyPipelineCache", dev.destroyPipelineCache);
    LoadDeviceFn(dev, "vkCreateComputePipelines", dev.createComputePipelines);
    LoadDeviceFn(dev, "vkDestroyPipeline", dev.destroyPipeline);
    LoadDeviceFn(dev, "vkCreateDescriptorPool", dev.createDescriptorPool);
    LoadDeviceFn(dev, "vkDestroyDescriptorPool", dev.destroyDescriptorPool);
    LoadDeviceFn(dev, "vkAllocateDescriptorSets", dev.allocateDescriptorSets);
    LoadDeviceFn(dev, "vkUpdateDescriptorSets", dev.updateDescriptorSets);

    LoadDeviceFn(dev, "vkCreateCommandPool", dev.createCommandPool);
    LoadDeviceFn(dev, "vkDestroyCommandPool", dev.destroyCommandPool);
    LoadDeviceFn(dev, "vkResetCommandPool", dev.resetCommandPool);
    LoadDeviceFn(dev, "vkAllocateCommandBuffers", dev.allocateCommandBuffers);
    LoadDeviceFn(dev, "vkFreeCommandBuffers", dev.freeCommandBuffers);
    LoadDeviceFn(dev, "vkResetCommandBuffer", dev.resetCommandBuffer);
    LoadDeviceFn(dev, "vkBeginCommandBuffer", dev.beginCommandBuffer);
    LoadDeviceFn(dev, "vkEndCommandBuffer", dev.endCommandBuffer);
    LoadDeviceFn(dev, "vkCmdBindPipeline", dev.cmdBindPipeline);
    LoadDeviceFn(dev, "vkCmdBindDescriptorSets", dev.cmdBindDescriptorSets);
    LoadDeviceFn(dev, "vkCmdPushConstants", dev.cmdPushConstants);
    LoadDeviceFn(dev, "vkCmdDispatch", dev.cmdDispatch);
    LoadDeviceFn(dev, "vkCmdPipelineBarrier", dev.cmdPipelineBarrier);
    LoadDeviceFn(dev, "vkCmdCopyBufferToImage", dev.cmdCopyBufferToImage);
    LoadDeviceFn(dev, "vkCmdCopyBufferToImage2", dev.cmdCopyBufferToImage2);
    LoadDeviceFn(dev, "vkCmdCopyBufferToImage2KHR", dev.cmdCopyBufferToImage2KHR);
    LoadDeviceFn(dev, "vkCmdCopyImage", dev.cmdCopyImage);
    LoadDeviceFn(dev, "vkCmdCopyImage2", dev.cmdCopyImage2);
    LoadDeviceFn(dev, "vkCmdCopyImage2KHR", dev.cmdCopyImage2KHR);
    LoadDeviceFn(dev, "vkCmdCopyImageToBuffer", dev.cmdCopyImageToBuffer);
    LoadDeviceFn(dev, "vkCmdCopyImageToBuffer2", dev.cmdCopyImageToBuffer2);
    LoadDeviceFn(dev, "vkCmdCopyImageToBuffer2KHR", dev.cmdCopyImageToBuffer2KHR);
    LoadDeviceFn(dev, "vkCmdResolveImage", dev.cmdResolveImage);
    LoadDeviceFn(dev, "vkCmdResolveImage2", dev.cmdResolveImage2);
    LoadDeviceFn(dev, "vkCmdResolveImage2KHR", dev.cmdResolveImage2KHR);
    LoadDeviceFn(dev, "vkCmdBlitImage", dev.cmdBlitImage);
    LoadDeviceFn(dev, "vkCmdBlitImage2", dev.cmdBlitImage2);
    LoadDeviceFn(dev, "vkCmdBlitImage2KHR", dev.cmdBlitImage2KHR);
    LoadDeviceFn(dev, "vkCmdBeginRenderPass", dev.cmdBeginRenderPass);
    LoadDeviceFn(dev, "vkCmdBeginRenderPass2", dev.cmdBeginRenderPass2);
    LoadDeviceFn(dev, "vkCmdBeginRenderPass2KHR", dev.cmdBeginRenderPass2KHR);
    LoadDeviceFn(dev, "vkCmdEndRenderPass", dev.cmdEndRenderPass);
    LoadDeviceFn(dev, "vkCmdEndRenderPass2", dev.cmdEndRenderPass2);
    LoadDeviceFn(dev, "vkCmdEndRenderPass2KHR", dev.cmdEndRenderPass2KHR);
    LoadDeviceFn(dev, "vkCmdNextSubpass", dev.cmdNextSubpass);
    LoadDeviceFn(dev, "vkCmdNextSubpass2", dev.cmdNextSubpass2);
    LoadDeviceFn(dev, "vkCmdNextSubpass2KHR", dev.cmdNextSubpass2KHR);
    LoadDeviceFn(dev, "vkCmdBeginRendering", dev.cmdBeginRendering);
    LoadDeviceFn(dev, "vkCmdBeginRenderingKHR", dev.cmdBeginRenderingKHR);
    LoadDeviceFn(dev, "vkCmdEndRendering", dev.cmdEndRendering);
    LoadDeviceFn(dev, "vkCmdEndRenderingKHR", dev.cmdEndRenderingKHR);
    LoadDeviceFn(dev, "vkCmdClearAttachments", dev.cmdClearAttachments);
    LoadDeviceFn(dev, "vkCmdSetViewport", dev.cmdSetViewport);
    LoadDeviceFn(dev, "vkCmdSetViewportWithCount", dev.cmdSetViewportWithCount);
    LoadDeviceFn(dev, "vkCmdSetViewportWithCountEXT", dev.cmdSetViewportWithCountEXT);
    LoadDeviceFn(dev, "vkCmdSetScissor", dev.cmdSetScissor);
    LoadDeviceFn(dev, "vkCmdSetScissorWithCount", dev.cmdSetScissorWithCount);
    LoadDeviceFn(dev, "vkCmdSetScissorWithCountEXT", dev.cmdSetScissorWithCountEXT);

    dev.defaultComputeQueueFamily = 0;
    if (dev.physicalDevice && !dev.physicalDevice->queueFamilies.empty()) {
        uint32_t anyCompute = UINT32_MAX;
        for (uint32_t i = 0; i < dev.physicalDevice->queueFamilies.size(); ++i) {
            const VkQueueFlags flags = dev.physicalDevice->queueFamilies[i].queueFlags;
            if ((flags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) ==
                (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) {
                dev.defaultComputeQueueFamily = i;
                anyCompute = i;
                break;
            }
            if (anyCompute == UINT32_MAX && (flags & VK_QUEUE_COMPUTE_BIT) != 0) {
                anyCompute = i;
            }
        }
        if (anyCompute != UINT32_MAX) {
            dev.defaultComputeQueueFamily = anyCompute;
        }
    }
}


}  // namespace

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkEnumerateDeviceExtensionProperties(
    VkPhysicalDevice physicalDevice,
    const char* pLayerName,
    uint32_t* pPropertyCount,
    VkExtensionProperties* pProperties) {
    if (!pPropertyCount) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    auto phys = DispatchTable::Instance().GetOrRegisterPhysicalDevice(physicalDevice);
    if (!phys || !phys->instance || !phys->instance->enumerateDeviceExtensionProperties) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    auto realEnum = phys->instance->enumerateDeviceExtensionProperties;
    phys->EnsureQueried();
    if (!ConfigManager::Instance().SafeRtEnabled() || pLayerName != nullptr) {
        return realEnum(physicalDevice, pLayerName, pPropertyCount, pProperties);
    }

    uint32_t totalCount = 0;
    VkResult res = realEnum(physicalDevice, nullptr, &totalCount, nullptr);
    if (res != VK_SUCCESS) {
        return res;
    }

    std::vector<VkExtensionProperties> raw(totalCount);
    if (totalCount > 0) {
        res = realEnum(physicalDevice, nullptr, &totalCount, raw.data());
        if (res != VK_SUCCESS && res != VK_INCOMPLETE) {
            return res;
        }
        raw.resize(totalCount);
    }

    std::vector<VkExtensionProperties> filtered;
    filtered.reserve(raw.size());
    for (const auto& ext : raw) {
        if (!IsBlockedRtExtension(ext.extensionName)) {
            filtered.push_back(ext);
        }
    }

    if (pProperties == nullptr) {
        *pPropertyCount = static_cast<uint32_t>(filtered.size());
        return VK_SUCCESS;
    }

    const uint32_t capacity = *pPropertyCount;
    const uint32_t toCopy = std::min(capacity, static_cast<uint32_t>(filtered.size()));
    if (toCopy > 0) {
        std::memcpy(pProperties, filtered.data(), toCopy * sizeof(VkExtensionProperties));
    }
    *pPropertyCount = toCopy;
    return (capacity < filtered.size()) ? VK_INCOMPLETE : VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL Hook_vkGetPhysicalDeviceFeatures2(
    VkPhysicalDevice physicalDevice,
    VkPhysicalDeviceFeatures2* pFeatures) {
    auto phys = DispatchTable::Instance().GetOrRegisterPhysicalDevice(physicalDevice);
    if (!phys || !phys->instance || !phys->instance->getPhysicalDeviceFeatures2 || !pFeatures) {
        return;
    }
    phys->EnsureQueried();
    phys->instance->getPhysicalDeviceFeatures2(physicalDevice, pFeatures);
    if (ConfigManager::Instance().SafeRtEnabled()) {
        SanitizeRtFeaturesChain(pFeatures->pNext);
    }
}

VKAPI_ATTR void VKAPI_CALL Hook_vkGetPhysicalDeviceFeatures2KHR(
    VkPhysicalDevice physicalDevice,
    VkPhysicalDeviceFeatures2* pFeatures) {
    auto phys = DispatchTable::Instance().GetOrRegisterPhysicalDevice(physicalDevice);
    if (!phys || !phys->instance || !pFeatures) {
        return;
    }
    phys->EnsureQueried();
    PFN_vkGetPhysicalDeviceFeatures2 fn = phys->instance->getPhysicalDeviceFeatures2KHR
                                              ? phys->instance->getPhysicalDeviceFeatures2KHR
                                              : phys->instance->getPhysicalDeviceFeatures2;
    if (!fn) {
        return;
    }
    fn(physicalDevice, pFeatures);
    if (ConfigManager::Instance().SafeRtEnabled()) {
        SanitizeRtFeaturesChain(pFeatures->pNext);
    }
}

namespace {

void SanitizeRtPropertiesChain(void* pNext) {
    auto* cur = static_cast<VkBaseOutStructure*>(pNext);
    while (cur != nullptr) {
        switch (cur->sType) {
#ifdef VK_KHR_ray_tracing_pipeline
            case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_PROPERTIES_KHR: {
                auto* p = reinterpret_cast<VkPhysicalDeviceRayTracingPipelinePropertiesKHR*>(cur);
                p->shaderGroupHandleSize = 0u;
                p->maxRayRecursionDepth = 0u;
                p->maxShaderGroupStride = 0u;
                p->shaderGroupBaseAlignment = 0u;
                p->shaderGroupHandleCaptureReplaySize = 0u;
                p->maxRayDispatchInvocationCount = 0u;
                p->shaderGroupHandleAlignment = 0u;
                p->maxRayHitAttributeSize = 0u;
                break;
            }
#endif
#ifdef VK_KHR_acceleration_structure
            case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR: {
                auto* p = reinterpret_cast<VkPhysicalDeviceAccelerationStructurePropertiesKHR*>(cur);
                p->maxGeometryCount = 0u;
                p->maxInstanceCount = 0u;
                p->maxPrimitiveCount = 0u;
                p->maxPerStageDescriptorAccelerationStructures = 0u;
                p->maxPerStageDescriptorUpdateAfterBindAccelerationStructures = 0u;
                p->maxDescriptorSetAccelerationStructures = 0u;
                p->maxDescriptorSetUpdateAfterBindAccelerationStructures = 0u;
                p->minAccelerationStructureScratchOffsetAlignment = 0u;
                break;
            }
#endif
#ifdef VK_EXT_opacity_micromap
            case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_OPACITY_MICROMAP_PROPERTIES_EXT: {
                auto* p = reinterpret_cast<VkPhysicalDeviceOpacityMicromapPropertiesEXT*>(cur);
                p->maxOpacity2StateSubdivisionLevel = 0u;
                p->maxOpacity4StateSubdivisionLevel = 0u;
                break;
            }
#endif
            default:
                break;
        }
        cur = cur->pNext;
    }
}

void AppendBlockedRtTargets(std::vector<VkStructureType>& targets) {
#ifdef VK_KHR_ray_tracing_pipeline
    targets.push_back(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_FEATURES_KHR);
#endif
#ifdef VK_KHR_ray_query
    targets.push_back(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR);
#endif
#ifdef VK_KHR_acceleration_structure
    targets.push_back(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR);
#endif
#ifdef VK_KHR_ray_tracing_maintenance1
    targets.push_back(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_MAINTENANCE_1_FEATURES_KHR);
#endif
#ifdef VK_KHR_ray_tracing_position_fetch
    targets.push_back(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_POSITION_FETCH_FEATURES_KHR);
#endif
#ifdef VK_EXT_pipeline_library_group_handles
    targets.push_back(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_LIBRARY_GROUP_HANDLES_FEATURES_EXT);
#endif
#ifdef VK_EXT_opacity_micromap
    targets.push_back(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_OPACITY_MICROMAP_FEATURES_EXT);
#endif
}

void ComputeWsiExtFlags(const std::vector<const char*>& exts,
                        uint32_t effectiveApi,
                        bool& outMutableSwapchain,
                        bool& outImageFormatList,
                        bool& outExtendedUsage) {
    outMutableSwapchain = HasExtension(exts, VK_KHR_SWAPCHAIN_MUTABLE_FORMAT_EXTENSION_NAME);
    outImageFormatList = (effectiveApi >= VK_API_VERSION_1_2) ||
                         HasExtension(exts, VK_KHR_IMAGE_FORMAT_LIST_EXTENSION_NAME);
    outExtendedUsage = (effectiveApi >= VK_API_VERSION_1_1) ||
                       HasExtension(exts, VK_KHR_MAINTENANCE2_EXTENSION_NAME);
}

void RegisterDeviceQueue(const std::shared_ptr<DeviceState>& devState,
                         uint32_t queueFamilyIndex,
                         VkQueue queue) {
    if (!devState || queue == VK_NULL_HANDLE) {
        return;
    }
    auto qState = std::make_shared<QueueState>();
    qState->queue = queue;
    qState->device = devState;
    qState->queueFamilyIndex = queueFamilyIndex;
    if (devState->physicalDevice &&
        queueFamilyIndex < devState->physicalDevice->queueFamilies.size()) {
        const VkQueueFlags flags =
            devState->physicalDevice->queueFamilies[queueFamilyIndex].queueFlags;
        qState->supportsGraphics = (flags & VK_QUEUE_GRAPHICS_BIT) != 0;
        qState->supportsCompute = (flags & VK_QUEUE_COMPUTE_BIT) != 0;
        qState->supportsTransfer = (flags & VK_QUEUE_TRANSFER_BIT) != 0;
    }
    DispatchTable::Instance().AddQueue(std::move(qState));
}

}  // namespace

VKAPI_ATTR void VKAPI_CALL Hook_vkGetPhysicalDeviceProperties2(
    VkPhysicalDevice physicalDevice,
    VkPhysicalDeviceProperties2* pProperties) {
    auto phys = DispatchTable::Instance().GetOrRegisterPhysicalDevice(physicalDevice);
    if (!phys || !phys->instance || !phys->instance->getPhysicalDeviceProperties2 || !pProperties) {
        return;
    }
    phys->EnsureQueried();
    phys->instance->getPhysicalDeviceProperties2(physicalDevice, pProperties);
    if (ConfigManager::Instance().SafeRtEnabled()) {
        SanitizeRtPropertiesChain(pProperties->pNext);
    }
}

VKAPI_ATTR void VKAPI_CALL Hook_vkGetPhysicalDeviceProperties2KHR(
    VkPhysicalDevice physicalDevice,
    VkPhysicalDeviceProperties2* pProperties) {
    auto phys = DispatchTable::Instance().GetOrRegisterPhysicalDevice(physicalDevice);
    if (!phys || !phys->instance || !pProperties) {
        return;
    }
    phys->EnsureQueried();
    PFN_vkGetPhysicalDeviceProperties2 fn = phys->instance->getPhysicalDeviceProperties2KHR
                                                ? phys->instance->getPhysicalDeviceProperties2KHR
                                                : phys->instance->getPhysicalDeviceProperties2;
    if (!fn) {
        return;
    }
    fn(physicalDevice, pProperties);
    if (ConfigManager::Instance().SafeRtEnabled()) {
        SanitizeRtPropertiesChain(pProperties->pNext);
    }
}

VKAPI_ATTR VkResult VKAPI_CALL Hook_vkCreateDevice(
    VkPhysicalDevice physicalDevice,
    const VkDeviceCreateInfo* pCreateInfo,
    const VkAllocationCallbacks* pAllocator,
    VkDevice* pDevice) {
    auto phys = DispatchTable::Instance().GetOrRegisterPhysicalDevice(physicalDevice);
    if (!phys || !phys->instance || !phys->instance->createDevice || !pCreateInfo || !pDevice) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    phys->EnsureQueried();

    const bool safeRt = ConfigManager::Instance().SafeRtEnabled();
    std::vector<const char*> enabledExts;
    enabledExts.reserve(pCreateInfo->enabledExtensionCount + 6);
    bool removedRtExt = false;
    if (pCreateInfo->ppEnabledExtensionNames != nullptr) {
        for (uint32_t i = 0; i < pCreateInfo->enabledExtensionCount; ++i) {
            const char* extName = pCreateInfo->ppEnabledExtensionNames[i];
            if (!extName) {
                continue;
            }
            if (safeRt && IsBlockedRtExtension(extName)) {
                removedRtExt = true;
                continue;
            }
            enabledExts.push_back(extName);
        }
    }
    const std::vector<const char*> safeFilteredExts = enabledExts;

    const bool hasSwapchainExt = HasExtension(enabledExts, VK_KHR_SWAPCHAIN_EXTENSION_NAME);
    const bool hasNativeBufferExt = HasExtension(enabledExts, kVkAndroidNativeBufferExtName);
    const bool hasWsiExt = hasSwapchainExt || hasNativeBufferExt;
    const uint32_t effectiveApi =
        std::min(phys->properties.apiVersion, phys->instance->apiVersion);
    bool imageFormatListEnabled =
        (effectiveApi >= VK_API_VERSION_1_2) ||
        HasExtension(enabledExts, VK_KHR_IMAGE_FORMAT_LIST_EXTENSION_NAME);
    if (hasWsiExt && effectiveApi < VK_API_VERSION_1_2 && phys->supportsImageFormatList &&
        !imageFormatListEnabled) {
        enabledExts.push_back(VK_KHR_IMAGE_FORMAT_LIST_EXTENSION_NAME);
        imageFormatListEnabled = true;
    }

    bool extendedUsageEnabled =
        (effectiveApi >= VK_API_VERSION_1_1) ||
        HasExtension(enabledExts, VK_KHR_MAINTENANCE2_EXTENSION_NAME);
    bool mutableSwapchainEnabled =
        HasExtension(enabledExts, VK_KHR_SWAPCHAIN_MUTABLE_FORMAT_EXTENSION_NAME);
    if (hasSwapchainExt && !mutableSwapchainEnabled && phys->supportsSwapchainMutableFormat &&
        extendedUsageEnabled && imageFormatListEnabled) {
        enabledExts.push_back(VK_KHR_SWAPCHAIN_MUTABLE_FORMAT_EXTENSION_NAME);
        mutableSwapchainEnabled = true;
    }

    bool fp16Eligible = hasWsiExt && ConfigManager::Instance().Fp16Enabled() &&
                        effectiveApi >= VK_API_VERSION_1_1 &&
                        phys->supportsShaderFloat16 && phys->supportsShaderInt16;
    bool wave32Eligible =
        hasWsiExt && effectiveApi >= VK_API_VERSION_1_1 && phys->supportsWave32Compute;

    VkDeviceCreateInfo patchedInfo = *pCreateInfo;
    VkPhysicalDeviceFeatures localFeatures{};
    VkPhysicalDeviceShaderFloat16Int8Features localFp16Features{};
#ifdef VK_VERSION_1_3
    VkPhysicalDeviceSubgroupSizeControlFeatures localSubgroupFeatures{};
#endif
    ClonedPNextChain clonedChain;

    const auto* f2 = static_cast<const VkPhysicalDeviceFeatures2*>(
        FindPNextStruct(pCreateInfo->pNext, VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2));
    const auto* vk12 = static_cast<const VkPhysicalDeviceVulkan12Features*>(FindPNextStruct(
        pCreateInfo->pNext, VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES));
    const auto* fp16Ext =
        static_cast<const VkPhysicalDeviceShaderFloat16Int8Features*>(FindPNextStruct(
            pCreateInfo->pNext,
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES));
#ifdef VK_VERSION_1_3
    const auto* vk13 = static_cast<const VkPhysicalDeviceVulkan13Features*>(FindPNextStruct(
        pCreateInfo->pNext, VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES));
    const auto* subgrpExt =
        static_cast<const VkPhysicalDeviceSubgroupSizeControlFeatures*>(FindPNextStruct(
            pCreateInfo->pNext,
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_FEATURES));
#endif
    const bool callerHasInt16 = (f2 != nullptr)
                                    ? (f2->features.shaderInt16 == VK_TRUE)
                                    : (pCreateInfo->pEnabledFeatures != nullptr &&
                                       pCreateInfo->pEnabledFeatures->shaderInt16 == VK_TRUE);
    const bool callerHasFloat16 = (vk12 != nullptr && vk12->shaderFloat16 == VK_TRUE) ||
                                  (fp16Ext != nullptr && fp16Ext->shaderFloat16 == VK_TRUE);
#ifdef VK_VERSION_1_3
    const bool callerHasSubgroupCtrl =
        (vk13 != nullptr && vk13->subgroupSizeControl == VK_TRUE) ||
        (subgrpExt != nullptr && subgrpExt->subgroupSizeControl == VK_TRUE);
#else
    const bool callerHasSubgroupCtrl = false;
#endif

    if ((hasWsiExt && (fp16Eligible || wave32Eligible)) || safeRt) {
        const bool wantFp16 = fp16Eligible;
        const bool hasInt16 = !wantFp16 || callerHasInt16;
        const bool hasFloat16 = !wantFp16 || callerHasFloat16;
#ifdef VK_VERSION_1_3
        const bool hasSubgroupCtrl = !wave32Eligible || callerHasSubgroupCtrl;
#else
        const bool hasSubgroupCtrl = true;
#endif

        std::array<VkStructureType, 12> targets{};
        size_t targetCount = 0;
        auto addTarget = [&](VkStructureType st) {
            for (size_t i = 0; i < targetCount; ++i) {
                if (targets[i] == st) {
                    return;
                }
            }
            if (targetCount < targets.size()) {
                targets[targetCount++] = st;
            }
        };

        if (f2 != nullptr && !hasInt16) {
            addTarget(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2);
        }
        if (wantFp16 && !hasFloat16) {
            if (vk12 != nullptr) {
                addTarget(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES);
            } else if (fp16Ext != nullptr) {
                addTarget(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES);
            }
        }
#ifdef VK_VERSION_1_3
        if (wave32Eligible && !hasSubgroupCtrl) {
            if (vk13 != nullptr) {
                addTarget(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES);
            } else if (subgrpExt != nullptr) {
                addTarget(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_FEATURES);
            }
        }
#endif
        if (safeRt) {
#ifdef VK_KHR_ray_tracing_pipeline
            addTarget(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_FEATURES_KHR);
#endif
#ifdef VK_KHR_ray_query
            addTarget(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR);
#endif
#ifdef VK_KHR_acceleration_structure
            addTarget(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR);
#endif
#ifdef VK_KHR_ray_tracing_maintenance1
            addTarget(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_MAINTENANCE_1_FEATURES_KHR);
#endif
#ifdef VK_KHR_ray_tracing_position_fetch
            addTarget(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_POSITION_FETCH_FEATURES_KHR);
#endif
#ifdef VK_EXT_pipeline_library_group_handles
            addTarget(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_LIBRARY_GROUP_HANDLES_FEATURES_EXT);
#endif
#ifdef VK_EXT_opacity_micromap
            addTarget(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_OPACITY_MICROMAP_FEATURES_EXT);
#endif
        }

        const bool clonedOk =
            (targetCount == 0) ||
            ClonePNextPrefixThroughTargets(
                pCreateInfo->pNext, targets.data(), targetCount, clonedChain);
        if (clonedOk && targetCount > 0) {
            patchedInfo.pNext = clonedChain.head;
        } else if (!clonedOk && targetCount > 0) {
            LogWarn("Could not safely clone VkDeviceCreateInfo pNext chain; skipping in-place caller mutation");
            // Never const_cast caller structs (UB/SIGSEGV on read-only or shared pNext memory).
            if (removedRtExt) {
                enabledExts.clear();
                for (uint32_t i = 0; i < pCreateInfo->enabledExtensionCount; ++i) {
                    if (pCreateInfo->ppEnabledExtensionNames[i]) {
                        enabledExts.push_back(pCreateInfo->ppEnabledExtensionNames[i]);
                    }
                }
                if (hasWsiExt && effectiveApi < VK_API_VERSION_1_2 && phys->supportsImageFormatList &&
                    !HasExtension(enabledExts, VK_KHR_IMAGE_FORMAT_LIST_EXTENSION_NAME)) {
                    enabledExts.push_back(VK_KHR_IMAGE_FORMAT_LIST_EXTENSION_NAME);
                }
                if (hasSwapchainExt && phys->supportsSwapchainMutableFormat &&
                    extendedUsageEnabled && imageFormatListEnabled &&
                    !HasExtension(enabledExts, VK_KHR_SWAPCHAIN_MUTABLE_FORMAT_EXTENSION_NAME)) {
                    enabledExts.push_back(VK_KHR_SWAPCHAIN_MUTABLE_FORMAT_EXTENSION_NAME);
                }
                removedRtExt = false;
            }
        }

        auto findMut = [&](VkStructureType st) -> void* {
            return clonedOk ? clonedChain.FindMutable(st) : nullptr;
        };
        auto setBool = [&](VkBool32& field, VkBool32 val) {
            if (clonedOk) {
                field = val;
            }
        };

        if (safeRt && clonedOk) {
            SanitizeRtFeaturesChain(const_cast<void*>(patchedInfo.pNext));
        }

        if (wantFp16) {
            if (!hasInt16) {
                if (f2 != nullptr) {
                    auto* mutF2 = static_cast<VkPhysicalDeviceFeatures2*>(
                        findMut(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2));
                    if (mutF2 != nullptr) {
                        setBool(mutF2->features.shaderInt16, VK_TRUE);
                    } else {
                        fp16Eligible = false;
                    }
                } else {
                    if (pCreateInfo->pEnabledFeatures != nullptr) {
                        localFeatures = *pCreateInfo->pEnabledFeatures;
                    }
                    localFeatures.shaderInt16 = VK_TRUE;
                    patchedInfo.pEnabledFeatures = &localFeatures;
                }
            }
            if (fp16Eligible && !hasFloat16) {
                if (vk12 != nullptr) {
                    auto* mutVk12 = static_cast<VkPhysicalDeviceVulkan12Features*>(
                        findMut(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES));
                    if (mutVk12 != nullptr) {
                        setBool(mutVk12->shaderFloat16, VK_TRUE);
                    } else {
                        fp16Eligible = false;
                    }
                } else if (fp16Ext != nullptr) {
                    auto* mutFp16 = static_cast<VkPhysicalDeviceShaderFloat16Int8Features*>(
                        findMut(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES));
                    if (mutFp16 != nullptr) {
                        setBool(mutFp16->shaderFloat16, VK_TRUE);
                        if (effectiveApi < VK_API_VERSION_1_2 &&
                            phys->supportsShaderFloat16Int8Ext &&
                            !HasExtension(enabledExts, VK_KHR_SHADER_FLOAT16_INT8_EXTENSION_NAME)) {
                            enabledExts.push_back(VK_KHR_SHADER_FLOAT16_INT8_EXTENSION_NAME);
                        }
                    } else {
                        fp16Eligible = false;
                    }
                } else {
                    localFp16Features.sType =
                        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES;
                    localFp16Features.shaderFloat16 = VK_TRUE;
                    localFp16Features.pNext = const_cast<void*>(patchedInfo.pNext);
                    patchedInfo.pNext = &localFp16Features;
                    if (effectiveApi < VK_API_VERSION_1_2 &&
                        phys->supportsShaderFloat16Int8Ext &&
                        !HasExtension(enabledExts, VK_KHR_SHADER_FLOAT16_INT8_EXTENSION_NAME)) {
                        enabledExts.push_back(VK_KHR_SHADER_FLOAT16_INT8_EXTENSION_NAME);
                    }
                }
            }
        } else {
            fp16Eligible = false;
        }

#ifdef VK_VERSION_1_3
        if (wave32Eligible && !hasSubgroupCtrl) {
            if (vk13 != nullptr) {
                auto* mutVk13 = static_cast<VkPhysicalDeviceVulkan13Features*>(
                    findMut(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES));
                if (mutVk13 != nullptr) {
                    setBool(mutVk13->subgroupSizeControl, VK_TRUE);
                } else {
                    wave32Eligible = false;
                }
            } else if (subgrpExt != nullptr) {
                auto* mutSubgrp = static_cast<VkPhysicalDeviceSubgroupSizeControlFeatures*>(
                    findMut(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_FEATURES));
                if (mutSubgrp != nullptr) {
                    setBool(mutSubgrp->subgroupSizeControl, VK_TRUE);
                    if (effectiveApi < VK_API_VERSION_1_3 &&
                        phys->supportsSubgroupSizeControlExt &&
                        !HasExtension(enabledExts, VK_EXT_SUBGROUP_SIZE_CONTROL_EXTENSION_NAME)) {
                        enabledExts.push_back(VK_EXT_SUBGROUP_SIZE_CONTROL_EXTENSION_NAME);
                    }
                } else {
                    wave32Eligible = false;
                }
            } else {
                localSubgroupFeatures.sType =
                    VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_FEATURES;
                localSubgroupFeatures.subgroupSizeControl = VK_TRUE;
                localSubgroupFeatures.pNext = const_cast<void*>(patchedInfo.pNext);
                patchedInfo.pNext = &localSubgroupFeatures;
                if (effectiveApi < VK_API_VERSION_1_3 &&
                    phys->supportsSubgroupSizeControlExt &&
                    !HasExtension(enabledExts, VK_EXT_SUBGROUP_SIZE_CONTROL_EXTENSION_NAME)) {
                    enabledExts.push_back(VK_EXT_SUBGROUP_SIZE_CONTROL_EXTENSION_NAME);
                }
            }
        }
#endif
    } else {
        fp16Eligible = false;
        wave32Eligible = false;
    }

    patchedInfo.enabledExtensionCount = static_cast<uint32_t>(enabledExts.size());
    patchedInfo.ppEnabledExtensionNames = enabledExts.empty() ? nullptr : enabledExts.data();

    VkResult res =
        phys->instance->createDevice(physicalDevice, &patchedInfo, pAllocator, pDevice);
    if (res != VK_SUCCESS) {
        LogWarn("vkCreateDevice with FSR feature/extension patch returned %d; retrying baseline",
                static_cast<int>(res));
        fp16Eligible = hasWsiExt && ConfigManager::Instance().Fp16Enabled() &&
                       effectiveApi >= VK_API_VERSION_1_1 && callerHasInt16 && callerHasFloat16;
        wave32Eligible = hasWsiExt && phys->supportsWave32Compute && callerHasSubgroupCtrl;
        ComputeWsiExtFlags(safeFilteredExts,
                           effectiveApi,
                           mutableSwapchainEnabled,
                           imageFormatListEnabled,
                           extendedUsageEnabled);
        VkDeviceCreateInfo fallbackInfo = *pCreateInfo;
        ClonedPNextChain rtOnlyClone;
        if (removedRtExt) {
            fallbackInfo.enabledExtensionCount = static_cast<uint32_t>(safeFilteredExts.size());
            fallbackInfo.ppEnabledExtensionNames =
                safeFilteredExts.empty() ? nullptr : safeFilteredExts.data();
            if (safeRt && pCreateInfo->pNext != nullptr) {
                std::vector<VkStructureType> rtTargets;
                AppendBlockedRtTargets(rtTargets);
                if (!rtTargets.empty() &&
                    ClonePNextPrefixThroughTargets(
                        pCreateInfo->pNext, rtTargets.data(), rtTargets.size(), rtOnlyClone)) {
                    SanitizeRtFeaturesChain(rtOnlyClone.head);
                    fallbackInfo.pNext = rtOnlyClone.head;
                } else {
                    // Do not strip RT extensions if we cannot safely clone & clear RT feature bits.
                    fallbackInfo = *pCreateInfo;
                    removedRtExt = false;
                }
            }
        }
        res = phys->instance->createDevice(physicalDevice, &fallbackInfo, pAllocator, pDevice);
        if (res != VK_SUCCESS && removedRtExt) {
            LogWarn("vkCreateDevice without RT extensions failed (%d); retrying unmodified caller pCreateInfo",
                    static_cast<int>(res));
            res = phys->instance->createDevice(physicalDevice, pCreateInfo, pAllocator, pDevice);
            if (res == VK_SUCCESS) {
                std::vector<const char*> origExts;
                origExts.reserve(pCreateInfo->enabledExtensionCount);
                if (pCreateInfo->ppEnabledExtensionNames != nullptr) {
                    for (uint32_t i = 0; i < pCreateInfo->enabledExtensionCount; ++i) {
                        if (pCreateInfo->ppEnabledExtensionNames[i]) {
                            origExts.push_back(pCreateInfo->ppEnabledExtensionNames[i]);
                        }
                    }
                }
                ComputeWsiExtFlags(origExts,
                                   effectiveApi,
                                   mutableSwapchainEnabled,
                                   imageFormatListEnabled,
                                   extendedUsageEnabled);
            }
        }
        if (res != VK_SUCCESS) {
            return res;
        }
    }

    auto devState = std::make_shared<DeviceState>();
    devState->device = *pDevice;
    devState->physicalDevice = phys;
    devState->mutableSwapchainFormatEnabled = mutableSwapchainEnabled;
    devState->supportsImageFormatList = imageFormatListEnabled;
    devState->supportsExtendedUsage = extendedUsageEnabled;
    devState->getDeviceProcAddr = phys->instance->getDeviceProcAddr;
    ResolveDeviceFunctions(*devState);

    if (hasWsiExt) {
        devState->pipeline = std::make_unique<Fsr1Pipeline>();
        if (!devState->pipeline->Initialize(*devState, fp16Eligible, wave32Eligible)) {
            devState->pipeline.reset();
        }
    }

    const bool fsrReady = (devState->pipeline && devState->pipeline->IsReady());
    devState->hasSwapchainExt = hasSwapchainExt;
    devState->hasNativeBufferExt = hasNativeBufferExt;
    devState->canEverUpscale =
        fsrReady && (hasSwapchainExt || (hasNativeBufferExt && IsHalForceScaleEnabled()));
    const char* wsiLabel = (hasSwapchainExt && hasNativeBufferExt)
                               ? "HAL_ANB+KHR"
                               : (hasSwapchainExt ? "KHR_swapchain"
                                                  : (hasNativeBufferExt ? "HAL_ANB" : "none"));
    LogInfo("Device initialized (wsi=%s, fp16=%d, wave32=%d, safe_rt=%d, fsrReady=%d, upscaleHooks=%d)",
            wsiLabel,
            (fsrReady && devState->pipeline->IsUsingFp16()) ? 1 : 0,
            (fsrReady && devState->pipeline->IsUsingWave32()) ? 1 : 0,
            safeRt ? 1 : 0,
            fsrReady ? 1 : 0,
            devState->canEverUpscale ? 1 : 0);

    DispatchTable::Instance().AddDevice(std::move(devState));
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL Hook_vkDestroyDevice(
    VkDevice device,
    const VkAllocationCallbacks* pAllocator) {
    if (device == VK_NULL_HANDLE) {
        return;
    }
    std::vector<std::shared_ptr<SwapchainState>> leftoverSwapchains;
    std::vector<std::shared_ptr<HalWsiImageState>> leftoverHalImages;
    std::vector<VkFramebuffer> leftoverShadowFbs;
    auto devState = DispatchTable::Instance().RemoveByDevice(
        device, leftoverSwapchains, leftoverHalImages, leftoverShadowFbs);
    if (!devState) {
        return;
    }

    for (auto& sc : leftoverSwapchains) {
        if (sc) {
            DestroySwapchainResources(*sc);
        }
    }
    for (auto& hal : leftoverHalImages) {
        if (hal) {
            DestroyHalWsiImageResources(*hal,
                                        hal->hasCustomAllocator ? &hal->customAllocator : nullptr);
        }
    }
    if (devState->destroyFramebuffer) {
        for (VkFramebuffer sfb : leftoverShadowFbs) {
            if (sfb != VK_NULL_HANDLE) {
                devState->destroyFramebuffer(device, sfb, nullptr);
            }
        }
    }

    if (devState->pipeline) {
        devState->pipeline->Destroy(*devState);
        devState->pipeline.reset();
    }

    if (devState->destroyDevice) {
        devState->destroyDevice(device, pAllocator);
    }
    // Refresh after destroyDevice so Mesa/RADV flushes its Fossilize DB to disk first.
    ConfigManager::Instance().RefreshShaderCacheTelemetry();
}

VKAPI_ATTR void VKAPI_CALL Hook_vkGetDeviceQueue(
    VkDevice device,
    uint32_t queueFamilyIndex,
    uint32_t queueIndex,
    VkQueue* pQueue) {
    auto devState = DispatchTable::Instance().GetDevice(device);
    if (!devState || !devState->getDeviceQueue) {
        return;
    }
    devState->getDeviceQueue(device, queueFamilyIndex, queueIndex, pQueue);
    if (pQueue && *pQueue != VK_NULL_HANDLE) {
        RegisterDeviceQueue(devState, queueFamilyIndex, *pQueue);
    }
}

VKAPI_ATTR void VKAPI_CALL Hook_vkGetDeviceQueue2(
    VkDevice device,
    const VkDeviceQueueInfo2* pQueueInfo,
    VkQueue* pQueue) {
    auto devState = DispatchTable::Instance().GetDevice(device);
    if (!devState || !devState->getDeviceQueue2) {
        return;
    }
    devState->getDeviceQueue2(device, pQueueInfo, pQueue);
    if (pQueueInfo && pQueue && *pQueue != VK_NULL_HANDLE) {
        RegisterDeviceQueue(devState, pQueueInfo->queueFamilyIndex, *pQueue);
    }
}


}  // namespace radv_fsr
