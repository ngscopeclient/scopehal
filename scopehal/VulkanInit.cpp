/***********************************************************************************************************************
*                                                                                                                      *
* libscopehal                                                                                                          *
*                                                                                                                      *
* Copyright (c) 2012-2026 Andrew D. Zonenberg and contributors                                                         *
* All rights reserved.                                                                                                 *
*                                                                                                                      *
* Redistribution and use in source and binary forms, with or without modification, are permitted provided that the     *
* following conditions are met:                                                                                        *
*                                                                                                                      *
*    * Redistributions of source code must retain the above copyright notice, this list of conditions, and the         *
*      following disclaimer.                                                                                           *
*                                                                                                                      *
*    * Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the       *
*      following disclaimer in the documentation and/or other materials provided with the distribution.                *
*                                                                                                                      *
*    * Neither the name of the author nor the names of any contributors may be used to endorse or promote products     *
*      derived from this software without specific prior written permission.                                           *
*                                                                                                                      *
* THIS SOFTWARE IS PROVIDED BY THE AUTHORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED   *
* TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL *
* THE AUTHORS BE HELD LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES        *
* (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR       *
* BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT *
* (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE       *
* POSSIBILITY OF SUCH DAMAGE.                                                                                          *
*                                                                                                                      *
***********************************************************************************************************************/

/**
	@file
	@author Andrew D. Zonenberg
	@brief Vulkan initialization
	@ingroup vksupport
 */
#include "scopehal.h"
#include <glslang_c_interface.h>
#include "PipelineCacheManager.h"
#include "QueueManager.h"
#include <GLFW/glfw3.h>

//Lots of warnings here, disable them
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wpedantic"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wsign-compare"
#include <vkFFT.h>
#pragma GCC diagnostic pop

using namespace std;

/**
	@brief Global Vulkan context
	@ingroup vksupport
 */
vk::raii::Context g_vkContext;

/**
	@brief Global Vulkan instance
	@ingroup vksupport
 */
unique_ptr<vk::raii::Instance> g_vkInstance;

/**
	@brief The Vulkan device selected for compute operations (may or may not be same device as rendering)
	@ingroup vksupport
 */
shared_ptr<vk::raii::Device> g_vkComputeDevice;

/**
	@brief Command pool for AcceleratorBuffer transfers
	@ingroup vksupport

	This is a single global resource interlocked by g_vkTransferMutex and is used for convenience and code simplicity
	when parallelism isn't that important.
 */
unique_ptr<vk::raii::CommandPool> g_vkTransferCommandPool;

/**
	@brief Command buffer for AcceleratorBuffer transfers
	@ingroup vksupport

	This is a single global resource interlocked by g_vkTransferMutex and is used for convenience and code simplicity
	when parallelism isn't that important.
 */
unique_ptr<vk::raii::CommandBuffer> g_vkTransferCommandBuffer;

/**
	@brief Queue for AcceleratorBuffer transfers
	@ingroup vksupport

	This is a single global resource interlocked by g_vkTransferMutex and is used for convenience and code simplicity
	when parallelism isn't that important.
 */
shared_ptr<QueueHandle> g_vkTransferQueue;

/**
	@brief Allocates QueueHandle objects
	@ingroup vksupport

	This is a single global resource, all QueueHandles must be obtained through this object.
 */
std::unique_ptr<QueueManager> g_vkQueueManager;

/**
	@brief Mutex for interlocking access to g_vkTransferCommandBuffer and g_vkTransferCommandPool
	@ingroup vksupport
 */
mutex g_vkTransferMutex;

/**
	@brief Vulkan memory type for CPU-based memory that is also GPU-readable
	@ingroup vksupport
 */
uint32_t g_vkPinnedMemoryType;

/**
	@brief Vulkan memory type for GPU-based memory (generally not CPU-readable, except on unified memory systems)
	@ingroup vksupport
 */
uint32_t g_vkLocalMemoryType;

/**
	@brief UUID of g_vkComputeDevice
	@ingroup vksupport
 */
uint8_t g_vkComputeDeviceUuid[16];

/**
	@brief Driver version of g_vkComputeDevice
	@ingroup vksupport
 */
uint32_t g_vkComputeDeviceDriverVer;

/**
	@brief Physical device for g_vkComputeDevice
	@ingroup vksupport
 */
vk::raii::PhysicalDevice* g_vkComputePhysicalDevice;

/**
	@brief Heap from which g_vkPinnedMemoryType is allocated
	@ingroup vksupport
 */
uint32_t g_vkPinnedMemoryHeap = 0;

/**
	@brief Heap from which g_vkLocalMemoryType is allocated
	@ingroup vksupport
 */
uint32_t g_vkLocalMemoryHeap = 0;

bool IsDevicePreferred(
	const vk::PhysicalDeviceProperties& a,
	const vk::PhysicalDeviceProperties& b);

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Feature flags indicating that we have support for specific data types / features on the GPU

/**
	@brief Indicates whether the float64 type is available for use in shaders and SSBOs
	@ingroup vksupport
 */
bool g_hasShaderFloat64 = false;

/**
	@brief Indicates whether the int64 type is available for use in shaders and SSBOs
	@ingroup vksupport
 */
bool g_hasShaderInt64 = false;

/**
	@brief Indicates whether the int16 type is available for use in shaders and SSBOs
	@ingroup vksupport
 */
bool g_hasShaderInt16 = false;

/**
	@brief Indicates whether the int8 type is available for use in shaders and SSBOs
	@ingroup vksupport
 */
bool g_hasShaderInt8 = false;

/**
	@brief Indicates whether atomic operations on the float type are available in shaders
	@ingroup vksupport
 */
bool g_hasShaderAtomicFloat = false;

/**
	@brief Indicates whether atomic operations on the int64 type are available in shaders
	@ingroup vksupport
 */
bool g_hasShaderAtomicInt64 = false;

/**
	@brief Indicates whether the VK_EXT_debug_utils extension is available
	@ingroup vksupport
 */
bool g_hasDebugUtils = false;

/**
	@brief Indicates whether the VK_EXT_memory_budget extension is available
	@ingroup vksupport
 */
bool g_hasMemoryBudget = false;

/**
	@brief Indicates whether the VK_KHR_push_descriptor extension is available
	@ingroup vksupport
 */
bool g_hasPushDescriptor = false;

/**
	@brief Indicates whether the Vulkan device is unified memory
	@ingroup vksupport

	Unified memory means that all memory allocations for compute shaders are from a single heap which is accessible
	to both the CPU and GPU with roughly equal performance, and there is no device-local memory with higher performance.

	For example, AMD APUs, Intel integrated GPUs, and Apple Silicon platforms are unified memory.

	Discrete PCIe GPUs typically are not.
 */
bool g_vulkanDeviceHasUnifiedMemory = false;

/**
	@brief Maximum size of a Vulkan dispatch group for compute shaders, in each axis
	@ingroup vksupport
 */
size_t g_maxComputeGroupCount[3] = {0};

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Feature flags indicating specific drivers, for bug workarounds

/**
	@brief Indicates that the Vulkan driver is Mesa on an Intel GPU
	@ingroup vksupport
 */
bool g_vulkanDeviceIsIntelMesa = false;

/**
	@brief Indicates that the Vulkan driver is Mesa on any GPU
	@ingroup vksupport
 */
bool g_vulkanDeviceIsAnyMesa = false;

/**
	@brief Indicates that the Vulkan driver is MoltenVK
	@ingroup vksupport
 */
bool g_vulkanDeviceIsMoltenVK = false;

/**
	@brief Indicates that the Vulkan driver is an Apple paravirtualization device
	@ingroup vksupport
 */
bool g_vulkanDeviceIsApplePV = false;

void VulkanCleanup();

bool VulkanInitInstance(
	bool skipGLFW,
	bool& vulkan11Available,
	bool& vulkan12Available,
	bool& hasPhysicalDeviceProperties2);

void VulkanPrintPhysicalDeviceInfo(
	size_t i,
	vk::raii::PhysicalDevice& device,
	bool hasPhysicalDeviceProperties2);

void VulkanCreateDevice(
	vk::raii::PhysicalDevice& device,
	bool vulkan11Available,
	bool vulkan12Available,
	bool hasPhysicalDeviceProperties2);

/**
	@brief Do context-level Vulkan initialization
	@ingroup vksupport

	@param skipGLFW Do not initialize GLFW.

	This is needed for headless use of libscopehal in unit tests or ATE applications, which may be executed on a
	machine that does not have a display server running
 */
bool VulkanInitInstance(
	bool skipGLFW,
	bool& vulkan11Available,
	bool& vulkan12Available,
	bool& hasPhysicalDeviceProperties2)
{
	//Get info about the Vulkan instance / loader as a whole
	auto extensions = g_vkContext.enumerateInstanceExtensionProperties();
	hasPhysicalDeviceProperties2 = false;
	bool hasXlibSurface = false;
	bool hasXcbSurface = false;
	for(auto e : extensions)
	{
		if(!strcmp((char*)e.extensionName, "VK_KHR_get_physical_device_properties2"))
		{
			LogDebug("VK_KHR_get_physical_device_properties2: supported\n");
			hasPhysicalDeviceProperties2 = true;
		}
		if(!strcmp((char*)e.extensionName, "VK_EXT_debug_utils"))
		{
			LogDebug("VK_EXT_debug_utils: supported\n");
			g_hasDebugUtils = true;
		}
		if(!strcmp((char*)e.extensionName, "VK_KHR_xcb_surface"))
		{
			LogDebug("VK_KHR_xcb_surface: supported\n");
			hasXcbSurface = true;
		}
		if(!strcmp((char*)e.extensionName, "VK_KHR_xlib_surface"))
		{
			LogDebug("VK_KHR_xlib_surface: supported\n");
			hasXlibSurface = true;
		}
	}

	//Vulkan 1.1 is the highest version supported on all targeted platforms (limited mostly by MoltenVK)
	//But if Vulkan 1.2 is available, request it.
	//TODO: If we want to support llvmpipe, we need to stick to 1.0
	auto apiVersion = VK_API_VERSION_1_1;
	auto availableVersion = g_vkContext.enumerateInstanceVersion();
	uint32_t loader_major = VK_VERSION_MAJOR(availableVersion);
	uint32_t loader_minor = VK_VERSION_MINOR(availableVersion);
	vulkan11Available = false;
	vulkan12Available = false;
	LogDebug("Loader/API support available for Vulkan %d.%d\n", loader_major, loader_minor);
	if( (loader_major >= 1) || ( (loader_major == 1) && (loader_minor >= 2) ) )
	{
		apiVersion = VK_API_VERSION_1_2;
		vulkan12Available = true;
		vulkan11Available = true;
		LogDebug("Vulkan 1.2 support available, requesting it\n");
	}
	else
		LogDebug("Vulkan 1.2 support not available\n");

	if(skipGLFW)
		LogDebug("Skipping GLFW init, windowing system support will not be available\n");
	else
	{
		//Log glfw version
		LogDebug("Initializing glfw %s\n", glfwGetVersionString());

		//Initialize glfw
		glfwInitHint(GLFW_JOYSTICK_HAT_BUTTONS, GLFW_FALSE);
		glfwInitHint(GLFW_COCOA_CHDIR_RESOURCES, GLFW_FALSE);
		if(!glfwInit())
		{
			LogError("glfw init failed\n");
			return false;
		}
		if(!glfwVulkanSupported())
		{
			LogError("glfw vulkan support not available\n");
			return false;
		}
	}

	//Request VK_KHR_get_physical_device_properties2 if available, plus all extensions needed by glfw
	vk::ApplicationInfo appInfo("libscopehal", 1, "Vulkan.hpp", 1, apiVersion);
	vector<const char*> extensionsToUse;
	if(hasPhysicalDeviceProperties2)
		extensionsToUse.push_back("VK_KHR_get_physical_device_properties2");
	if(hasXlibSurface)
		extensionsToUse.push_back("VK_KHR_xlib_surface");
	if(hasXcbSurface)
		extensionsToUse.push_back("VK_KHR_xcb_surface");
	extensionsToUse.push_back("VK_KHR_surface");

	//Request debug utilities if available
	if(g_hasDebugUtils)
		extensionsToUse.push_back("VK_EXT_debug_utils");

	//Required for MoltenVK
	//https://www.khronos.org/blog/from-portability-to-conformance-a-new-chapter-for-layered-vulkan-on-apple
	#if defined(__APPLE__)
		extensionsToUse.push_back("VK_KHR_portability_enumeration");
	#endif

	//See what extensions are required
	if(!skipGLFW)
	{
		uint32_t glfwRequiredCount = 0;
		auto glfwExtensions = glfwGetRequiredInstanceExtensions(&glfwRequiredCount);
		if(glfwExtensions == nullptr)
		{
			const char* err = nullptr;
			auto code = glfwGetError(&err);
			LogError("glfwGetRequiredInstanceExtensions failed, code %d (%s)\n", code, err);
			return false;
		}
		LogDebug("GLFW required extensions:\n");
		for(size_t i=0; i<glfwRequiredCount; i++)
		{
			LogIndenter li2;
			LogDebug("%s\n", glfwExtensions[i]);
			extensionsToUse.push_back(glfwExtensions[i]);
		}
	}

	//Create the instance
	vk::InstanceCreateFlags flags = {};
	#ifdef __APPLE__
	flags = vk::InstanceCreateFlagBits::eEnumeratePortabilityKHR;
	#endif
	vk::InstanceCreateInfo instanceInfo(flags, &appInfo, {}, extensionsToUse);
	g_vkInstance = make_unique<vk::raii::Instance>(g_vkContext, instanceInfo);

	//ALl good if we get here
	return true;
}

/**
	@brief Log info about a Vulkan physical device

	Does not actually set any "feature present" flags since we don't yet know if we're going to *use* this device

	@ingroup vksupport
 */
void VulkanPrintPhysicalDeviceInfo(
	size_t i,
	vk::raii::PhysicalDevice& device,
	bool hasPhysicalDeviceProperties2)
{
	auto features = device.getFeatures();
	auto properties = device.getProperties();
	auto memProperties = device.getMemoryProperties();
	auto limits = properties.limits;

	LogDebug("Device %zu: %s\n", i, &properties.deviceName[0]);
	LogIndenter li3;

	LogDebug("API version:            0x%08x (%d.%d.%d.%d)\n",
		properties.apiVersion,
		(properties.apiVersion >> 29),
		(properties.apiVersion >> 22) & 0x7f,
		(properties.apiVersion >> 12) & 0x3ff,
		(properties.apiVersion >> 0) & 0xfff
		);

	//Driver version is NOT guaranteed to be encoded the same way as the API version.
	if(properties.vendorID == 0x10de)	//NVIDIA
	{
		LogDebug("Driver version:         0x%08x (%d.%d.%d.%d)\n",
			properties.driverVersion,
			(properties.driverVersion >> 22),
			(properties.driverVersion >> 14) & 0xff,
			(properties.driverVersion >> 6) & 0xff,
			(properties.driverVersion >> 0) & 0x3f
			);
	}

	//By default, assume it's the same as API
	else
	{
		LogDebug("Driver version:         0x%08x (%d.%d.%d.%d)\n",
			properties.driverVersion,
			(properties.driverVersion >> 29),
			(properties.driverVersion >> 22) & 0x7f,
			(properties.driverVersion >> 12) & 0x3ff,
			(properties.driverVersion >> 0) & 0xfff
			);
	}

	LogDebug("Vendor ID:              %04x\n", properties.vendorID);
	LogDebug("Device ID:              %04x\n", properties.deviceID);
	switch(properties.deviceType)
	{
		case vk::PhysicalDeviceType::eIntegratedGpu:
			LogDebug("Device type:            Integrated GPU\n");
			break;

		case vk::PhysicalDeviceType::eDiscreteGpu:
			LogDebug("Device type:            Discrete GPU\n");
			break;

		case vk::PhysicalDeviceType::eVirtualGpu:
			LogDebug("Device type:            Virtual GPU\n");
			break;

		case vk::PhysicalDeviceType::eCpu:
			LogDebug("Device type:            CPU\n");
			break;

		default:
		case vk::PhysicalDeviceType::eOther:
			LogDebug("Device type:            Other\n");
			break;
	}

	if(features.shaderInt64)
		LogDebug("int64:                  yes\n");
	else
		LogDebug("int64:                  no\n");

	if(hasPhysicalDeviceProperties2)
	{
		//Get more details
		auto features2 = device.getFeatures2<
			vk::PhysicalDeviceFeatures2,
			vk::PhysicalDevice16BitStorageFeatures,
			vk::PhysicalDevice8BitStorageFeatures,
			vk::PhysicalDeviceVulkan12Features
			>();
		auto storageFeatures16 = std::get<1>(features2);
		auto storageFeatures8 = std::get<2>(features2);
		auto vulkan12Features = std::get<3>(features2);

		if(features.shaderInt16)
		{
			if(storageFeatures16.storageBuffer16BitAccess && storageFeatures16.uniformAndStorageBuffer16BitAccess)
				LogDebug("int16:                  yes (allowed in SSBOs)\n");
			else
				LogDebug("int16:                  yes (but not allowed in SSBOs)\n");
		}
		else
			LogDebug("int16:                  no\n");

		if(vulkan12Features.shaderInt8)
		{
			if(storageFeatures8.uniformAndStorageBuffer8BitAccess)
				LogDebug("int8:                   yes (allowed in SSBOs)\n");
			else
				LogDebug("int8:                   yes (but not allowed in SSBOs)\n");
		}
		else
			LogDebug("int8:                   no\n");

		if(vulkan12Features.shaderBufferInt64Atomics)
			LogDebug("atomic int64 in SSBO:   yes\n");
		else
			LogDebug("atomic int64 in SSBO:   no\n");

		if(vulkan12Features.shaderSharedInt64Atomics)
			LogDebug("atomic int64 in shared: yes\n");
		else
			LogDebug("atomic int64 in shared: no\n");
	}

	const size_t k = 1024LL;
	const size_t m = k*k;
	const size_t g = k*m;

	LogDebug("Max image dim 2D:       %u\n", limits.maxImageDimension2D);
	LogDebug("Max storage buf range:  %zu MB\n", limits.maxStorageBufferRange / m);
	LogDebug("Max mem objects:        %u\n", limits.maxMemoryAllocationCount);
	LogDebug("Max compute shared mem: %zu KB\n", limits.maxComputeSharedMemorySize / k);
	LogDebug("Max compute grp count:  %u x %u x %u\n",
		limits.maxComputeWorkGroupCount[0],
		limits.maxComputeWorkGroupCount[1],
		limits.maxComputeWorkGroupCount[2]);
	for(int j=0; j<3; j++)
		g_maxComputeGroupCount[j] = limits.maxComputeWorkGroupCount[j];
	LogDebug("Max compute invocs:     %u\n", limits.maxComputeWorkGroupInvocations);
	LogDebug("Max compute grp size:   %u x %u x %u\n",
		limits.maxComputeWorkGroupSize[0],
		limits.maxComputeWorkGroupSize[1],
		limits.maxComputeWorkGroupSize[2]);

	LogDebug("Memory types:\n");
	for(size_t j=0; j<memProperties.memoryTypeCount; j++)
	{
		auto mtype = memProperties.memoryTypes[j];

		LogIndenter li4;
		LogDebug("Type %zu\n", j);
		LogIndenter li5;

		LogDebug("Heap index: %u\n", mtype.heapIndex);
		if(mtype.propertyFlags & vk::MemoryPropertyFlagBits::eDeviceLocal)
			LogDebug("Device local\n");
		if(mtype.propertyFlags & vk::MemoryPropertyFlagBits::eHostVisible)
			LogDebug("Host visible\n");
		if(mtype.propertyFlags & vk::MemoryPropertyFlagBits::eHostCoherent)
			LogDebug("Host coherent\n");
		if(mtype.propertyFlags & vk::MemoryPropertyFlagBits::eHostCached)
			LogDebug("Host cached\n");
		if(mtype.propertyFlags & vk::MemoryPropertyFlagBits::eLazilyAllocated)
			LogDebug("Lazily allocated\n");
		if(mtype.propertyFlags & vk::MemoryPropertyFlagBits::eProtected)
			LogDebug("Protected\n");
		if(mtype.propertyFlags & vk::MemoryPropertyFlagBits::eDeviceCoherentAMD)
			LogDebug("Device coherent\n");
		if(mtype.propertyFlags & vk::MemoryPropertyFlagBits::eDeviceUncachedAMD)
			LogDebug("Device uncached\n");
		if(mtype.propertyFlags & vk::MemoryPropertyFlagBits::eRdmaCapableNV)
			LogDebug("RDMA capable\n");
	}

	LogDebug("Memory heaps:\n");
	for(size_t j=0; j<memProperties.memoryHeapCount; j++)
	{
		LogIndenter li4;
		LogDebug("Heap %zu\n", j);
		LogIndenter li5;
		auto heap = memProperties.memoryHeaps[j];

		if(heap.size > g)
			LogDebug("Size: %" PRIu64 " GB\n", heap.size / g);
		else if(heap.size > m)
			LogDebug("Size: %" PRIu64 " MB\n", heap.size / m);
		else if(heap.size > k)
			LogDebug("Size: %" PRIu64 " kB\n", heap.size / k);
		else
			LogDebug("Size: %" PRIu64 " B\n", heap.size);

		if(heap.flags & vk::MemoryHeapFlagBits::eDeviceLocal)
			LogDebug("Device local\n");
		if(heap.flags & vk::MemoryHeapFlagBits::eMultiInstance)
			LogDebug("Multi instance\n");
		if(heap.flags & vk::MemoryHeapFlagBits::eMultiInstanceKHR)
			LogDebug("Multi instance (KHR)\n");
	}
}

/**
	@brief Actually create the selected Vulkan device and set all of the global Vulkan feature flags appropriately

	@ingroup vksupport
 */
void VulkanCreateDevice(
	vk::raii::PhysicalDevice& device,
	bool vulkan11Available,
	bool vulkan12Available,
	bool hasPhysicalDeviceProperties2)
{
	g_vkComputePhysicalDevice = &device;

	LogIndenter li3;

	//Look at queue families
	auto families = device.getQueueFamilyProperties();
	LogDebug("Queue families (%zu total)\n", families.size());
	{
		LogIndenter li4;
		for(size_t j=0; j<families.size(); j++)
		{
			LogDebug("Queue type %zu\n", j);
			LogIndenter li5;

			auto f = families[j];
			LogDebug("Queue count:          %d\n", f.queueCount);
			LogDebug("Timestamp valid bits: %d\n", f.timestampValidBits);
			if(f.queueFlags & vk::QueueFlagBits::eGraphics)
				LogDebug("Graphics\n");
			if(f.queueFlags & vk::QueueFlagBits::eCompute)
				LogDebug("Compute\n");
			if(f.queueFlags & vk::QueueFlagBits::eTransfer)
				LogDebug("Transfer\n");
			if(f.queueFlags & vk::QueueFlagBits::eSparseBinding)
				LogDebug("Sparse binding\n");
			if(f.queueFlags & vk::QueueFlagBits::eProtected)
				LogDebug("Protected\n");
			#ifdef VK_ENABLE_BETA_EXTENSIONS
				if(f.queueFlags & vk::QueueFlagBits::eVideoDecodeKHR)
					LogDebug("Video decode\n");
				if(f.queueFlags & vk::QueueFlagBits::eVideoEncodeKHR)
					LogDebug("Video encode\n");
			#endif
		}
	}

	//Save settings
	auto properties = device.getProperties();
	g_vkComputeDeviceDriverVer = properties.driverVersion;
	memcpy(g_vkComputeDeviceUuid, properties.pipelineCacheUUID, 16);

	//Detect driver (used by some workarounds for bugs etc)
	if(vulkan11Available)
	{
		auto features2 = device.getProperties2<
			vk::PhysicalDeviceProperties2,
			vk::PhysicalDeviceDriverProperties
			>();
		auto driverProperties = std::get<1>(features2);

		//Identify driver
		g_vulkanDeviceIsIntelMesa = false;
		g_vulkanDeviceIsAnyMesa = false;
		g_vulkanDeviceIsMoltenVK = false;
		switch(driverProperties.driverID)
		{
			case vk::DriverId::eIntelOpenSourceMESA:
				g_vulkanDeviceIsIntelMesa = true;
				g_vulkanDeviceIsAnyMesa = true;
				LogDebug("Driver: vk::DriverId::eIntelOpenSourceMESA\n");
				break;

			case vk::DriverId::eMesaRadv:
				g_vulkanDeviceIsAnyMesa = true;
				LogDebug("Driver: vk::DriverId::eMesaRadv\n");
				break;

			case vk::DriverId::eMesaLlvmpipe:
				g_vulkanDeviceIsAnyMesa = true;
				LogDebug("Driver: vk::DriverId::eMesaLlvmpipe\n");
				break;

			case vk::DriverId::eMesaTurnip:
				g_vulkanDeviceIsAnyMesa = true;
				LogDebug("Driver: vk::DriverId::eMesaTurnip\n");
				break;

			case vk::DriverId::eMesaV3Dv:
				g_vulkanDeviceIsAnyMesa = true;
				LogDebug("Driver: vk::DriverId::eMesaV3Dv\n");
				break;

			case vk::DriverId::eMesaPanvk:
				g_vulkanDeviceIsAnyMesa = true;
				LogDebug("Driver: vk::DriverId::eMesaPanvk\n");
				break;

			case vk::DriverId::eMesaVenus:
				g_vulkanDeviceIsAnyMesa = true;
				LogDebug("Driver: vk::DriverId::eMesaVenus\n");
				break;

			case vk::DriverId::eMesaDozen:
				g_vulkanDeviceIsAnyMesa = true;
				LogDebug("Driver: vk::DriverId::eMesaDozen\n");
				break;

			case vk::DriverId::eMoltenvk:
				g_vulkanDeviceIsMoltenVK = true;
				LogDebug("Driver: vk::DriverId::eMoltenvk\n");

				if(!strcmp(&properties.deviceName[0], "Apple Paravirtual device"))
				{
					LogDebug("Apple paravirtual device detected\n");
					g_vulkanDeviceIsApplePV = true;
				}
				break;

			case vk::DriverId::eNvidiaProprietary:
				LogDebug("Driver: vk::DriverId::eNvidiaProprietary\n");
				break;

			//not available in older SDK versions
			#ifdef VK_DRIVER_ID_MESA_KOSMICKRISP
				case vk::DriverID::eMesaKosmicKrisp:
					LogDebug("Driver: vk::DriverId::eMesaKosmicKrisp\n");
					break;
			#endif

			default:
				LogDebug("Driver: %d\n", (int)driverProperties.driverID);
		}
	}

	//See if the device has good integer data type support. If so, enable it
	vk::PhysicalDeviceFeatures enabledFeatures;
	vk::PhysicalDevice16BitStorageFeatures features16bit;
	vk::PhysicalDevice8BitStorageFeatures features8bit;
	vk::PhysicalDeviceVulkan12Features featuresVulkan12;
	//vk::PhysicalDeviceShaderAtomicInt64Features featuresAtomicInt64;
	vk::PhysicalDeviceShaderAtomicFloatFeaturesEXT featuresAtomicFloat;
	#if defined(__APPLE__) && (VK_HEADER_VERSION < 370)
		vk::PhysicalDevicePortabilitySubsetFeaturesKHR portabilityFeatures;
	#endif
	void* pNext = nullptr;
	if(device.getFeatures().shaderFloat64)
	{
		enabledFeatures.shaderFloat64 = true;
		g_hasShaderFloat64 = true;
		LogDebug("Enabling 64-bit float support\n");
	}
	if(device.getFeatures().shaderInt64)
	{
		enabledFeatures.shaderInt64 = true;
		g_hasShaderInt64 = true;
		LogDebug("Enabling 64-bit integer support\n");
	}
	if(device.getFeatures().shaderInt16)
	{
		enabledFeatures.shaderInt16 = true;
		LogDebug("Enabling 16-bit integer support\n");
	}
	if(hasPhysicalDeviceProperties2)
	{
		//Get more details
		auto features2 = device.getFeatures2<
			vk::PhysicalDeviceFeatures2,
			vk::PhysicalDevice16BitStorageFeatures,
			vk::PhysicalDevice8BitStorageFeatures,
			vk::PhysicalDeviceVulkan12Features,
			vk::PhysicalDeviceShaderAtomicFloatFeaturesEXT
			>();
		auto storageFeatures16 = std::get<1>(features2);
		auto storageFeatures8 = std::get<2>(features2);
		auto vulkan12Features = std::get<3>(features2);
		auto atomicFloatFeatures = std::get<4>(features2);

		//Atomic float on shared memory is core, but SSBOs is an extension
		if(atomicFloatFeatures.shaderBufferFloat32Atomics && atomicFloatFeatures.shaderSharedFloat32Atomics)
		{
			if(atomicFloatFeatures.shaderBufferFloat32AtomicAdd && atomicFloatFeatures.shaderSharedFloat32AtomicAdd)
			{
				LogDebug("Enabling 32-bit atomic float support for SSBOs and shared memory\n");

				featuresAtomicFloat.shaderBufferFloat32Atomics = true;
				featuresAtomicFloat.shaderBufferFloat32AtomicAdd = true;
				featuresAtomicFloat.shaderSharedFloat32Atomics = true;
				featuresAtomicFloat.shaderSharedFloat32AtomicAdd = true;
				featuresAtomicFloat.pNext = pNext;
				pNext = &featuresAtomicFloat;
			}
			else
				LogDebug("Partial atomic float support found, but missing shaderBufferFloat32AtomicAdd and/or shaderSharedFloat32AtomicAdd so not useful to us\n");
		}

		//Enable 16 bit SSBOs
		if(storageFeatures16.storageBuffer16BitAccess && storageFeatures16.uniformAndStorageBuffer16BitAccess)
		{
			features16bit.storageBuffer16BitAccess = true;
			features16bit.uniformAndStorageBuffer16BitAccess = true;
			features16bit.pNext = pNext;
			pNext = &features16bit;
			LogDebug("Enabling 16-bit integer support for SSBOs\n");
			g_hasShaderInt16 = true;
		}

		//Vulkan 1.2 allows some stuff to be done simpler
		if(vulkan12Available)
		{
			//Enable 8 bit shader variables
			if(vulkan12Features.shaderInt8)
			{
				featuresVulkan12.shaderInt8 = true;
				LogDebug("Enabling 8-bit integer support\n");
			}

			if(vulkan12Features.shaderBufferInt64Atomics)
			{
				featuresVulkan12.shaderBufferInt64Atomics = true;
				LogDebug("Enabling 64-bit atomic int support for SSBOs\n");
			}

			if(vulkan12Features.shaderSharedInt64Atomics)
			{
				featuresVulkan12.shaderSharedInt64Atomics = true;
				LogDebug("Enabling 64-bit atomic int support for shared memory\n");
			}

			//Enable 8 bit SSBOs
			if(storageFeatures8.uniformAndStorageBuffer8BitAccess)
			{
				featuresVulkan12.uniformAndStorageBuffer8BitAccess = true;
				LogDebug("Enabling 8-bit integer support for SSBOs\n");
				g_hasShaderInt8 = true;
			}

			featuresVulkan12.pNext = pNext;
			pNext = &featuresVulkan12;
		}

		//Nope, need to use the old way
		else
		{
			//Enable 8 bit SSBOs
			if(storageFeatures8.storageBuffer8BitAccess)
			{
				features8bit.storageBuffer8BitAccess = true;
				features8bit.pNext = pNext;
				pNext = &features8bit;
				LogDebug("Enabling 8-bit integer support for SSBOs\n");
			}
		}
	}

	//Request all available queues, and make them all equal priority.
	vector<vk::DeviceQueueCreateInfo> qinfo;
	vector<float> queuePriority;
	for(size_t i=0; i<families.size(); i++)
	{
		auto f = families[i];
		for(size_t j=queuePriority.size(); j<f.queueCount; j++)
			queuePriority.push_back(0.5);
		qinfo.push_back(vk::DeviceQueueCreateInfo(
			{}, i, f.queueCount, &queuePriority[0]));
	}

	//See if the device has KHR_portability_subset (typically the case for MoltenVK)
	//or KHR_shader_non_semantic_info (required for debug printf)
	bool hasPortabilitySubset = false;
	bool hasNonSemanticInfo = false;
	auto devexts = device.enumerateDeviceExtensionProperties();
	for(auto ext : devexts)
	{
		//If we are on MoltenVK, we need to request event support
		#if defined(__APPLE__) && (VK_HEADER_VERSION < 370)
			if(!strcmp(&ext.extensionName[0], "VK_KHR_portability_subset"))
			{
				hasPortabilitySubset = true;
				LogDebug("Device has VK_KHR_portability_subset, requesting it\n");

				//Ask for the features we plan to use
				portabilityFeatures.events = true;
				portabilityFeatures.pNext = pNext;
				pNext = &portabilityFeatures;
				LogDebug("Requesting events support in portability subset\n");
			}
		#endif
		if(!strcmp(&ext.extensionName[0], "VK_KHR_shader_non_semantic_info"))
		{
			hasNonSemanticInfo = true;
			LogDebug("Device has VK_KHR_shader_non_semantic_info, requesting it\n");
		}
		if(!strcmp(&ext.extensionName[0], "VK_KHR_push_descriptor"))
		{
			g_hasPushDescriptor = true;
			LogDebug("Device has VK_KHR_push_descriptor, requesting it\n");
		}
		if(!strcmp(&ext.extensionName[0], "VK_EXT_shader_atomic_float"))
		{
			g_hasShaderAtomicFloat = true;
			LogDebug("Device has VK_EXT_shader_atomic_float, requesting it\n");
		}
		if(!strcmp(&ext.extensionName[0], "VK_KHR_shader_atomic_int64"))
		{
			g_hasShaderAtomicInt64 = true;
			LogDebug("Device has VK_KHR_shader_atomic_int64, requesting it\n");
		}

		if(!strcmp(&ext.extensionName[0], "VK_EXT_memory_budget"))
		{
			if(!hasPhysicalDeviceProperties2)
				LogWarning("VK_EXT_memory_budget is supported, but not VK_KHR_get_physical_device_properties2 so it's useless\n");
			else
			{
				LogDebug("Device has VK_EXT_memory_budget, requesting it\n");
				g_hasMemoryBudget = true;
			}
		}
	}

	//Initialize the device
	vector<const char*> devextensions;
	devextensions.push_back("VK_KHR_swapchain");
	if(hasPortabilitySubset)
		devextensions.push_back("VK_KHR_portability_subset");
	if(hasNonSemanticInfo)
		devextensions.push_back("VK_KHR_shader_non_semantic_info");
	if(g_hasShaderAtomicFloat)
		devextensions.push_back("VK_EXT_shader_atomic_float");
	if(g_hasShaderAtomicInt64)
		devextensions.push_back("VK_KHR_shader_atomic_int64");
	if(g_hasMemoryBudget)
		devextensions.push_back("VK_EXT_memory_budget");
	if(g_hasPushDescriptor)
		devextensions.push_back("VK_KHR_push_descriptor");
	vk::DeviceCreateInfo devinfo(
		{},
		qinfo,
		{},
		devextensions,
		&enabledFeatures,
		pNext);
	g_vkComputeDevice = make_shared<vk::raii::Device>(device, devinfo);

	//Figure out what memory types to use for various purposes
	bool foundPinnedType = false;
	bool foundLocalType = false;
	g_vkPinnedMemoryType = 0;
	g_vkLocalMemoryType = 0;
	g_vkPinnedMemoryType = 0;
	g_vkLocalMemoryType = 0;
	auto memProperties = device.getMemoryProperties();
	auto devtype = device.getProperties().deviceType;
	for(size_t j=0; j<memProperties.memoryTypeCount; j++)
	{
		auto mtype = memProperties.memoryTypes[j];

		//Pinned memory is host visible, host coherent, host cached, and usually not device local
		//Use the first type we find
		if(
			(mtype.propertyFlags & vk::MemoryPropertyFlagBits::eHostVisible) &&
			(mtype.propertyFlags & vk::MemoryPropertyFlagBits::eHostCoherent) &&
			(mtype.propertyFlags & vk::MemoryPropertyFlagBits::eHostCached) )
		{
			//Device local? This is a disqualifier UNLESS we are an integrated card or CPU
			//(in which case we have shared memory)
			if(mtype.propertyFlags & vk::MemoryPropertyFlagBits::eDeviceLocal)
			{
				if( (devtype != vk::PhysicalDeviceType::eIntegratedGpu) &&
					(devtype != vk::PhysicalDeviceType::eCpu ) )
				{
					continue;
				}
			}

			if(!foundPinnedType)
			{
				foundPinnedType = true;
				g_vkPinnedMemoryType = j;
				g_vkPinnedMemoryHeap = mtype.heapIndex;
			}
		}

		//Local memory is device local
		//Use the first type we find
		if(mtype.propertyFlags & vk::MemoryPropertyFlagBits::eDeviceLocal)
		{
			//Exclude any types that are host visible unless we're an integrated card
			//(Host visible + device local memory is generally limited and
			if( (devtype != vk::PhysicalDeviceType::eIntegratedGpu) &&
				(mtype.propertyFlags & vk::MemoryPropertyFlagBits::eHostVisible) )
			{
				continue;
			}

			if(!foundLocalType)
			{
				foundLocalType = true;
				g_vkLocalMemoryType = j;
				g_vkLocalMemoryHeap = mtype.heapIndex;
			}
		}
	}

	// If pinned and local heap are the same, check if one type is a superset of the other.
	// If so, we are probably running on an integrated GPU with unified memory and should enable
	// optimizations for this
	if(g_vkLocalMemoryHeap == g_vkPinnedMemoryHeap)
	{
		auto mTypeLocal = memProperties.memoryTypes[g_vkLocalMemoryType];
		auto mTypePinned = memProperties.memoryTypes[g_vkPinnedMemoryType];

		if((mTypeLocal.propertyFlags | mTypePinned.propertyFlags) == mTypeLocal.propertyFlags)
		{
			g_vkPinnedMemoryType = g_vkLocalMemoryType;
			g_vulkanDeviceHasUnifiedMemory = true;
		}
		else if((mTypeLocal.propertyFlags | mTypePinned.propertyFlags) == mTypePinned.propertyFlags)
		{
			g_vkLocalMemoryType = g_vkPinnedMemoryType;
			g_vulkanDeviceHasUnifiedMemory = true;
		}
	}

	LogDebug("Using heap %u, type %u for pinned host memory\n", g_vkPinnedMemoryHeap, g_vkPinnedMemoryType);
	LogDebug("Using heap %u, type %u for card-local memory\n", g_vkLocalMemoryHeap, g_vkLocalMemoryType);
	if(g_vulkanDeviceHasUnifiedMemory) { LogDebug("Unified memory GPU optimizations are enabled\n"); }

	//Make the queue manager
	g_vkQueueManager = make_unique<QueueManager>(g_vkComputePhysicalDevice, g_vkComputeDevice);

	//Make a Queue for memory transfers that we can use implicitly during buffer management
	//Use the miscellaneous queue here for now because some barrier code tries to use it for that
	//but i don't think that is actually necessary...
	g_vkTransferQueue = g_vkQueueManager->GetQueueFromPool(QueueManager::QUEUE_POOL_TRANSFER, "g_vkTransferQueue");

	//Make a CommandPool for transfers
	vk::CommandPoolCreateInfo poolInfo(
		vk::CommandPoolCreateFlagBits::eTransient | vk::CommandPoolCreateFlagBits::eResetCommandBuffer,
		g_vkTransferQueue->GetQueue()->m_family );
	g_vkTransferCommandPool = make_unique<vk::raii::CommandPool>(*g_vkComputeDevice, poolInfo);

	//Make a CommandBuffer for memory transfers that we can use implicitly during buffer management
	vk::CommandBufferAllocateInfo bufinfo(**g_vkTransferCommandPool, vk::CommandBufferLevel::ePrimary, 1);
	g_vkTransferCommandBuffer = make_unique<vk::raii::CommandBuffer>(
		std::move(vk::raii::CommandBuffers(*g_vkComputeDevice, bufinfo).front()));
}

/**
	@brief Initialize a Vulkan context for compute
	@ingroup vksupport

	@param skipGLFW Do not initalize GLFW (workaround for what looks like gtk or video driver bug).
					This was a workaround used by glscopeclient and should probably be removed as it's not used now.
 */
bool VulkanInit(bool skipGLFW)
{
	//Note if asan is active
	#ifdef __SANITIZE_ADDRESS__
	LogNotice("Compiled with AddressSanitizer\n");
	#endif

	LogDebug("Initializing Vulkan\n");
	LogIndenter li;

	try
	{
		//Get instance info
		bool vulkan11Available;
		bool vulkan12Available;
		bool hasPhysicalDeviceProperties2;
		if(!VulkanInitInstance(skipGLFW, vulkan11Available, vulkan12Available, hasPhysicalDeviceProperties2))
			return false;

		//Look at our physical devices and print info out for each one
		LogDebug("Physical devices:\n");
		{
			LogIndenter li2;

			size_t bestDevice = 0;

			//Log info
			static vk::raii::PhysicalDevices devices(*g_vkInstance);
			for(size_t i=0; i<devices.size(); i++)
			{
				auto& device = devices[i];

				//See if this device is better than the last one
				//TODO: preference to override this
				if(IsDevicePreferred(devices[bestDevice].getProperties(), devices[i].getProperties()))
					bestDevice = i;

				//Print info even if we're not going to use it)
				VulkanPrintPhysicalDeviceInfo(i, device, hasPhysicalDeviceProperties2);
			}

			LogDebug("Selected device %zu\n", bestDevice);

			//Check if user wanted to override it
			auto deviceOverride = getenv("SCOPEHAL_VULKAN_DEVICE_OVERRIDE");
			if(deviceOverride)
			{
				auto ndev = atol(deviceOverride);
				if( (ndev >= 0) && (ndev < (long)devices.size()) )
				{
					LogNotice("Automatic device selection overridden by SCOPEHAL_VULKAN_DEVICE_OVERRIDE, using device %ld instead\n", ndev);
					bestDevice = ndev;
				}
				else
					LogWarning("SCOPEHAL_VULKAN_DEVICE_OVERRIDE is set but has a nonsensical value, ignoring\n");
			}

			//Actually create the device
			VulkanCreateDevice(
				devices[bestDevice],
				vulkan11Available,
				vulkan12Available,
				hasPhysicalDeviceProperties2);

			//Destroy other physical devices that we're not using
			for(size_t i=0; i<devices.size(); i++)
			{
				if(i == bestDevice)
					continue;
				devices[i].clear();
			}
		}
	}
	catch ( vk::SystemError & err )
	{
		LogError("vk::SystemError: %s\n", err.what());
		return false;
	}
	catch ( std::exception & err )
	{
		LogError("std::exception: %s\n", err.what());
		return false;
	}
	catch(...)
	{
		LogError("unknown exception\n");
		return false;
	}

	LogDebug("\n");

	//Initialize the glsl compiler since vkFFT does JIT generation of kernels
	if(1 != glslang_initialize_process())
		LogError("Failed to initialize glslang compiler\n");

	//Initialize our pipeline cache manager and load existing cache data
	g_pipelineCacheMgr = make_unique<PipelineCacheManager>();

	//Print out vkFFT version for debugging
	int vkfftver = VkFFTGetVersion();
	int vkfft_major = vkfftver / 10000;
	int vkfft_minor = (vkfftver / 100) % 100;
	int vkfft_patch = vkfftver % 100;
	LogDebug("vkFFT version: %d.%d.%d\n", vkfft_major, vkfft_minor, vkfft_patch);

	if(g_hasDebugUtils)
	{
		g_vkComputeDevice->setDebugUtilsObjectNameEXT(
			vk::DebugUtilsObjectNameInfoEXT(
				vk::ObjectType::eDevice,
				reinterpret_cast<uint64_t>(static_cast<VkDevice>(**g_vkComputeDevice)),
				"g_vkComputeDevice"));

		g_vkComputeDevice->setDebugUtilsObjectNameEXT(
			vk::DebugUtilsObjectNameInfoEXT(
				vk::ObjectType::eCommandBuffer,
				reinterpret_cast<uint64_t>(static_cast<VkCommandBuffer>(**g_vkTransferCommandBuffer)),
				"g_vkTransferCommandBuffer"));

		//For some reason this doesn't work?
		/*g_vkComputeDevice->setDebugUtilsObjectNameEXT(
			vk::DebugUtilsObjectNameInfoEXT(
				vk::ObjectType::ePhysicalDevice,
				reinterpret_cast<uint64_t>(static_cast<VkPhysicalDevice>(**g_vkComputePhysicalDevice)),
				"g_vkComputePhysicalDevice"));*/
	}

	return true;
}

/**
	@brief Checks if a given Vulkan device is "better" than another
	@ingroup vksupport

	@param a	One of two devices being considered
	@param b	The second device being considered
	@return		True if we should use device B over A
 */
bool IsDevicePreferred(const vk::PhysicalDeviceProperties& a, const vk::PhysicalDeviceProperties& b)
{
	//Prefer KosmicKrisp over MoltenVK
	//this is hacky but moltenvk always reports an 0.x driver version while kosmickrisp does not
	//TODO: ideally we should check driverID in VkPhysicalDeviceVulkan12Properties
	//but we need a way to pass that into this function as an optional or similar
	#if defined(__APPLE__)

		auto driverMajorA = a.driverVersion >> 22;
		auto driverMajorB = b.driverVersion >> 22;

		if( (driverMajorA == 0) && (driverMajorB != 0) )
			return true;
		if( (driverMajorB == 0) && (driverMajorA != 0) )
			return false;

	#endif

	//If B is a discrete GPU, always prefer it
	//TODO: prefer one of multiple
	if(b.deviceType == vk::PhysicalDeviceType::eDiscreteGpu)
		return true;

	//Integrated GPUs beat anything but a discrete GPU
	if( (b.deviceType == vk::PhysicalDeviceType::eIntegratedGpu) &&
		(a.deviceType != vk::PhysicalDeviceType::eDiscreteGpu) )
	{
		return true;
	}

	//Anything is better than a CPU
	if(a.deviceType == vk::PhysicalDeviceType::eCpu)
		return false;

	//By default, assume A is good enough
	return false;
}

/**
	@brief Free all global Vulkan resources in the correct order
	@ingroup vksupport
 */
void VulkanCleanup()
{
	glfwTerminate();

	g_pipelineCacheMgr = nullptr;

	glslang_finalize_process();

	g_vkTransferQueue = nullptr;
	g_vkTransferCommandBuffer = nullptr;
	g_vkTransferCommandPool = nullptr;

	g_vkQueueManager = nullptr;

	g_vkComputeDevice = nullptr;
	g_vkInstance = nullptr;
}
