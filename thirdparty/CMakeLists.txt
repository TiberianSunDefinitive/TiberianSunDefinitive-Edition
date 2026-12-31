#
# ---------------------------------------------------------
# bgfx (rendering backend)
# ---------------------------------------------------------
#
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/bgfx.cmake/CMakeLists.txt")
    message(FATAL_ERROR
        "thirdparty/bgfx.cmake is empty. Fetch the submodules with:\n"
        "  git submodule update --init --recursive")
endif()

# bgfx builds shader and texture tools by default; the engine ships neither.
set(BGFX_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(BGFX_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BGFX_INSTALL OFF CACHE BOOL "" FORCE)
set(BGFX_CONFIG_RENDERER_WEBGPU OFF CACHE BOOL "" FORCE)

# The engine links the static CRT, so its dependencies must agree.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_subdirectory(bgfx.cmake)

# These libraries support the disabled texture tools and are not linked into OpenTS.
set_target_properties(bimg_decode bimg_encode PROPERTIES EXCLUDE_FROM_ALL TRUE)

# bgfx's Direct3D renderers need a few places changed. The submodule stays untouched: a patched copy of each
# source is written here and built in its place.
#   - Direct3D 12 builds every back-buffer pipeline for R8G8B8A8 and leaves the format out of the pipeline
#     hash, so an HDR10 (R10G10B10A2) back buffer would be drawn with mismatched pipelines (rtv, hash, reset).
#   - Its pipelines for a texture take the window's sample count, not the texture's. Their hash holds neither
#     that nor the formats, so a target made in the place of another would get the other's pipelines
#     (target, samples). It held the target's number instead, so every new target of the same kind had all its
#     pipelines made again (hash).
#   - It asks the engine for a finished pipeline before it makes one, and tells it of every shader
#     (ahead_*; code/bgfxhooks.h).
#   - Each update of a texture or buffer made its own upload resource and put two barriers round one copy. The
#     data goes through a few pages that stay mapped, and a texture stays open for copies until the frame's
#     drawing begins, unless two updates touch the same place (upload_*).
#   - A texture that is drawn to (and its single-sample MSAA resolve) is placed inside a small pool of large
#     D3D12 heaps on Heap Tier 2 (CreatePlacedResource + aliasing barrier + DiscardResource), so different
#     zoom stops share the same memory without stalling on CreateCommittedResource (target_*; code/targetheap.h).
#     Heap Tier 1 and failed heap allocations keep the previous committed-resource pool as fallback.
#   - Both take the finest quality level that the window's format has for the samples of every texture, and
#     other formats need not have it. All of them have level 0 (quality).
set(_bgfx_src "${CMAKE_CURRENT_SOURCE_DIR}/bgfx.cmake/bgfx/src")
set(_bgfx_patched "${CMAKE_CURRENT_BINARY_DIR}/bgfx-patched")
foreach(_renderer d3d11 d3d12)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_bgfx_src}/renderer_${_renderer}.cpp")
    file(READ "${_bgfx_src}/renderer_${_renderer}.cpp" _${_renderer})
endforeach()
function(opents_patch_bgfx _renderer _name _old _new)
    string(FIND "${_${_renderer}}" "${_old}" _at)
    if(_at EQUAL -1)
        message(FATAL_ERROR "bgfx renderer_${_renderer}.cpp changed; the patch (${_name}) no longer applies.")
    endif()
    string(REPLACE "${_old}" "${_new}" _patched "${_${_renderer}}")
    set(_${_renderer} "${_patched}" PARENT_SCOPE)
endfunction()
set(_hdr_format "(m_scd.format == DXGI_FORMAT_R10G10B10A2_UNORM || m_scd.format == DXGI_FORMAT_R16G16B16A16_FLOAT)")
opents_patch_bgfx(d3d12 rtv
    "\t\t\t\tdesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;\n\t\t\t\tdesc.DSVFormat     = DXGI_FORMAT_D24_UNORM_S8_UINT;"
    "\t\t\t\tdesc.RTVFormats[0] = ${_hdr_format} ? m_scd.format : DXGI_FORMAT_R8G8B8A8_UNORM;\n\t\t\t\tdesc.DSVFormat     = DXGI_FORMAT_D24_UNORM_S8_UINT;")
opents_patch_bgfx(d3d12 hash
    "\t\t\tmurmur.add(m_fbh.idx);\n"
    "\t\t\tmurmur.add(uint32_t(!isValid(m_fbh) ? 0 : NULL != m_frameBuffers[m_fbh.idx].m_swapChain ? 1 : 2) );\n\t\t\tif (!isValid(m_fbh) && ${_hdr_format}) { murmur.add(uint32_t(m_scd.format) ); }\n")
opents_patch_bgfx(d3d12 reset
    "\t\t\t\tm_scd.format = s_textureFormat[_resolution.formatColor].m_fmt;\n\n\t\t\t\tpreReset();"
    "\t\t\t\tm_scd.format = s_textureFormat[_resolution.formatColor].m_fmt;\n\t\t\t\tm_lastPso = NULL;\n\n\t\t\t\tpreReset();")
opents_patch_bgfx(d3d12 target "\t\t\tmurmur.add(_numInstanceData);\n" [=[
			murmur.add(_numInstanceData);
			DXGI_SAMPLE_DESC sampleDesc = m_scd.sampleDesc;
			if (isValid(m_fbh) && NULL == m_frameBuffers[m_fbh.idx].m_swapChain)
			{
				const FrameBufferD3D12& target = m_frameBuffers[m_fbh.idx];
				const uint32_t num = target.m_num + (isValid(target.m_depth) ? 1 : 0);
				for (uint32_t ii = 0; ii < num; ++ii)
				{
					const TextureD3D12& texture = m_textures[ii < target.m_num ? target.m_texture[ii].idx : target.m_depth.idx];
					const uint32_t msaa = uint32_t( (texture.m_flags & BGFX_TEXTURE_RT_MSAA_MASK) >> BGFX_TEXTURE_RT_MSAA_SHIFT);
					murmur.add(uint32_t(texture.m_textureFormat) );
					sampleDesc = s_msaa[bx::satSub<uint32_t>(msaa, 1u)];
				}
				murmur.add(uint32_t(sampleDesc.Count) );
			}
]=])
opents_patch_bgfx(d3d12 ahead_include "#\tinclude \"video_d3d12.h\"\n" "#\tinclude \"video_d3d12.h\"\n#\tinclude \"${PROJECT_SOURCE_DIR}/code/bgfxhooks.h\"\n#\tinclude \"${PROJECT_SOURCE_DIR}/code/targetheap.h\"\n#\tinclude <bx/mutex.h>\n#\tinclude <bx/thread.h>\n#\tinclude <bx/timer.h>\n")
opents_patch_bgfx(d3d12 ahead_shader "\t\t\tm_shaders[_handle.idx].create(_mem);\n" [=[
			ShaderD3D12& shader = m_shaders[_handle.idx];
			shader.create(_mem);
			if (NULL != g_bgfxHooks.Shader_Made && NULL != shader.m_code)
			{
				g_bgfxHooks.Shader_Made(m_device, m_rootSignature, m_computeRootSignature, shader.m_hash, shader.m_code->data, shader.m_code->size);
			}
]=])
opents_patch_bgfx(d3d12 ahead_compute "\t\t\tdesc.Flags              = D3D12_PIPELINE_STATE_FLAG_NONE;\n" [=[
			desc.Flags              = D3D12_PIPELINE_STATE_FLAG_NONE;

			pso = NULL != g_bgfxHooks.Take_Pipeline ? g_bgfxHooks.Take_Pipeline(hash, NULL, hash, 0) : NULL;
			if (NULL != pso)
			{
				m_pipelineStateCache.add(hash, pso);
				return pso;
			}
]=])
opents_patch_bgfx(d3d12 ahead_graphics "\t\t\tdesc.SampleDesc = m_scd.sampleDesc;\n" [=[
			desc.SampleDesc = m_scd.sampleDesc;

			pso = NULL != g_bgfxHooks.Take_Pipeline
				? g_bgfxHooks.Take_Pipeline(hash, &desc, program.m_vsh->m_hash, NULL != program.m_fsh ? program.m_fsh->m_hash : 0)
				: NULL
				;
			if (NULL != pso)
			{
				m_pipelineStateCache.add(hash, pso);
				m_lastPso = pso;
				return pso;
			}
]=])
opents_patch_bgfx(d3d12 upload_declare "\tinline bool isLost(HRESULT _hr)\n" [=[
	void targetInit(bool _tier2, bool _notZeroed);
	void targetRelease();
	void targetShutdown();
	void uploadForget();
	void uploadRelease();
	void uploadRestoreStates(ID3D12GraphicsCommandList* _commandList);

	inline bool isLost(HRESULT _hr)
]=])
opents_patch_bgfx(d3d12 upload_pages "\tvoid BufferD3D12::update(ID3D12GraphicsCommandList* _commandList, uint32_t _offset, uint32_t _size, void* _data, bool /*_discard*/)\n\t{\n" [=[
	struct UploadPageD3D12
	{
		ID3D12Resource* m_ptr;
		uint8_t* m_data;
		uint64_t m_fence;
	};

	static constexpr uint64_t kUploadPageSize = 16 << 20;
	static constexpr uint32_t kUploadPagesKept = 6;
	static UploadPageD3D12 s_uploadPage;
	static uint64_t s_uploadUsed = 0;
	static UploadPageD3D12 s_uploadDone[64];
	static uint32_t s_uploadNumDone = 0;

	// Room for an update in a mapped page, or NULL for one too big for it. A page is written again once the GPU has passed
	// the last command list that read it.
	static uint8_t* uploadAlloc(uint64_t _size, ID3D12Resource** _ptr, uint64_t* _offset)
	{
		if (_size > kUploadPageSize)
		{
			return NULL;
		}

		uint64_t offset = bx::alignUp(s_uploadUsed, uint64_t(D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT) );
		if (NULL == s_uploadPage.m_ptr
		||  offset + _size > kUploadPageSize)
		{
			CommandQueueD3D12& cmd = s_renderD3D12->m_cmd;
			if (NULL != s_uploadPage.m_ptr)
			{
				s_uploadPage.m_fence = cmd.m_currentFence;
				if (s_uploadNumDone < BX_COUNTOF(s_uploadDone) )
				{
					s_uploadDone[s_uploadNumDone++] = s_uploadPage;
				}
				else
				{
					cmd.release(s_uploadPage.m_ptr);
				}
				s_uploadPage.m_ptr = NULL;
			}

			const uint64_t completed = cmd.m_fence->GetCompletedValue();
			uint32_t numFree = 0;
			for (uint32_t ii = 0; ii < s_uploadNumDone; )
			{
				if (completed <= s_uploadDone[ii].m_fence)
				{
					++ii;
					continue;
				}

				if (NULL == s_uploadPage.m_ptr)
				{
					s_uploadPage = s_uploadDone[ii];
				}
				else if (++numFree > kUploadPagesKept)
				{
					DX_RELEASE(s_uploadDone[ii].m_ptr, 0);
				}
				else
				{
					++ii;
					continue;
				}
				s_uploadDone[ii] = s_uploadDone[--s_uploadNumDone];
			}

			if (NULL == s_uploadPage.m_ptr)
			{
				s_uploadPage.m_ptr = createCommittedResource(s_renderD3D12->m_device, HeapProperty::Upload, kUploadPageSize);
				D3D12_RANGE readRange = { 0, 0 };
				DX_CHECK(s_uploadPage.m_ptr->Map(0, &readRange, (void**)&s_uploadPage.m_data) );
			}
			offset = 0;
		}

		s_uploadUsed = offset + _size;
		*_ptr = s_uploadPage.m_ptr;
		*_offset = offset;
		return s_uploadPage.m_data + offset;
	}

	// Only with the GPU idle.
	void uploadRelease()
	{
		if (NULL != s_uploadPage.m_ptr)
		{
			DX_RELEASE(s_uploadPage.m_ptr, 0);
			s_uploadPage.m_ptr = NULL;
		}
		for (uint32_t ii = 0; ii < s_uploadNumDone; ++ii)
		{
			DX_RELEASE(s_uploadDone[ii].m_ptr, 0);
		}
		s_uploadNumDone = 0;
		s_uploadUsed = 0;
	}

	struct UploadRectD3D12
	{
		uint32_t m_subres;
		uint32_t m_x, m_y, m_z, m_right, m_bottom, m_back;
	};

	// A texture that takes this frame's updates and the state it goes back to.
	struct UploadTargetD3D12
	{
		TextureD3D12* m_texture;
		D3D12_RESOURCE_STATES m_state;
		uint32_t m_num;
		UploadRectD3D12 m_rect[256];
	};

	static UploadTargetD3D12 s_uploadTarget[16];
	static uint32_t s_uploadNumTargets = 0;

	void uploadRestoreStates(ID3D12GraphicsCommandList* _commandList)
	{
		for (uint32_t ii = 0; ii < s_uploadNumTargets; ++ii)
		{
			UploadTargetD3D12& target = s_uploadTarget[ii];
			// A texture destroyed or used otherwise since is no longer in the copy state.
			if (NULL != target.m_texture->m_ptr
			&&  D3D12_RESOURCE_STATE_COPY_DEST == target.m_texture->m_state)
			{
				target.m_texture->setState(_commandList, target.m_state);
			}
		}
		s_uploadNumTargets = 0;
	}

	// For a renderer that ends: the last frame of a lost device leaves its textures here.
	void uploadForget()
	{
		s_uploadNumTargets = 0;
	}

	static void uploadOpen(ID3D12GraphicsCommandList* _commandList, TextureD3D12& _texture, const UploadRectD3D12& _rect)
	{
		UploadTargetD3D12* target = NULL;
		for (uint32_t ii = 0; ii < s_uploadNumTargets && NULL == target; ++ii)
		{
			target = s_uploadTarget[ii].m_texture == &_texture ? &s_uploadTarget[ii] : NULL;
		}

		if (NULL == target)
		{
			if (s_uploadNumTargets == BX_COUNTOF(s_uploadTarget) )
			{
				uploadRestoreStates(_commandList);
			}
			target = &s_uploadTarget[s_uploadNumTargets++];
			target->m_texture = &_texture;
			target->m_num     = 0;
			target->m_state   = _texture.setState(_commandList, D3D12_RESOURCE_STATE_COPY_DEST);
		}
		else if (D3D12_RESOURCE_STATE_COPY_DEST != _texture.m_state)
		{
			target->m_num   = 0;
			target->m_state = _texture.setState(_commandList, D3D12_RESOURCE_STATE_COPY_DEST);
		}
		else
		{
			bool again = target->m_num == BX_COUNTOF(target->m_rect);
			for (uint32_t ii = 0; ii < target->m_num && !again; ++ii)
			{
				const UploadRectD3D12& rect = target->m_rect[ii];
				again = rect.m_subres == _rect.m_subres
					&& rect.m_x < _rect.m_right  && _rect.m_x < rect.m_right
					&& rect.m_y < _rect.m_bottom && _rect.m_y < rect.m_bottom
					&& rect.m_z < _rect.m_back   && _rect.m_z < rect.m_back
					;
			}
			if (again)
			{
				// Copies to the same place keep their order only across a barrier.
				_texture.setState(_commandList, target->m_state);
				_texture.setState(_commandList, D3D12_RESOURCE_STATE_COPY_DEST);
				target->m_num = 0;
			}
		}
		target->m_rect[target->m_num++] = _rect;
	}

	void BufferD3D12::update(ID3D12GraphicsCommandList* _commandList, uint32_t _offset, uint32_t _size, void* _data, bool /*_discard*/)
	{
		ID3D12Resource* page;
		uint64_t pageOffset;
		if (uint8_t* room = uploadAlloc(_size, &page, &pageOffset) )
		{
			bx::memCopy(room, _data, _size);

			D3D12_RESOURCE_STATES state = setState(_commandList, D3D12_RESOURCE_STATE_COPY_DEST);
			_commandList->CopyBufferRegion(m_ptr, _offset, page, pageOffset, _size);
			setState(_commandList, state);
			return;
		}

]=])
opents_patch_bgfx(d3d12 target_init "\t\t\tfor (D3D12_FEATURE_DATA_D3D12_OPTIONS7 options7; SUCCEEDED(m_device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS7, &options7, sizeof(options7) ) );)\n\t\t\t{\n\t\t\t\tBX_TRACE(\"D3D12 options 7:\");\n\t\t\t\tBX_TRACE(\"\\tMeshShaderTier %d\", options7.MeshShaderTier);\n\t\t\t\tBX_TRACE(\"\\tSamplerFeedbackTier %d\", options7.SamplerFeedbackTier);\n\t\t\t\tbreak;\n\t\t\t}\n" [=[
			{
				bool targetNotZeroed = false;
				for (D3D12_FEATURE_DATA_D3D12_OPTIONS7 options7; SUCCEEDED(m_device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS7, &options7, sizeof(options7) ) );)
				{
					targetNotZeroed = true;
					BX_TRACE("D3D12 options 7:");
					BX_TRACE("\tMeshShaderTier %d", options7.MeshShaderTier);
					BX_TRACE("\tSamplerFeedbackTier %d", options7.SamplerFeedbackTier);
					break;
				}
				targetInit(m_options.ResourceHeapTier >= D3D12_RESOURCE_HEAP_TIER_2, targetNotZeroed);
			}
]=])
opents_patch_bgfx(d3d12 target_pool "\tvoid* TextureD3D12::create(const Memory* _mem, uint64_t _flags, uint8_t _skip, uint64_t _external)\n\t{\n" [=[
	// Fallback pool for Heap Tier 1 adapters (which cannot mix RT/DS and non-RT/DS textures in one heap).
	struct KeptTargetD3D12
	{
		ID3D12Resource* m_ptr;
		D3D12_RESOURCE_DESC m_desc;
		D3D12_RESOURCE_STATES m_state;
		uint64_t m_size;
	};

	static KeptTargetD3D12 s_target[96];		// The one given back last is the last.
	static uint32_t s_numTargets = 0;

	// Placed-resource target heap pool (Heap Tier 2). Each texture slot tracks its primary resource
	// and optional single-sample MSAA resolve resource independently.
	struct TargetAllocSlotD3D12
	{
		int32_t  m_heap;	// >= 0: placed in s_targetPool heap id; -1: committed resource.
		uint64_t m_offset;
		uint64_t m_size;	// > 0: counted in MemStats::Card[MemStats::TARGETS].
		uint32_t m_width;
		uint32_t m_height;
		uint32_t m_format;
		uint16_t m_samples;
		bool     m_msaaResolve;
	};

	struct TargetPeakEntryD3D12
	{
		uint32_t m_width;
		uint32_t m_height;
		uint32_t m_format;
		uint16_t m_samples;
		bool     m_msaaResolve;
		int32_t  m_heap;
		uint64_t m_size;
	};

	struct RetiredHeapD3D12
	{
		ID3D12Heap* m_heap;
		uint64_t    m_size;
		uint64_t    m_fence;
	};

	struct AsyncReadySlotD3D12
	{
		ID3D12Heap* m_heap;
		uint64_t    m_size;
		uint32_t    m_age;
	};

	static bool s_targetUseHeaps = false;
	static bool s_targetNotZeroed = false;
	static TargetHeap::Pool s_targetPool;
	static stl::vector<ID3D12Heap*> s_targetHeaps;
	static stl::vector<uint32_t> s_heapEmptyFrames;
	static stl::vector<RetiredHeapD3D12> s_retiredHeaps;
	static TargetAllocSlotD3D12 s_texAlloc[BGFX_CONFIG_MAX_TEXTURES];
	static TargetAllocSlotD3D12 s_texMsaaAlloc[BGFX_CONFIG_MAX_TEXTURES];
	static uint64_t s_targetLiveCommitted = 0;
	static uint64_t s_targetPeakBytes = 0;
	static uint64_t s_peakCapBytes = 0;
	static uint64_t s_peakNormalCap = 0;
	static uint64_t s_peakLargeCap = 0;
	static uint64_t s_peakCommitted = 0;
	static uint32_t s_peakHeapCount = 0;
	static uint32_t s_peakFrameNum = 0;
	static stl::vector<TargetPeakEntryD3D12> s_peakEntries;
	static uint64_t s_maxCapBytes = 0;
	static uint64_t s_maxCapLive = 0;
	static uint32_t s_maxCapFrameNum = 0;
	static uint64_t s_syncReserveBytes = 0;
	static uint64_t s_zoomPeakNormalFloor = 0;
	static uint64_t s_zoomPeakLargeFloor = 0;
	static uint64_t s_recentAsyncNormalBytes = 0;
	static uint32_t s_recentAsyncNormalFrame = 0;
	static uint64_t s_recentAsyncLargeBytes = 0;
	static uint32_t s_recentAsyncLargeFrame = 0;
	static bool     s_overBudgetDropped = false;
	static uint32_t s_renderFrameNum = 0;
	static uint32_t s_preFreeCount = 0;
	static uint32_t s_syncHeapCreates = 0;
	static uint32_t s_idleHeapsDropped = 0;
	static uint32_t s_idleAsyncDropped = 0;
	static uint32_t s_placedCreateCount = 0;
	static int64_t  s_placedCreateTicksTotal = 0;
	static int64_t  s_placedCreateTicksMax = 0;
	static uint32_t s_placedBatchFrame = 0;
	static int64_t  s_placedBatchTicks = 0;
	static uint32_t s_placedBatchCount = 0;
	static int64_t  s_placedBatchTicksMax = 0;
	static uint32_t s_placedBatchCountAtMax = 0;
	static uint32_t s_asyncWaitCount = 0;
	static int64_t  s_asyncWaitTicksMax = 0;

	// Background heap builder: ID3D12Device::CreateHeap is free-threaded, so new chunks are made off the render thread ahead of need.
	// One ready slot per class (0 = normal, 1 = large) so a parked normal heap never blocks a 512 MB tile heap.
	static bx::Mutex   s_asyncHeapMutex;
	static bx::Thread  s_asyncHeapThread;
	static bool        s_asyncHeapStarted = false;
	static bool        s_asyncHeapRunning = false;
	static uint32_t    s_asyncBegunFrame = 0;
	static double      s_asyncMadeMs = -1.0;	// How long the last one took, until it is logged.
	static bool        s_asyncHeapFailed = false;
	static uint64_t    s_asyncFailedSize = 0;
	static uint32_t    s_asyncBackoffFrames = 0;
	static bool        s_asyncFailureLogged = false;
	static ID3D12Device* s_asyncDevice = NULL;
	static uint64_t    s_asyncWantSize = 0;
	static bool        s_asyncWantLarge = false;
	static AsyncReadySlotD3D12 s_asyncReady[2] = { { NULL, 0, 0 }, { NULL, 0, 0 } };

	static void targetRecordPlacedCreate(int64_t _ticks)
	{
		if (_ticks < 0)
		{
			_ticks = 0;
		}
		++s_placedCreateCount;
		s_placedCreateTicksTotal += _ticks;
		if (_ticks > s_placedCreateTicksMax)
		{
			s_placedCreateTicksMax = _ticks;
		}
		if (s_placedBatchFrame != s_renderFrameNum)
		{
			s_placedBatchFrame = s_renderFrameNum;
			s_placedBatchTicks = 0;
			s_placedBatchCount = 0;
		}
		s_placedBatchTicks += _ticks;
		++s_placedBatchCount;
		if (s_placedBatchTicks > s_placedBatchTicksMax)
		{
			s_placedBatchTicksMax = s_placedBatchTicks;
			s_placedBatchCountAtMax = s_placedBatchCount;
		}
	}

	static D3D12_RESOURCE_ALLOCATION_INFO getTargetAllocInfo(ID3D12Device* _device, const D3D12_RESOURCE_DESC* _desc)
	{
		D3D12_RESOURCE_ALLOCATION_INFO rai;
#if BX_COMPILER_MSVC || (BX_COMPILER_CLANG && defined(_MSC_VER) )
		rai = _device->GetResourceAllocationInfo(0, 1, _desc);
#else
		_device->GetResourceAllocationInfo(&rai, 0, 1, _desc);
#endif
		return rai;
	}

	static ID3D12Heap* createTargetHeapRaw(ID3D12Device* _device, uint64_t _size)
	{
		D3D12_HEAP_DESC hd = {};
		hd.SizeInBytes = _size;
		hd.Properties.Type = D3D12_HEAP_TYPE_DEFAULT;
		hd.Properties.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
		hd.Properties.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
		hd.Properties.CreationNodeMask = 1;
		hd.Properties.VisibleNodeMask = 1;
		hd.Alignment = D3D12_DEFAULT_MSAA_RESOURCE_PLACEMENT_ALIGNMENT;
		const bool tryNotZeroed = s_targetNotZeroed;
		hd.Flags = tryNotZeroed ? D3D12_HEAP_FLAG_CREATE_NOT_ZEROED : D3D12_HEAP_FLAG_NONE;
		ID3D12Heap* heap = NULL;
		HRESULT hr = _device->CreateHeap(&hd, IID_PPV_ARGS(&heap) );
		if (FAILED(hr) && tryNotZeroed && hr == E_INVALIDARG)
		{
			s_targetNotZeroed = false;
			hd.Flags = D3D12_HEAP_FLAG_NONE;
			hr = _device->CreateHeap(&hd, IID_PPV_ARGS(&heap) );
		}
		return SUCCEEDED(hr) ? heap : NULL;
	}

	static int32_t targetAsyncThreadFn(bx::Thread* /*_thread*/, void* /*_userData*/)
	{
		const int64_t begun = bx::getHPCounter();
		ID3D12Heap* heap = createTargetHeapRaw(s_asyncDevice, s_asyncWantSize);
		const double ms = double(bx::getHPCounter() - begun) * 1000.0 / double(bx::getHPFrequency() );
		bx::MutexScope lock(s_asyncHeapMutex);
		s_asyncMadeMs = ms;
		if (NULL != heap)
		{
			const uint32_t cls = TargetHeap::Class_Index(s_asyncWantLarge);
			if (NULL != s_asyncReady[cls].m_heap)
			{
				DX_RELEASE(s_asyncReady[cls].m_heap, 0);
			}
			s_asyncReady[cls].m_heap = heap;
			s_asyncReady[cls].m_size = s_asyncWantSize;
			s_asyncReady[cls].m_age  = 0;
		}
		else
		{
			s_asyncHeapFailed = true;
			s_asyncFailedSize = s_asyncWantSize;
		}
		s_asyncHeapRunning = false;
		return 0;
	}

	static void targetAsyncJoinIfDone()
	{
		bool done = false;
		bool failed = false;
		uint64_t failedSize = 0;
		bool anyReady = false;
		double madeMs = -1.0;
		{
			bx::MutexScope lock(s_asyncHeapMutex);
			done = !s_asyncHeapRunning;
			if (done && s_asyncHeapFailed)
			{
				failed = true;
				failedSize = s_asyncFailedSize;
				s_asyncHeapFailed = false;
				s_asyncFailedSize = 0;
			}
			anyReady = (NULL != s_asyncReady[0].m_heap || NULL != s_asyncReady[1].m_heap);
			if (done)
			{
				madeMs = s_asyncMadeMs;
				s_asyncMadeMs = -1.0;
			}
		}
		if (0.0 <= madeMs && NULL != g_bgfxHooks.Log_Line)
		{
			char line[160];
			bx::snprintf(line, sizeof(line), "[BGFX] target async CreateHeap asked at frame=%u, %.1f ms aside, seen at frame=%u", s_asyncBegunFrame, madeMs, s_renderFrameNum);
			g_bgfxHooks.Log_Line(line);
		}
		if (s_asyncHeapStarted && done)
		{
			s_asyncHeapThread.shutdown();
			s_asyncHeapStarted = false;
		}
		if (anyReady)
		{
			s_asyncFailureLogged = false;
		}
		if (failed)
		{
			g_bgfxHooks.Target_Reserve_Async.store(0, std::memory_order_relaxed);
			g_bgfxHooks.Target_Large_Reserve_Async.store(0, std::memory_order_relaxed);
			s_asyncBackoffFrames = TargetHeap::ASYNC_BACKOFF_FRAMES;
			if (!s_asyncFailureLogged && NULL != g_bgfxHooks.Log_Line)
			{
				s_asyncFailureLogged = true;
				char line[160];
				bx::snprintf(line, sizeof(line)
					, "[BGFX] target async CreateHeap failed (%lluMB); pausing background heaps for %u frames"
					, (unsigned long long)(failedSize >> 20)
					, TargetHeap::ASYNC_BACKOFF_FRAMES
					);
				g_bgfxHooks.Log_Line(line);
			}
		}
	}

	static void targetAsyncWaitAndDiscard()
	{
		if (s_asyncHeapStarted)
		{
			s_asyncHeapThread.shutdown();
			s_asyncHeapStarted = false;
		}
		bx::MutexScope lock(s_asyncHeapMutex);
		for (uint32_t cls = 0; cls < 2; ++cls)
		{
			if (NULL != s_asyncReady[cls].m_heap)
			{
				DX_RELEASE(s_asyncReady[cls].m_heap, 0);
				s_asyncReady[cls] = { NULL, 0, 0 };
			}
		}
		s_asyncHeapRunning = false;
		s_asyncHeapFailed = false;
		s_asyncFailedSize = 0;
	}

	static uint64_t targetAsyncReadyBytes()
	{
		bx::MutexScope lock(s_asyncHeapMutex);
		uint64_t total = 0;
		for (uint32_t cls = 0; cls < 2; ++cls)
		{
			if (NULL != s_asyncReady[cls].m_heap)
			{
				total += s_asyncReady[cls].m_size;
			}
		}
		return total;
	}

	static uint64_t targetRetiredBytes()
	{
		uint64_t total = 0;
		for (uint32_t ii = 0, num = uint32_t(s_retiredHeaps.size() ); ii < num; ++ii)
		{
			total += s_retiredHeaps[ii].m_size;
		}
		return total;
	}

	// Exact fence value strictly below which every command list has completed on the GPU AND had its m_release array freed.
	static uint64_t targetConsumedFence()
	{
		const CommandQueueD3D12& cmd = s_renderD3D12->m_cmd;
		const uint32_t used = cmd.m_control.getNumUsed();
		return cmd.m_currentFence >= used ? (cmd.m_currentFence - used) : 0;
	}

	static void targetSyncStats()
	{
		const uint64_t live = s_targetPool.Total_Used() + s_targetLiveCommitted;
		const uint64_t readyBytes = targetAsyncReadyBytes();
		const uint64_t cap = s_targetPool.Total_Capacity() + readyBytes;
		if (cap > s_maxCapBytes)
		{
			s_maxCapBytes = cap;
			s_maxCapLive = live;
			s_maxCapFrameNum = s_renderFrameNum;
		}
		if (live > s_targetPeakBytes)
		{
			s_targetPeakBytes = live;
			s_peakCapBytes = cap;
			s_peakNormalCap = s_targetPool.Normal_Capacity();
			s_peakLargeCap = s_targetPool.Large_Capacity();
			s_peakCommitted = s_targetLiveCommitted;
			s_peakHeapCount = s_targetPool.Active_Heap_Count();
			s_peakFrameNum = s_renderFrameNum;
			s_peakEntries.clear();
			for (uint32_t ii = 0; ii < BX_COUNTOF(s_texAlloc); ++ii)
			{
				if (0 < s_texAlloc[ii].m_size)
				{
					const TargetAllocSlotD3D12& a = s_texAlloc[ii];
					s_peakEntries.push_back({ a.m_width, a.m_height, a.m_format, a.m_samples, a.m_msaaResolve, a.m_heap, a.m_size });
				}
				if (0 < s_texMsaaAlloc[ii].m_size)
				{
					const TargetAllocSlotD3D12& a = s_texMsaaAlloc[ii];
					s_peakEntries.push_back({ a.m_width, a.m_height, a.m_format, a.m_samples, a.m_msaaResolve, a.m_heap, a.m_size });
				}
			}
			g_bgfxHooks.Target_Peak_Bytes.store(int64_t(s_targetPeakBytes), std::memory_order_relaxed);
		}
		MemStats::Card[MemStats::TARGETS].store(int64_t(live), std::memory_order_relaxed);
		if (s_targetUseHeaps)
		{
			const uint64_t freeBytes = s_targetPool.Total_Free() + readyBytes + targetRetiredBytes();
			g_bgfxHooks.Kept_Bytes.store(int64_t(freeBytes), std::memory_order_relaxed);
			g_bgfxHooks.Target_Normal_Partial_Free.store(int64_t(s_targetPool.Normal_Partial_Free() ), std::memory_order_relaxed);
			MemStats::Card[MemStats::TARGETS_KEPT].store(int64_t(freeBytes), std::memory_order_relaxed);
		}
		else
		{
			g_bgfxHooks.Target_Normal_Partial_Free.store(0, std::memory_order_relaxed);
			MemStats::Card[MemStats::TARGETS_KEPT].store(g_bgfxHooks.Kept_Bytes.load(std::memory_order_relaxed), std::memory_order_relaxed);
		}
	}

	static void targetDumpPeak()
	{
		if (NULL == g_bgfxHooks.Log_Line || 0 == s_targetPeakBytes)
		{
			return;
		}
		// Sort snapshot largest-first so the biggest contributors and any overlapping sets stand at the top.
		for (uint32_t ii = 1, num = uint32_t(s_peakEntries.size() ); ii < num; ++ii)
		{
			TargetPeakEntryD3D12 key = s_peakEntries[ii];
			uint32_t jj = ii;
			while (jj > 0 && s_peakEntries[jj - 1].m_size < key.m_size)
			{
				s_peakEntries[jj] = s_peakEntries[jj - 1];
				--jj;
			}
			s_peakEntries[jj] = key;
		}
		const uint64_t peakPlaced = s_targetPeakBytes > s_peakCommitted ? (s_targetPeakBytes - s_peakCommitted) : 0;
		const uint64_t brokenUp = s_maxCapBytes > peakPlaced ? (s_maxCapBytes - peakPlaced) : 0;
		char line[256];
		bx::snprintf(line, sizeof(line)
			, "[BGFX] targets high-water: live=%lluMB (placed=%lluMB committed=%lluMB) cap=%lluMB (normal=%lluMB large=%lluMB heaps=%u) max_cap=%lluMB (live=%lluMB frame=%u) slack=%lluMB peak_frame=%u pre_free=%u sync_heaps=%u idle_drop=%u+%u"
			, (unsigned long long)(s_targetPeakBytes >> 20)
			, (unsigned long long)(peakPlaced >> 20)
			, (unsigned long long)(s_peakCommitted >> 20)
			, (unsigned long long)(s_peakCapBytes >> 20)
			, (unsigned long long)(s_peakNormalCap >> 20)
			, (unsigned long long)(s_peakLargeCap >> 20)
			, s_peakHeapCount
			, (unsigned long long)(s_maxCapBytes >> 20)
			, (unsigned long long)(s_maxCapLive >> 20)
			, s_maxCapFrameNum
			, (unsigned long long)(brokenUp >> 20)
			, s_peakFrameNum
			, s_preFreeCount
			, s_syncHeapCreates
			, s_idleHeapsDropped
			, s_idleAsyncDropped
			);
		g_bgfxHooks.Log_Line(line);
		if (s_placedCreateCount > 0)
		{
			const double toMs = 1000.0 / double(bx::getHPFrequency() );
			bx::snprintf(line, sizeof(line)
				, "[BGFX] targets placed-create: count=%u avg=%.3fms max_one=%.3fms max_frame=%.3fms (%u targets) async_waits=%u (max=%.3fms)"
				, s_placedCreateCount
				, double(s_placedCreateTicksTotal) * toMs / double(s_placedCreateCount)
				, double(s_placedCreateTicksMax) * toMs
				, double(s_placedBatchTicksMax) * toMs
				, s_placedBatchCountAtMax
				, s_asyncWaitCount
				, double(s_asyncWaitTicksMax) * toMs
				);
			g_bgfxHooks.Log_Line(line);
		}
		for (uint32_t ii = 0, num = uint32_t(s_peakEntries.size() ); ii < num; ++ii)
		{
			const TargetPeakEntryD3D12& e = s_peakEntries[ii];
			bx::snprintf(line, sizeof(line)
				, "[BGFX]   peak[%02u] %ux%u fmt=%u %ux%s heap=%d %.1fMB"
				, ii
				, e.m_width
				, e.m_height
				, e.m_format
				, uint32_t(e.m_samples)
				, e.m_msaaResolve ? " resolve" : ""
				, e.m_heap
				, double(e.m_size) / (1024.0 * 1024.0)
				);
			g_bgfxHooks.Log_Line(line);
		}
	}

	static uint64_t targetReclaimableBytes()
	{
		if (s_targetUseHeaps)
		{
			return s_targetPool.Empty_Capacity() + targetAsyncReadyBytes() + targetRetiredBytes();
		}
		const int64_t kept = g_bgfxHooks.Kept_Bytes.load(std::memory_order_relaxed);
		return kept > 0 ? uint64_t(kept) : 0;
	}

	static void targetDrainRetired(bool _gpuIdle)
	{
		if (s_retiredHeaps.empty() )
		{
			return;
		}
		const uint64_t consumed = targetConsumedFence();
		uint32_t out = 0;
		for (uint32_t ii = 0, num = uint32_t(s_retiredHeaps.size() ); ii < num; ++ii)
		{
			RetiredHeapD3D12& r = s_retiredHeaps[ii];
			if (_gpuIdle || consumed > r.m_fence)
			{
				DX_RELEASE(r.m_heap, 0);
			}
			else
			{
				s_retiredHeaps[out++] = r;
			}
		}
		s_retiredHeaps.resize(out);
	}

	static int32_t targetAttachHeap(ID3D12Heap* _heap, uint64_t _size, bool _isLarge)
	{
		const int32_t id = s_targetPool.Add_Heap(_size, _isLarge);
		if (id < 0)
		{
			DX_RELEASE(_heap, 0);
			return -1;
		}
		if (size_t(id) >= s_targetHeaps.size() )
		{
			s_targetHeaps.resize(size_t(id) + 1, NULL);
			s_heapEmptyFrames.resize(size_t(id) + 1, 0);
		}
		s_targetHeaps[size_t(id)] = _heap;
		s_heapEmptyFrames[size_t(id)] = 0;
		return id;
	}

	static bool targetAsyncAdoptReady(bool _wantLarge)
	{
		const uint32_t cls = TargetHeap::Class_Index(_wantLarge);
		ID3D12Heap* ready = NULL;
		uint64_t readySize = 0;
		{
			bx::MutexScope lock(s_asyncHeapMutex);
			if (NULL != s_asyncReady[cls].m_heap)
			{
				ready = s_asyncReady[cls].m_heap;
				readySize = s_asyncReady[cls].m_size;
				s_asyncReady[cls] = { NULL, 0, 0 };
			}
		}
		targetAsyncJoinIfDone();
		if (NULL == ready)
		{
			return false;
		}
		return targetAttachHeap(ready, readySize, _wantLarge) >= 0;
	}

	static ID3D12Heap* targetAsyncTake(uint64_t _minSize, bool _wantLarge, uint64_t& _outSize, bool& _outWaited)
	{
		_outWaited = false;
		const uint32_t cls = TargetHeap::Class_Index(_wantLarge);
		bool wait = false;
		{
			bx::MutexScope lock(s_asyncHeapMutex);
			if (NULL != s_asyncReady[cls].m_heap && s_asyncReady[cls].m_size >= _minSize)
			{
				ID3D12Heap* heap = s_asyncReady[cls].m_heap;
				_outSize = s_asyncReady[cls].m_size;
				s_asyncReady[cls] = { NULL, 0, 0 };
				return heap;
			}
			wait = s_asyncHeapRunning
				&& s_asyncWantSize >= _minSize
				&& s_asyncWantLarge == _wantLarge;
		}
		if (wait && s_asyncHeapStarted)
		{
			_outWaited = true;
			s_asyncHeapThread.shutdown();
			s_asyncHeapStarted = false;
			bx::MutexScope lock(s_asyncHeapMutex);
			if (NULL != s_asyncReady[cls].m_heap && s_asyncReady[cls].m_size >= _minSize)
			{
				ID3D12Heap* heap = s_asyncReady[cls].m_heap;
				_outSize = s_asyncReady[cls].m_size;
				s_asyncReady[cls] = { NULL, 0, 0 };
				return heap;
			}
		}
		targetAsyncJoinIfDone();
		return NULL;
	}

	static void targetRetireHeap(int32_t _id, bool _gpuIdle)
	{
		if (!s_targetPool.Is_Empty_Active(_id) )
		{
			return;
		}
		const uint64_t consumed = targetConsumedFence();
		const uint64_t size  = s_targetPool.Heap_Capacity(_id);
		const uint64_t fence = s_targetPool.Heap_Last_Fence(_id);
		ID3D12Heap* heap = s_targetHeaps[size_t(_id)];
		s_targetHeaps[size_t(_id)] = NULL;
		s_heapEmptyFrames[size_t(_id)] = 0;
		s_targetPool.Remove_Heap(_id);
		if (NULL != heap)
		{
			if (_gpuIdle || consumed > fence)
			{
				DX_RELEASE(heap, 0);
			}
			else
			{
				s_retiredHeaps.push_back({ heap, size, fence });
			}
		}
	}

	static ID3D12Resource* targetRemove(uint32_t _at)
	{
		ID3D12Resource* ptr = s_target[_at].m_ptr;
		g_bgfxHooks.Kept_Bytes -= int64_t(s_target[_at].m_size);
		--s_numTargets;
		for (uint32_t ii = _at; ii < s_numTargets; ++ii)
		{
			s_target[ii] = s_target[ii + 1];
		}
		return ptr;
	}

	static uint64_t targetDropEmptyHeaps(bool _gpuIdle, uint64_t _maxDropBytes = UINT64_MAX)
	{
		if (0 == _maxDropBytes)
		{
			return 0;
		}
		uint64_t dropped = 0;
		// Drop unadopted ready heaps first; when trimming a bounded excess, prefer a single slot that covers it.
		{
			bx::MutexScope lock(s_asyncHeapMutex);
			uint32_t order[2] = { 0, 1 };
			if (UINT64_MAX != _maxDropBytes
			&&  NULL != s_asyncReady[0].m_heap && NULL != s_asyncReady[1].m_heap
			&&  s_asyncReady[0].m_size < _maxDropBytes && s_asyncReady[1].m_size >= _maxDropBytes)
			{
				order[0] = 1;
				order[1] = 0;
			}
			for (uint32_t oi = 0; oi < 2 && dropped < _maxDropBytes; ++oi)
			{
				const uint32_t cls = order[oi];
				if (NULL != s_asyncReady[cls].m_heap)
				{
					dropped += s_asyncReady[cls].m_size;
					DX_RELEASE(s_asyncReady[cls].m_heap, 0);
					s_asyncReady[cls] = { NULL, 0, 0 };
				}
			}
		}
		targetAsyncJoinIfDone();

		// Retire longest-empty active heaps until the requested byte target is reached.
		stl::vector<TargetHeap::EmptyHeapCandidate> candidates;
		while (dropped < _maxDropBytes)
		{
			candidates.clear();
			for (int32_t ii = 0, num = int32_t(s_targetPool.Slot_Count() ); ii < num; ++ii)
			{
				if (s_targetPool.Is_Empty_Active(ii) )
				{
					const uint32_t emptyFrames = size_t(ii) < s_heapEmptyFrames.size() ? s_heapEmptyFrames[size_t(ii)] : 0u;
					candidates.push_back({ ii, s_targetPool.Heap_Capacity(ii), emptyFrames, s_targetPool.Heap_Last_Fence(ii) });
				}
			}
			const int32_t victim = TargetHeap::Pick_Longest_Empty_Heap(candidates.empty() ? NULL : candidates.data(), candidates.size() );
			if (victim < 0)
			{
				break;
			}
			const uint64_t cap = s_targetPool.Heap_Capacity(victim);
			targetRetireHeap(victim, _gpuIdle);
			dropped += cap;
		}
		targetDrainRetired(_gpuIdle);
		targetSyncStats();
		return dropped;
	}

	// Releases heaps that stood empty for ~5 seconds outside a zoom, strictly when dropping them still
	// leaves at least the floor of live zoom demand (or any active reserve request) so zooms never stall.
	static void targetTickIdleHeaps()
	{
		const bool zoomActive = g_bgfxHooks.Zoom_Active.load(std::memory_order_relaxed);
		if (zoomActive)
		{
			const uint64_t normFloor = TargetHeap::Zoom_Peak_Floor(s_targetPool.Normal_Used(), TargetHeap::NORMAL_GROW_HEAP_BYTES);
			const uint64_t largeFloor = TargetHeap::Zoom_Peak_Floor(s_targetPool.Large_Used(), TargetHeap::LARGE_HEAP_BYTES);
			if (normFloor > s_zoomPeakNormalFloor) { s_zoomPeakNormalFloor = normFloor; }
			if (largeFloor > s_zoomPeakLargeFloor) { s_zoomPeakLargeFloor = largeFloor; }
			{
				bx::MutexScope lock(s_asyncHeapMutex);
				s_asyncReady[0].m_age = 0;
				s_asyncReady[1].m_age = 0;
			}
			for (uint32_t ii = 0, num = uint32_t(s_heapEmptyFrames.size() ); ii < num; ++ii)
			{
				s_heapEmptyFrames[ii] = 0;
			}
			return;
		}

		// Drop unadopted speculative async heaps independently after ~5 s outside a zoom.
		{
			bx::MutexScope lock(s_asyncHeapMutex);
			for (uint32_t cls = 0; cls < 2; ++cls)
			{
				if (NULL != s_asyncReady[cls].m_heap)
				{
					if (++s_asyncReady[cls].m_age >= TargetHeap::IDLE_DROP_FRAMES)
					{
						DX_RELEASE(s_asyncReady[cls].m_heap, 0);
						s_asyncReady[cls] = { NULL, 0, 0 };
						++s_idleAsyncDropped;
					}
				}
				else
				{
					s_asyncReady[cls].m_age = 0;
				}
			}
		}

		const uint64_t normalKeepFloor = TargetHeap::Effective_Keep_Floor(
			  s_syncReserveBytes
			, s_zoomPeakNormalFloor
			, s_recentAsyncNormalBytes
			, s_renderFrameNum
			, s_recentAsyncNormalFrame
			);
		const uint64_t largeKeepFloor = TargetHeap::Effective_Keep_Floor(
			  0ull
			, s_zoomPeakLargeFloor
			, s_recentAsyncLargeBytes
			, s_renderFrameNum
			, s_recentAsyncLargeFrame
			);

		for (int32_t ii = 0, num = int32_t(s_targetPool.Slot_Count() ); ii < num; ++ii)
		{
			if (!s_targetPool.Is_Empty_Active(ii) )
			{
				if (size_t(ii) < s_heapEmptyFrames.size() )
				{
					s_heapEmptyFrames[size_t(ii)] = 0;
				}
				continue;
			}
			if (size_t(ii) >= s_heapEmptyFrames.size() )
			{
				continue;
			}
			++s_heapEmptyFrames[size_t(ii)];
			const bool isLarge = s_targetPool.Is_Large_Heap(ii);
			const uint64_t cap = s_targetPool.Heap_Capacity(ii);
			const uint64_t classCap = isLarge ? s_targetPool.Large_Capacity() : s_targetPool.Normal_Capacity();
			const uint64_t floor = isLarge ? largeKeepFloor : normalKeepFloor;
			if (TargetHeap::Can_Idle_Drop_Heap(s_heapEmptyFrames[size_t(ii)], classCap, cap, floor) )
			{
				targetRetireHeap(ii, false);
				++s_idleHeapsDropped;
			}
		}
	}

	void targetInit(bool _tier2, bool _notZeroed)
	{
		s_targetUseHeaps = _tier2;
		s_targetNotZeroed = _notZeroed;
		s_targetPool.Reset();
		s_targetHeaps.clear();
		s_heapEmptyFrames.clear();
		s_retiredHeaps.clear();
		s_peakEntries.clear();
		s_numTargets = 0;
		s_targetLiveCommitted = 0;
		s_targetPeakBytes = 0;
		s_peakCapBytes = 0;
		s_peakNormalCap = 0;
		s_peakLargeCap = 0;
		s_peakCommitted = 0;
		s_peakHeapCount = 0;
		s_peakFrameNum = 0;
		s_maxCapBytes = 0;
		s_maxCapLive = 0;
		s_maxCapFrameNum = 0;
		s_syncReserveBytes = 0;
		s_zoomPeakNormalFloor = 0;
		s_zoomPeakLargeFloor = 0;
		s_recentAsyncNormalBytes = 0;
		s_recentAsyncNormalFrame = 0;
		s_recentAsyncLargeBytes = 0;
		s_recentAsyncLargeFrame = 0;
		s_overBudgetDropped = false;
		s_renderFrameNum = 0;
		s_preFreeCount = 0;
		s_syncHeapCreates = 0;
		s_idleHeapsDropped = 0;
		s_idleAsyncDropped = 0;
		s_placedCreateCount = 0;
		s_placedCreateTicksTotal = 0;
		s_placedCreateTicksMax = 0;
		s_placedBatchFrame = 0;
		s_placedBatchTicks = 0;
		s_placedBatchCount = 0;
		s_placedBatchTicksMax = 0;
		s_placedBatchCountAtMax = 0;
		s_asyncWaitCount = 0;
		s_asyncWaitTicksMax = 0;
		s_asyncHeapFailed = false;
		s_asyncFailedSize = 0;
		s_asyncBackoffFrames = 0;
		s_asyncFailureLogged = false;
		s_asyncWantLarge = false;
		s_asyncReady[0] = { NULL, 0, 0 };
		s_asyncReady[1] = { NULL, 0, 0 };
		for (uint32_t ii = 0; ii < BX_COUNTOF(s_texAlloc); ++ii)
		{
			s_texAlloc[ii] = { -1, 0, 0, 0, 0, 0, 1, false };
			s_texMsaaAlloc[ii] = { -1, 0, 0, 0, 0, 0, 1, true };
		}
		g_bgfxHooks.Target_Heaps.store(s_targetUseHeaps, std::memory_order_relaxed);
		g_bgfxHooks.Kept_Bytes.store(0, std::memory_order_relaxed);
		g_bgfxHooks.Target_Normal_Partial_Free.store(0, std::memory_order_relaxed);
		g_bgfxHooks.Target_Peak_Bytes.store(0, std::memory_order_relaxed);
		g_bgfxHooks.Pre_Free_Head.store(0, std::memory_order_relaxed);
		g_bgfxHooks.Pre_Free_Tail.store(0, std::memory_order_relaxed);
		MemStats::Card[MemStats::TARGETS].store(0, std::memory_order_relaxed);
		MemStats::Card[MemStats::TARGETS_KEPT].store(0, std::memory_order_relaxed);
	}

	// Called from preReset() after finishAll(): GPU is idle, live textures survive reset, empty heaps and Tier 1 pool are freed.
	void targetRelease()
	{
		targetAsyncWaitAndDiscard();
		if (s_targetUseHeaps)
		{
			targetDropEmptyHeaps(true);
		}
		else
		{
			while (0 < s_numTargets)
			{
				ID3D12Resource* ptr = targetRemove(0);
				DX_RELEASE(ptr, 0);
			}
			targetSyncStats();
		}
	}

	// Called from shutdown() after every texture has been destroyed with the GPU idle.
	void targetShutdown()
	{
		targetDumpPeak();
		targetAsyncWaitAndDiscard();
		targetDropEmptyHeaps(true);
		for (uint32_t ii = 0, num = uint32_t(s_targetHeaps.size() ); ii < num; ++ii)
		{
			if (NULL != s_targetHeaps[ii])
			{
				DX_RELEASE(s_targetHeaps[ii], 0);
				s_targetHeaps[ii] = NULL;
			}
		}
		// These are static and outlive bgfx's allocator: their memory has to go now, or the program crashes in their destructors when it ends.
		s_targetHeaps.clear();
		s_targetHeaps.shrink_to_fit();
		s_heapEmptyFrames.clear();
		s_heapEmptyFrames.shrink_to_fit();
		s_peakEntries.clear();
		s_peakEntries.shrink_to_fit();
		s_targetPool.Reset();
		for (uint32_t ii = 0, num = uint32_t(s_retiredHeaps.size() ); ii < num; ++ii)
		{
			DX_RELEASE(s_retiredHeaps[ii].m_heap, 0);
		}
		s_retiredHeaps.clear();
		s_retiredHeaps.shrink_to_fit();
		while (0 < s_numTargets)
		{
			ID3D12Resource* ptr = targetRemove(0);
			DX_RELEASE(ptr, 0);
		}
		for (uint32_t ii = 0; ii < BX_COUNTOF(s_texAlloc); ++ii)
		{
			s_texAlloc[ii] = { -1, 0, 0, 0, 0, 0, 1, false };
			s_texMsaaAlloc[ii] = { -1, 0, 0, 0, 0, 0, 1, true };
		}
		s_targetLiveCommitted = 0;
		g_bgfxHooks.Target_Heaps.store(false, std::memory_order_relaxed);
		g_bgfxHooks.Kept_Bytes.store(0, std::memory_order_relaxed);
		g_bgfxHooks.Target_Normal_Partial_Free.store(0, std::memory_order_relaxed);
		g_bgfxHooks.Target_Reserve.store(0, std::memory_order_relaxed);
		g_bgfxHooks.Target_Reserve_Async.store(0, std::memory_order_relaxed);
		g_bgfxHooks.Target_Large_Reserve_Async.store(0, std::memory_order_relaxed);
		g_bgfxHooks.Pre_Free_Head.store(0, std::memory_order_relaxed);
		g_bgfxHooks.Pre_Free_Tail.store(0, std::memory_order_relaxed);
		MemStats::Card[MemStats::TARGETS].store(0, std::memory_order_relaxed);
		MemStats::Card[MemStats::TARGETS_KEPT].store(0, std::memory_order_relaxed);
	}

#if BX_PLATFORM_WINDOWS
	// What the card has to spare, or a smaller card that the game is told to take it for.
	static HRESULT cardMemory(DXGI_QUERY_VIDEO_MEMORY_INFO& _vmi)
	{
		const HRESULT hr = s_renderD3D12->m_dxgi.m_adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &_vmi);
		const int64_t limit = MemStats::Card_Limit.load();
		if (SUCCEEDED(hr)
		&&  0 < limit)
		{
			_vmi.Budget = bx::min<uint64_t>(_vmi.Budget, uint64_t(limit) );
		}
		return hr;
	}

	static void targetAsyncStart(uint64_t _size, bool _isLarge)
	{
		if (!s_targetUseHeaps || s_renderD3D12->m_lost || NULL == s_renderD3D12->m_device)
		{
			return;
		}
		targetAsyncJoinIfDone();
		const uint32_t cls = TargetHeap::Class_Index(_isLarge);
		bool running = false;
		bool slotOccupied = false;
		{
			bx::MutexScope lock(s_asyncHeapMutex);
			running = s_asyncHeapRunning;
			slotOccupied = (NULL != s_asyncReady[cls].m_heap);
		}
		DXGI_QUERY_VIDEO_MEMORY_INFO vmi;
		if (FAILED(cardMemory(vmi) ) )
		{
			return;
		}
		if (!TargetHeap::Can_Start_Async_Heap(running, slotOccupied, s_asyncBackoffFrames, vmi.CurrentUsage, _size, vmi.Budget) )
		{
			return;
		}
		{
			bx::MutexScope lock(s_asyncHeapMutex);
			if (s_asyncHeapRunning || NULL != s_asyncReady[cls].m_heap)
			{
				return;
			}
			s_asyncDevice = s_renderD3D12->m_device;
			s_asyncWantSize = _size;
			s_asyncWantLarge = _isLarge;
			s_asyncBegunFrame = s_renderFrameNum;
			s_asyncHeapRunning = true;
		}
		if (!s_asyncHeapThread.init(targetAsyncThreadFn, NULL, 0, "TargetHeap") )
		{
			bx::MutexScope lock(s_asyncHeapMutex);
			s_asyncHeapRunning = false;
			return;
		}
		s_asyncHeapStarted = true;
	}

	// Satisfies synchronous match-load Target_Reserve and asynchronous normal/large reserve requests within card budget.
	static void targetProcessReserves(bool _allowAsync)
	{
		if (!s_targetUseHeaps || s_renderD3D12->m_lost || NULL == s_renderD3D12->m_device)
		{
			return;
		}
		const int64_t syncWant       = g_bgfxHooks.Target_Reserve.exchange(0, std::memory_order_relaxed);
		const int64_t asyncWant      = _allowAsync ? g_bgfxHooks.Target_Reserve_Async.load(std::memory_order_relaxed) : 0;
		const int64_t asyncLargeWant = _allowAsync ? g_bgfxHooks.Target_Large_Reserve_Async.load(std::memory_order_relaxed) : 0;
		// Record active async requests even when already satisfied so idle eviction never fights them.
		if (_allowAsync && asyncWant > 0)
		{
			s_recentAsyncNormalBytes = uint64_t(asyncWant);
			s_recentAsyncNormalFrame = s_renderFrameNum;
		}
		if (_allowAsync && asyncLargeWant > 0)
		{
			s_recentAsyncLargeBytes = uint64_t(asyncLargeWant);
			s_recentAsyncLargeFrame = s_renderFrameNum;
		}
		if (syncWant <= 0 && asyncWant <= 0 && asyncLargeWant <= 0)
		{
			return;
		}
		DXGI_QUERY_VIDEO_MEMORY_INFO vmi;
		if (FAILED(cardMemory(vmi) ) )
		{
			return;
		}
		uint64_t avail = TargetHeap::Reserve_Budget_Available(vmi.CurrentUsage, vmi.Budget);

		if (syncWant > 0)
		{
			// New match or settled resize: take syncWant as the new floor, zero zoom peaks, and
			// retire empty large heaps and any empty normal heaps above the new floor immediately.
			s_syncReserveBytes = uint64_t(syncWant);
			s_zoomPeakNormalFloor = 0;
			s_zoomPeakLargeFloor = 0;
			s_recentAsyncNormalBytes = 0;
			s_recentAsyncLargeBytes = 0;
			s_overBudgetDropped = false;
			s_asyncFailureLogged = false;
			{
				bx::MutexScope lock(s_asyncHeapMutex);
				if (NULL != s_asyncReady[1].m_heap)
				{
					DX_RELEASE(s_asyncReady[1].m_heap, 0);
					s_asyncReady[1] = { NULL, 0, 0 };
				}
				if (NULL != s_asyncReady[0].m_heap && s_targetPool.Normal_Capacity() >= uint64_t(syncWant) )
				{
					DX_RELEASE(s_asyncReady[0].m_heap, 0);
					s_asyncReady[0] = { NULL, 0, 0 };
				}
			}
			for (int32_t ii = 0, num = int32_t(s_targetPool.Slot_Count() ); ii < num; ++ii)
			{
				if (!s_targetPool.Is_Empty_Active(ii) )
				{
					continue;
				}
				const uint64_t cap = s_targetPool.Heap_Capacity(ii);
				if (s_targetPool.Is_Large_Heap(ii)
				||  s_targetPool.Normal_Capacity() >= cap + uint64_t(syncWant) )
				{
					targetRetireHeap(ii, false);
				}
			}
			targetDrainRetired(false);
			if (s_targetPool.Normal_Capacity() < uint64_t(syncWant) )
			{
				targetAsyncAdoptReady(false);
			}
			while (s_targetPool.Normal_Capacity() < uint64_t(syncWant) )
			{
				const uint64_t rem = uint64_t(syncWant) - s_targetPool.Normal_Capacity();
				const uint64_t chunk = TargetHeap::Normal_Reserve_Chunk_Bytes(rem);
				if (avail < chunk)
				{
					break;
				}
				ID3D12Heap* heap = createTargetHeapRaw(s_renderD3D12->m_device, chunk);
				if (NULL == heap || targetAttachHeap(heap, chunk, false) < 0)
				{
					break;
				}
				avail -= chunk;
			}
			targetSyncStats();
		}

		if (_allowAsync && asyncLargeWant > 0)
		{
			if (s_targetPool.Large_Capacity() < uint64_t(asyncLargeWant) )
			{
				targetAsyncAdoptReady(true);
			}
			if (s_targetPool.Large_Capacity() >= uint64_t(asyncLargeWant) || avail < TargetHeap::LARGE_HEAP_BYTES)
			{
				g_bgfxHooks.Target_Large_Reserve_Async.store(0, std::memory_order_relaxed);
			}
			else
			{
				targetAsyncStart(TargetHeap::LARGE_HEAP_BYTES, true);
			}
			targetSyncStats();
		}

		if (_allowAsync && asyncWant > 0)
		{
			if (s_targetPool.Normal_Capacity() < uint64_t(asyncWant) )
			{
				targetAsyncAdoptReady(false);
			}
			if (s_targetPool.Normal_Capacity() >= uint64_t(asyncWant) || avail < TargetHeap::NORMAL_GROW_HEAP_BYTES)
			{
				g_bgfxHooks.Target_Reserve_Async.store(0, std::memory_order_relaxed);
			}
			else
			{
				targetAsyncStart(TargetHeap::NORMAL_GROW_HEAP_BYTES, false);
			}
			targetSyncStats();
		}
	}

	// Tier 1 fallback trim: lets go of the oldest until these and so many bytes more take no more than half of what the card has to spare.
	static bool targetTrim(const DXGI_QUERY_VIDEO_MEMORY_INFO& _vmi, uint64_t _size)
	{
		const uint64_t spare = uint64_t(g_bgfxHooks.Kept_Bytes.load() ) + (_vmi.Budget > _vmi.CurrentUsage ? _vmi.Budget - _vmi.CurrentUsage : 0);
		const uint64_t most  = bx::min<uint64_t>(uint64_t(4096) << 20, spare / 2);
		while (0 < s_numTargets
		&&     uint64_t(g_bgfxHooks.Kept_Bytes.load() ) + _size > most)
		{
			s_renderD3D12->m_cmd.release(targetRemove(0) );
		}
		return _size <= most;
	}
#endif // BX_PLATFORM_WINDOWS

	// Drawn to, or a copy of what was.
	static bool targetIs(uint64_t _flags)
	{
		return 0 != (_flags & (BGFX_TEXTURE_RT_MASK | BGFX_TEXTURE_BLIT_DST) ) && 0 == (_flags & BGFX_TEXTURE_READ_BACK);
	}

	static void targetTrackCommitted(ID3D12Device* _device, const D3D12_RESOURCE_DESC& _desc, uint16_t _texIdx, bool _isMsaaResolve)
	{
		const D3D12_RESOURCE_ALLOCATION_INFO rai = getTargetAllocInfo(_device, &_desc);
		if (0 == rai.SizeInBytes || UINT64_MAX == rai.SizeInBytes)
		{
			return;
		}
		TargetAllocSlotD3D12& slot = _isMsaaResolve ? s_texMsaaAlloc[_texIdx] : s_texAlloc[_texIdx];
		slot = { -1, 0, rai.SizeInBytes, uint32_t(_desc.Width), uint32_t(_desc.Height), uint32_t(_desc.Format), uint16_t(_desc.SampleDesc.Count), _isMsaaResolve };
		s_targetLiveCommitted += rai.SizeInBytes;
		targetSyncStats();
	}

	static void targetFreeSlot(TargetAllocSlotD3D12& _slot)
	{
		if (0 == _slot.m_size)
		{
			return;
		}
		if (0 <= _slot.m_heap)
		{
			s_targetPool.Free(_slot.m_heap, _slot.m_offset, _slot.m_size, s_renderD3D12->m_cmd.m_currentFence);
		}
		else
		{
			s_targetLiveCommitted = s_targetLiveCommitted >= _slot.m_size ? (s_targetLiveCommitted - _slot.m_size) : 0;
		}
		_slot = { -1, 0, 0, 0, 0, 0, 1, _slot.m_msaaResolve };
		targetSyncStats();
	}

	// Releases heap ranges of replaced targets that the API thread guaranteed are unused in s_renderFrameNum,
	// so replacements created in m_cmdPre alias the vacated range instead of overlapping it for a frame.
	static void targetDrainPreFree()
	{
		if (!s_targetUseHeaps)
		{
			return;
		}
		uint32_t head = g_bgfxHooks.Pre_Free_Head.load(std::memory_order_relaxed);
		const uint32_t tail = g_bgfxHooks.Pre_Free_Tail.load(std::memory_order_acquire);
		while (head != tail)
		{
			const BgfxHooks::PreFreeEntry& e = g_bgfxHooks.Pre_Free_Ring[head & (BgfxHooks::PRE_FREE_CAP - 1u)];
			if (e.Frame > s_renderFrameNum)
			{
				break;
			}
			if (e.TexIdx < BGFX_CONFIG_MAX_TEXTURES)
			{
				if (0 < s_texAlloc[e.TexIdx].m_size || 0 < s_texMsaaAlloc[e.TexIdx].m_size)
				{
					++s_preFreeCount;
				}
				targetFreeSlot(s_texAlloc[e.TexIdx]);
				targetFreeSlot(s_texMsaaAlloc[e.TexIdx]);
			}
			++head;
		}
		g_bgfxHooks.Pre_Free_Head.store(head, std::memory_order_release);
	}

	// Places a target texture (or its single-sample MSAA resolve) into the target heap pool and emits an aliasing barrier.
	static ID3D12Resource* targetAllocPlaced(
		  ID3D12Device* _device
		, ID3D12GraphicsCommandList* _commandList
		, const D3D12_RESOURCE_DESC& _desc
		, const D3D12_CLEAR_VALUE* _clearValue
		, uint16_t _texIdx
		, bool _isMsaaResolve
		, bool& _outReusedHeap
		, bool& _outWaitedAsync)
	{
		_outReusedHeap = false;
		_outWaitedAsync = false;
		if (!s_targetUseHeaps || s_renderD3D12->m_lost)
		{
			return NULL;
		}
		targetDrainPreFree();
#if BX_PLATFORM_WINDOWS
		targetProcessReserves(false);
#endif
		const D3D12_RESOURCE_ALLOCATION_INFO rai = getTargetAllocInfo(_device, &_desc);
		if (0 == rai.SizeInBytes || UINT64_MAX == rai.SizeInBytes)
		{
			return NULL;
		}
		const uint64_t minAlign = _desc.SampleDesc.Count > 1 ? TargetHeap::ALIGN_MSAA : TargetHeap::ALIGN_DEFAULT;
		const uint64_t align = rai.Alignment > minAlign ? rai.Alignment : minAlign;
		const uint64_t size  = TargetHeap::Align_Up(rai.SizeInBytes, TargetHeap::ALIGN_DEFAULT);
		if (!TargetHeap::Is_Power_Of_Two(align) || UINT64_MAX == size)
		{
			return NULL;
		}

		// Only 6144x6144+ square tile sets (and their MSAA resolves) use 512 MB large heaps.
		const bool parentIsLarge = _isMsaaResolve && (0 <= s_texAlloc[_texIdx].m_heap) && s_targetPool.Is_Large_Heap(s_texAlloc[_texIdx].m_heap);
		const bool useLarge = TargetHeap::Use_Large_Heap(size, uint32_t(_desc.Width), uint32_t(_desc.Height), parentIsLarge);
		int32_t heapId = -1;
		uint64_t offset = 0;
		if (s_targetPool.Alloc(size, align, heapId, offset, useLarge) )
		{
			_outReusedHeap = true;
		}
		else
		{
			const uint64_t baseChunk = (!useLarge && 0 == s_targetPool.Normal_Capacity() )
				? TargetHeap::Normal_Startup_Heap_Bytes(size)
				: 0ull;
			const uint64_t chunk = TargetHeap::Heap_Bytes_For(size, useLarge, baseChunk);
			uint64_t actualSize = 0;
			ID3D12Heap* heap = targetAsyncTake(chunk, useLarge, actualSize, _outWaitedAsync);
			if (NULL != heap)
			{
				_outReusedHeap = true;
			}
			else
			{
				targetDrainRetired(false);
#if BX_PLATFORM_WINDOWS
				DXGI_QUERY_VIDEO_MEMORY_INFO vmi;
				if (SUCCEEDED(cardMemory(vmi) ) )
				{
					const uint64_t dropBytes = TargetHeap::Over_Budget_Drop_Bytes(vmi.CurrentUsage, chunk, vmi.Budget, targetRetiredBytes() );
					if (dropBytes > 0 && targetDropEmptyHeaps(false, dropBytes) > 0)
					{
						s_overBudgetDropped = true;
					}
				}
#endif
				heap = createTargetHeapRaw(_device, chunk);
				actualSize = chunk;
				if (NULL != heap && s_renderFrameNum > 10)
				{
					++s_syncHeapCreates;
					if (NULL != g_bgfxHooks.Log_Line)
					{
						char line[200];
						bx::snprintf(line, sizeof(line)
							, "[BGFX] target sync CreateHeap frame=%u chunk=%lluMB for %ux%u fmt=%u %ux%s (%.1fMB)"
							, s_renderFrameNum
							, (unsigned long long)(chunk >> 20)
							, uint32_t(_desc.Width)
							, uint32_t(_desc.Height)
							, uint32_t(_desc.Format)
							, uint32_t(_desc.SampleDesc.Count)
							, _isMsaaResolve ? " resolve" : ""
							, double(size) / (1024.0 * 1024.0)
							);
						g_bgfxHooks.Log_Line(line);
					}
				}
			}
			if (NULL == heap)
			{
				return NULL;
			}
			heapId = targetAttachHeap(heap, actualSize, useLarge);
			if (heapId < 0 || !s_targetPool.Alloc(size, align, heapId, offset, useLarge) )
			{
				return NULL;
			}
		}

		ID3D12Resource* ptr = NULL;
		const HRESULT hr = _device->CreatePlacedResource(
			  s_targetHeaps[size_t(heapId)]
			, offset
			, &_desc
			, D3D12_RESOURCE_STATE_COMMON
			, _clearValue
			, IID_ID3D12Resource
			, (void**)&ptr
			);
		if (FAILED(hr) || NULL == ptr)
		{
			s_targetPool.Free(heapId, offset, size, 0);
			return NULL;
		}

		if (size_t(heapId) < s_heapEmptyFrames.size() )
		{
			s_heapEmptyFrames[size_t(heapId)] = 0;
		}
		if (g_bgfxHooks.Zoom_Active.load(std::memory_order_relaxed) )
		{
			const uint64_t normFloor = TargetHeap::Zoom_Peak_Floor(s_targetPool.Normal_Used(), TargetHeap::NORMAL_GROW_HEAP_BYTES);
			const uint64_t largeFloor = TargetHeap::Zoom_Peak_Floor(s_targetPool.Large_Used(), TargetHeap::LARGE_HEAP_BYTES);
			if (normFloor > s_zoomPeakNormalFloor) { s_zoomPeakNormalFloor = normFloor; }
			if (largeFloor > s_zoomPeakLargeFloor) { s_zoomPeakLargeFloor = largeFloor; }
		}
		TargetAllocSlotD3D12& slot = _isMsaaResolve ? s_texMsaaAlloc[_texIdx] : s_texAlloc[_texIdx];
		slot = { heapId, offset, size, uint32_t(_desc.Width), uint32_t(_desc.Height), uint32_t(_desc.Format), uint16_t(_desc.SampleDesc.Count), _isMsaaResolve };
		targetSyncStats();

		if (NULL != _commandList)
		{
			D3D12_RESOURCE_BARRIER barrier = {};
			barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_ALIASING;
			barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
			barrier.Aliasing.pResourceBefore = NULL;
			barrier.Aliasing.pResourceAfter  = ptr;
			_commandList->ResourceBarrier(1, &barrier);
		}

#if BX_PLATFORM_WINDOWS
		// If normal free space gets too tight to hold another full-size world target, prepare a 128 MB chunk off-thread.
		if (!useLarge
		&&  s_targetPool.Normal_Free() < (uint64_t(80) << 20)
		&&  s_targetPool.Normal_Largest_Free(TargetHeap::ALIGN_DEFAULT) < (uint64_t(56) << 20) )
		{
			targetAsyncStart(TargetHeap::NORMAL_GROW_HEAP_BYTES, false);
		}
#endif
		return ptr;
	}

	// Tier 1 fallback: keeps a target that was given back.
	static bool targetKeep(ID3D12Resource* _ptr, D3D12_RESOURCE_STATES _state)
	{
#if BX_PLATFORM_WINDOWS
		const D3D12_RESOURCE_DESC desc = getResourceDesc(_ptr);
		const uint64_t size = getTargetAllocInfo(s_renderD3D12->m_device, &desc).SizeInBytes;
		DXGI_QUERY_VIDEO_MEMORY_INFO vmi;
		if (size < (uint64_t(1) << 20)
		||  FAILED(cardMemory(vmi) ) )
		{
			return false;
		}

		if (s_numTargets == BX_COUNTOF(s_target) )
		{
			s_renderD3D12->m_cmd.release(targetRemove(0) );
		}
		if (!targetTrim(vmi, size) )
		{
			return false;
		}
		s_target[s_numTargets++] = { _ptr, desc, _state, size };
		g_bgfxHooks.Kept_Bytes += int64_t(size);
		return true;
#else
		BX_UNUSED(_ptr, _state);
		return false;
#endif // BX_PLATFORM_WINDOWS
	}

	static ID3D12Resource* targetTake(const D3D12_RESOURCE_DESC& _desc, D3D12_RESOURCE_STATES& _state)
	{
		for (uint32_t ii = s_numTargets; ii-- > 0;)
		{
			const D3D12_RESOURCE_DESC& desc = s_target[ii].m_desc;
			if (desc.Dimension == _desc.Dimension
			&&  desc.Width == _desc.Width
			&&  desc.Height == _desc.Height
			&&  desc.DepthOrArraySize == _desc.DepthOrArraySize
			&&  desc.MipLevels == _desc.MipLevels
			&&  desc.Format == _desc.Format
			&&  desc.SampleDesc.Count == _desc.SampleDesc.Count
			&&  desc.SampleDesc.Quality == _desc.SampleDesc.Quality
			&&  desc.Flags == _desc.Flags)
			{
				_state = s_target[ii].m_state;
				return targetRemove(ii);
			}
		}
		return NULL;
	}

	void* TextureD3D12::create(const Memory* _mem, uint64_t _flags, uint8_t _skip, uint64_t _external)
	{
]=])
opents_patch_bgfx(d3d12 target_take "\t\t\t\tm_ptr = createCommittedResource(\n\t\t\t\t\t  device\n\t\t\t\t\t, HeapProperty::Texture\n\t\t\t\t\t, &resourceDesc\n\t\t\t\t\t, clearValue\n\t\t\t\t\t, renderTarget\n\t\t\t\t\t, externalShared\n\t\t\t\t\t\t? D3D12_HEAP_FLAG_SHARED\n\t\t\t\t\t\t: D3D12_HEAP_FLAG_NONE\n\t\t\t\t\t);\n" [=[
				const uint16_t texIdx = uint16_t(this - s_renderD3D12->m_textures);
				const bool kept = targetIs(m_flags);
				bool placedPtr = false;
				bool reusedHeap = false;
				bool waitedAsync = false;
				int64_t placedT0 = 0;
				m_ptr = NULL;
				if (kept && !externalShared && 0 == kk && !isVideoDecodeDst)
				{
					if (s_targetUseHeaps)
					{
						placedT0 = bx::getHPCounter();
						m_ptr = targetAllocPlaced(device, commandList, resourceDesc, clearValue, texIdx, false, reusedHeap, waitedAsync);
						placedPtr = (NULL != m_ptr);
						if (placedPtr)
						{
							m_state = D3D12_RESOURCE_STATE_COMMON;
						}
						if (NULL != g_bgfxHooks.Target_Made)
						{
							g_bgfxHooks.Target_Made(ti.width, ti.height, uint32_t(resourceDesc.Format), placedPtr && reusedHeap);
						}
					}
					else
					{
						m_ptr = targetTake(resourceDesc, m_state);
						if (NULL != g_bgfxHooks.Target_Made)
						{
							g_bgfxHooks.Target_Made(ti.width, ti.height, uint32_t(resourceDesc.Format), NULL != m_ptr);
						}
						if (NULL != m_ptr)
						{
							targetTrackCommitted(device, resourceDesc, texIdx, false);
						}
					}
				}
				if (NULL == m_ptr)
				{
					m_ptr = createCommittedResource(
						  device
						, HeapProperty::Texture
						, &resourceDesc
						, clearValue
						, renderTarget
						, externalShared
							? D3D12_HEAP_FLAG_SHARED
							: D3D12_HEAP_FLAG_NONE
						);
					if (NULL != m_ptr && kept && !externalShared)
					{
						targetTrackCommitted(device, resourceDesc, texIdx, false);
					}
				}
				// Placed RT and depth targets in aliased or unzeroed memory must initialise their compression metadata before first use.
				if (placedPtr && NULL != commandList)
				{
					if (0 != (resourceDesc.Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET) )
					{
						setState(commandList, D3D12_RESOURCE_STATE_RENDER_TARGET);
						commandList->DiscardResource(m_ptr, NULL);
					}
					else if (0 != (resourceDesc.Flags & D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL) )
					{
						setState(commandList, D3D12_RESOURCE_STATE_DEPTH_WRITE);
						commandList->DiscardResource(m_ptr, NULL);
					}
				}
				if (placedPtr && reusedHeap)
				{
					const int64_t elapsed = bx::getHPCounter() - placedT0;
					if (waitedAsync)
					{
						++s_asyncWaitCount;
						if (elapsed > s_asyncWaitTicksMax)
						{
							s_asyncWaitTicksMax = elapsed;
						}
					}
					else
					{
						targetRecordPlacedCreate(elapsed);
					}
				}
]=])
opents_patch_bgfx(d3d12 target_msaa_resolve "\t\t\t\tm_singleMsaa = createCommittedResource(device, HeapProperty::Texture, &rd, NULL);\n\n\t\t\t\tsetResourceBarrier(commandList\n\t\t\t\t\t, m_singleMsaa\n\t\t\t\t\t, D3D12_RESOURCE_STATE_COMMON\n\t\t\t\t\t, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE\n\t\t\t\t);\n" [=[
				const uint16_t msaaTexIdx = uint16_t(this - s_renderD3D12->m_textures);
				bool reusedMsaaHeap = false;
				bool waitedMsaaAsync = false;
				m_singleMsaa = (s_targetUseHeaps && targetIs(m_flags) && !externalShared && !isVideoDecodeDst)
					? targetAllocPlaced(device, commandList, rd, NULL, msaaTexIdx, true, reusedMsaaHeap, waitedMsaaAsync)
					: NULL
					;
				if (NULL == m_singleMsaa)
				{
					m_singleMsaa = createCommittedResource(device, HeapProperty::Texture, &rd, NULL);
					if (NULL != m_singleMsaa && targetIs(m_flags) && !externalShared)
					{
						targetTrackCommitted(device, rd, msaaTexIdx, true);
					}
				}

				if (NULL != m_singleMsaa && NULL != commandList)
				{
					setResourceBarrier(commandList
						, m_singleMsaa
						, D3D12_RESOURCE_STATE_COMMON
						, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE
					);
				}
]=])
opents_patch_bgfx(d3d12 target_keep "\t\t\telse\n\t\t\t{\n\t\t\t\ts_renderD3D12->m_cmd.release(m_ptr);\n\t\t\t}\n\n\t\t\tm_ptr   = NULL;\n\t\t\tm_state = D3D12_RESOURCE_STATE_COMMON;\n\n\t\t\tif (NULL != m_singleMsaa)\n\t\t\t{\n\t\t\t\ts_renderD3D12->m_cmd.release(m_singleMsaa);\n\t\t\t\tm_singleMsaa = NULL;\n\t\t\t}\n" [=[
			else
			{
				const uint16_t texIdx = uint16_t(this - s_renderD3D12->m_textures);
				const bool gpuIdle = (NULL == s_renderD3D12->m_commandList);
				if (s_targetUseHeaps)
				{
					targetFreeSlot(s_texAlloc[texIdx]);
					if (gpuIdle) { DX_RELEASE(m_ptr, 0); }
					else         { s_renderD3D12->m_cmd.release(m_ptr); }
				}
				else
				{
					targetFreeSlot(s_texAlloc[texIdx]);
					if (gpuIdle || externalShared || !targetIs(m_flags) || !targetKeep(m_ptr, m_state) )
					{
						if (gpuIdle) { DX_RELEASE(m_ptr, 0); }
						else         { s_renderD3D12->m_cmd.release(m_ptr); }
					}
					else
					{
						targetSyncStats();
					}
				}
			}

			m_ptr   = NULL;
			m_state = D3D12_RESOURCE_STATE_COMMON;

			if (NULL != m_singleMsaa)
			{
				const uint16_t texIdx = uint16_t(this - s_renderD3D12->m_textures);
				const bool gpuIdle = (NULL == s_renderD3D12->m_commandList);
				targetFreeSlot(s_texMsaaAlloc[texIdx]);
				if (gpuIdle) { DX_RELEASE(m_singleMsaa, 0); }
				else         { s_renderD3D12->m_cmd.release(m_singleMsaa); }
				m_singleMsaa = NULL;
			}
]=])
opents_patch_bgfx(d3d12 target_shutdown "\t\t\t\tm_textures[ii].destroy();\n\t\t\t}\n" "\t\t\t\tm_textures[ii].destroy();\n\t\t\t}\n\t\t\ttargetShutdown();\n\t\t\tuploadForget();\n")
opents_patch_bgfx(d3d12 target_stats "\t\tperfStats.gpuMemoryMax  = int64_t(vmi[0].Budget);\n\t\tperfStats.gpuMemoryUsed = int64_t(vmi[0].CurrentUsage);\n" [=[
		MemStats::Card_Budget = int64_t(vmi[0].Budget);
		MemStats::Card_Used   = int64_t(vmi[0].CurrentUsage);
		DX_CHECK(cardMemory(vmi[0]) );
		perfStats.gpuMemoryMax  = int64_t(vmi[0].Budget);
		if (s_targetUseHeaps)
		{
			targetDrainRetired(false);
			targetAsyncJoinIfDone();
			if (s_asyncBackoffFrames > 0)
			{
				--s_asyncBackoffFrames;
			}
			if (vmi[0].CurrentUsage > vmi[0].Budget)
			{
				g_bgfxHooks.Target_Reserve_Async.store(0, std::memory_order_relaxed);
				g_bgfxHooks.Target_Large_Reserve_Async.store(0, std::memory_order_relaxed);
				const uint64_t dropBytes = TargetHeap::Over_Budget_Drop_Bytes(vmi[0].CurrentUsage, 0, vmi[0].Budget, targetRetiredBytes() );
				if (dropBytes > 0 && targetDropEmptyHeaps(false, dropBytes) > 0)
				{
					s_overBudgetDropped = true;
				}
			}
			else
			{
				if (s_overBudgetDropped)
				{
					const uint64_t avail = TargetHeap::Reserve_Budget_Available(vmi[0].CurrentUsage, vmi[0].Budget);
					const uint64_t wantNorm = bx::max<uint64_t>(s_syncReserveBytes, s_zoomPeakNormalFloor);
					const uint64_t wantLarge = s_zoomPeakLargeFloor;
					bool raised = false;
					if (s_targetPool.Normal_Capacity() < wantNorm && avail >= TargetHeap::NORMAL_GROW_HEAP_BYTES)
					{
						g_bgfxHooks.Raise_Async_Reserve(int64_t(wantNorm) );
						raised = true;
					}
					if (s_targetPool.Large_Capacity() < wantLarge && avail >= TargetHeap::LARGE_HEAP_BYTES)
					{
						g_bgfxHooks.Raise_Async_Large_Reserve(int64_t(wantLarge) );
						raised = true;
					}
					if (raised || (s_targetPool.Normal_Capacity() >= wantNorm && s_targetPool.Large_Capacity() >= wantLarge) )
					{
						s_overBudgetDropped = false;
					}
				}
				targetProcessReserves(true);
				targetTickIdleHeaps();
			}
			const uint64_t reclaimable = targetReclaimableBytes();
			perfStats.gpuMemoryUsed = vmi[0].CurrentUsage > reclaimable ? int64_t(vmi[0].CurrentUsage - reclaimable) : 0;
			targetSyncStats();
		}
		else
		{
			targetTrim(vmi[0], 0);
			const int64_t kept = g_bgfxHooks.Kept_Bytes.load(std::memory_order_relaxed);
			perfStats.gpuMemoryUsed = int64_t(vmi[0].CurrentUsage) - kept;
			MemStats::Card[MemStats::TARGETS_KEPT].store(kept, std::memory_order_relaxed);
		}
]=])
opents_patch_bgfx(d3d12 upload_open "\t\tD3D12_RESOURCE_STATES state = setState(_commandList, D3D12_RESOURCE_STATE_COPY_DEST);\n\n\t\tconst uint32_t bpp    = " "\t\tconst uint32_t bpp    = ")
opents_patch_bgfx(d3d12 upload_texture "\t\tID3D12Resource* staging = createCommittedResource(s_renderD3D12->m_device, HeapProperty::Upload, totalBytes);\n\t\tuint8_t* dstData;\n\n\t\tD3D12_RANGE readRange = { 0, 0 };\n\t\tDX_CHECK(staging->Map(0, &readRange, (void**)&dstData) );\n" [=[
		uploadOpen(_commandList, *this, { subres
			, _rect.m_x, _rect.m_y, uint32_t(box.front)
			, _rect.m_x + (box.right - box.left), _rect.m_y + (box.bottom - box.top), uint32_t(box.back)
			});

		ID3D12Resource* staging;
		uint64_t pageOffset;
		uint8_t* dstData = uploadAlloc(totalBytes, &staging, &pageOffset);
		const bool own = NULL == dstData;
		if (own)
		{
			staging = createCommittedResource(s_renderD3D12->m_device, HeapProperty::Upload, totalBytes);
			D3D12_RANGE readRange = { 0, 0 };
			DX_CHECK(staging->Map(0, &readRange, (void**)&dstData) );
		}
		else
		{
			layout.Offset = pageOffset;
		}
]=])
opents_patch_bgfx(d3d12 upload_texture_end "\t\tD3D12_RANGE writeRange = { 0, numRows*rowPitch };\n\t\tstaging->Unmap(0, &writeRange);\n\n\t\tD3D12_TEXTURE_COPY_LOCATION dst = " [=[
		if (own)
		{
			D3D12_RANGE writeRange = { 0, numRows*rowPitch };
			staging->Unmap(0, &writeRange);
		}

		D3D12_TEXTURE_COPY_LOCATION dst = ]=])
opents_patch_bgfx(d3d12 upload_texture_done "_rect.m_x, _rect.m_y, 0, &src, &box);\n\n\t\tsetState(_commandList, state);\n\n\t\ts_renderD3D12->m_cmd.release(staging);\n" [=[
_rect.m_x, _rect.m_y, 0, &src, &box);

		if (own)
		{
			s_renderD3D12->m_cmd.release(staging);
		}
]=])
opents_patch_bgfx(d3d12 upload_submit "\t\tuint32_t frameQueryIdx = m_gpuTimer.begin(BGFX_CONFIG_MAX_VIEWS, _render->m_frameNum);\n" "\t\ts_renderFrameNum = _render->m_frameNum;\n\t\ttargetDrainPreFree();\n\t\tuploadRestoreStates(m_commandList);\n\n\t\tuint32_t frameQueryIdx = m_gpuTimer.begin(BGFX_CONFIG_MAX_VIEWS, _render->m_frameNum);\n")
opents_patch_bgfx(d3d12 samples "\t\t\tdesc.SampleDesc = m_scd.sampleDesc;\n" "\t\t\tdesc.SampleDesc = sampleDesc;\n")
opents_patch_bgfx(d3d12 quality "s_msaa[ii].Quality = data.NumQualityLevels-1;" "s_msaa[ii].Quality = 0;")
opents_patch_bgfx(d3d11 quality "s_msaa[ii].Quality = quality - 1;" "s_msaa[ii].Quality = 0;")
# Non-blocking pooled D3D12 readTexture: avoids stalling the render thread with finish() on every
# readback (video clip capture, HDR/clean screenshots) while still retiring reads within bgfx's
# 2-frame readTexture ticket guarantee and releasing all pooled buffers on preReset/shutdown.
opents_patch_bgfx(d3d12 async_rb_flip
    "\t\t\t\tm_cmd.finish(m_backBufferColorFence[(m_backBufferColorIdx-1) % m_scd.bufferCount]);\n"
    "\t\t\t\tm_cmd.finish(m_backBufferColorFence[(m_backBufferColorIdx-1) % m_scd.bufferCount]);\n\t\t\t\tdrainAsyncReadbacks(false, false);\n")
opents_patch_bgfx(d3d12 async_rb_read
    "\t\tvoid readTexture(TextureHandle _handle, void* _data, uint16_t _layer, uint8_t _mip) override\n\t\t{\n\t\t\tconst TextureD3D12& texture = m_textures[_handle.idx];\n\n\t\t\tconst uint32_t subresource = _mip + _layer*texture.m_numMips;\n\n\t\t\tD3D12_RESOURCE_DESC desc = getResourceDesc(texture.m_ptr);\n\n\t\t\tD3D12_PLACED_SUBRESOURCE_FOOTPRINT layout;\n\t\t\tuint32_t numRows;\n\t\t\tuint64_t total;\n\t\t\tm_device->GetCopyableFootprints(&desc\n\t\t\t\t, subresource\n\t\t\t\t, 1\n\t\t\t\t, 0\n\t\t\t\t, &layout\n\t\t\t\t, &numRows\n\t\t\t\t, NULL\n\t\t\t\t, &total\n\t\t\t\t);\n\n\t\t\tuint32_t srcPitch = layout.Footprint.RowPitch;\n\n\t\t\tID3D12Resource* readback = createCommittedResource(m_device, HeapProperty::ReadBack, total);\n\n\t\t\tconst uint32_t srcWidth  = bx::max(1u, texture.m_width >>_mip);\n\t\t\tconst uint32_t srcHeight = bx::max(1u, texture.m_height>>_mip);\n\n\t\t\tD3D12_BOX box;\n\t\t\tbox.left   = 0;\n\t\t\tbox.top    = 0;\n\t\t\tbox.right  = srcWidth;\n\t\t\tbox.bottom = srcHeight;\n\t\t\tbox.front  = 0;\n\t\t\tbox.back   = 1;\n\n\t\t\tD3D12_TEXTURE_COPY_LOCATION dstLocation = { readback,      D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,  { layout } };\n\t\t\tD3D12_TEXTURE_COPY_LOCATION srcLocation = { texture.m_ptr, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, { }        };\n\t\t\tsrcLocation.SubresourceIndex = subresource;\n\t\t\tm_commandList->CopyTextureRegion(&dstLocation, 0, 0, 0, &srcLocation, &box);\n\n\t\t\tfinish();\n\t\t\tm_commandList = m_cmd.alloc();\n\n\t\t\tconst uint8_t bpp = bimg::getBitsPerPixel(bimg::TextureFormat::Enum(texture.m_textureFormat) );\n\t\t\tuint8_t* dst      = (uint8_t*)_data;\n\t\t\tuint32_t dstPitch = srcWidth*bpp/8;\n\n\t\t\tuint32_t pitch = bx::min(srcPitch, dstPitch);\n\n\t\t\tuint8_t* src;\n\t\t\treadback->Map(0, NULL, (void**)&src);\n\n\t\t\tbx::memCopy(dst, dstPitch, src, srcPitch, pitch, srcHeight);\n\n\t\t\tD3D12_RANGE writeRange = { 0, 0 };\n\t\t\treadback->Unmap(0, &writeRange);\n\n\t\t\tDX_RELEASE(readback, 0);\n\t\t}"
    "\t\tstruct AsyncReadbackD3D12\n\t\t{\n\t\t\tID3D12Resource* readback;\n\t\t\tuint8_t* dst;\n\t\t\tuint64_t total;\n\t\t\tuint32_t srcPitch;\n\t\t\tuint32_t dstPitch;\n\t\t\tuint32_t pitch;\n\t\t\tuint32_t srcHeight;\n\t\t\tuint64_t fence;\n\t\t\tuint32_t age;\n\t\t};\n\t\tstruct ReadbackPoolSlotD3D12\n\t\t{\n\t\t\tID3D12Resource* res;\n\t\t\tuint64_t total;\n\t\t};\n\t\tAsyncReadbackD3D12 m_asyncReadbacks[8];\n\t\tuint32_t m_asyncReadbackCount = 0;\n\t\tReadbackPoolSlotD3D12 m_readbackPool[8];\n\t\tuint32_t m_readbackPoolCount = 0;\n\n\t\tID3D12Resource* acquireReadbackBuffer(uint64_t _total)\n\t\t{\n\t\t\tfor (uint32_t i = 0; i < m_readbackPoolCount; ++i)\n\t\t\t{\n\t\t\t\tif (m_readbackPool[i].total == _total)\n\t\t\t\t{\n\t\t\t\t\tID3D12Resource* res = m_readbackPool[i].res;\n\t\t\t\t\tm_readbackPool[i] = m_readbackPool[--m_readbackPoolCount];\n\t\t\t\t\treturn res;\n\t\t\t\t}\n\t\t\t}\n\t\t\treturn createCommittedResource(m_device, HeapProperty::ReadBack, _total);\n\t\t}\n\n\t\tvoid recycleReadbackBuffer(ID3D12Resource* _res, uint64_t _total)\n\t\t{\n\t\t\tif (NULL == _res) { return; }\n\t\t\tif (!m_lost && m_readbackPoolCount < BX_COUNTOF(m_readbackPool) )\n\t\t\t{\n\t\t\t\tm_readbackPool[m_readbackPoolCount++] = { _res, _total };\n\t\t\t\treturn;\n\t\t\t}\n\t\t\tDX_RELEASE(_res, 0);\n\t\t}\n\n\t\tvoid releaseReadbackPool()\n\t\t{\n\t\t\tfor (uint32_t i = 0; i < m_readbackPoolCount; ++i)\n\t\t\t{\n\t\t\t\tDX_RELEASE(m_readbackPool[i].res, 0);\n\t\t\t}\n\t\t\tm_readbackPoolCount = 0;\n\t\t}\n\n\t\tvoid drainAsyncReadbacks(bool _waitAll, bool _ageFrame)\n\t\t{\n\t\t\tif (0 == m_asyncReadbackCount) { return; }\n\t\t\tif (!m_lost) { m_cmd.consume(0); }\n\t\t\tuint32_t out = 0;\n\t\t\tfor (uint32_t i = 0; i < m_asyncReadbackCount; ++i)\n\t\t\t{\n\t\t\t\tAsyncReadbackD3D12 rb = m_asyncReadbacks[i];\n\t\t\t\tif (_ageFrame) { rb.age++; }\n\t\t\t\tif (m_lost)\n\t\t\t\t{\n\t\t\t\t\tDX_RELEASE(rb.readback, 0);\n\t\t\t\t\tcontinue;\n\t\t\t\t}\n\t\t\t\tif (_waitAll || rb.age >= 1)\n\t\t\t\t{\n\t\t\t\t\tif (rb.fence > m_cmd.m_completedFence)\n\t\t\t\t\t{\n\t\t\t\t\t\tm_cmd.finish(rb.fence);\n\t\t\t\t\t}\n\t\t\t\t}\n\t\t\t\tif (rb.fence <= m_cmd.m_completedFence)\n\t\t\t\t{\n\t\t\t\t\tuint8_t* src = NULL;\n\t\t\t\t\tif (SUCCEEDED(rb.readback->Map(0, NULL, (void**)&src) ) && NULL != src)\n\t\t\t\t\t{\n\t\t\t\t\t\tbx::memCopy(rb.dst, rb.dstPitch, src, rb.srcPitch, rb.pitch, rb.srcHeight);\n\t\t\t\t\t\tD3D12_RANGE writeRange = { 0, 0 };\n\t\t\t\t\t\trb.readback->Unmap(0, &writeRange);\n\t\t\t\t\t}\n\t\t\t\t\trecycleReadbackBuffer(rb.readback, rb.total);\n\t\t\t\t}\n\t\t\t\telse\n\t\t\t\t{\n\t\t\t\t\tm_asyncReadbacks[out++] = rb;\n\t\t\t\t}\n\t\t\t}\n\t\t\tm_asyncReadbackCount = out;\n\t\t}\n\n\t\tvoid readTexture(TextureHandle _handle, void* _data, uint16_t _layer, uint8_t _mip) override\n\t\t{\n\t\t\tif (m_lost) { return; }\n\t\t\tif (m_asyncReadbackCount >= BX_COUNTOF(m_asyncReadbacks) )\n\t\t\t{\n\t\t\t\tdrainAsyncReadbacks(true, false);\n\t\t\t}\n\t\t\tconst TextureD3D12& texture = m_textures[_handle.idx];\n\n\t\t\tconst uint32_t subresource = _mip + _layer*texture.m_numMips;\n\n\t\t\tD3D12_RESOURCE_DESC desc = getResourceDesc(texture.m_ptr);\n\n\t\t\tD3D12_PLACED_SUBRESOURCE_FOOTPRINT layout;\n\t\t\tuint32_t numRows;\n\t\t\tuint64_t total;\n\t\t\tm_device->GetCopyableFootprints(&desc\n\t\t\t\t, subresource\n\t\t\t\t, 1\n\t\t\t\t, 0\n\t\t\t\t, &layout\n\t\t\t\t, &numRows\n\t\t\t\t, NULL\n\t\t\t\t, &total\n\t\t\t\t);\n\n\t\t\tuint32_t srcPitch = layout.Footprint.RowPitch;\n\n\t\t\tID3D12Resource* readback = acquireReadbackBuffer(total);\n\n\t\t\tconst uint32_t srcWidth  = bx::max(1u, texture.m_width >>_mip);\n\t\t\tconst uint32_t srcHeight = bx::max(1u, texture.m_height>>_mip);\n\n\t\t\tD3D12_BOX box;\n\t\t\tbox.left   = 0;\n\t\t\tbox.top    = 0;\n\t\t\tbox.right  = srcWidth;\n\t\t\tbox.bottom = srcHeight;\n\t\t\tbox.front  = 0;\n\t\t\tbox.back   = 1;\n\n\t\t\tD3D12_TEXTURE_COPY_LOCATION dstLocation = { readback,      D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,  { layout } };\n\t\t\tD3D12_TEXTURE_COPY_LOCATION srcLocation = { texture.m_ptr, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, { }        };\n\t\t\tsrcLocation.SubresourceIndex = subresource;\n\t\t\tm_commandList->CopyTextureRegion(&dstLocation, 0, 0, 0, &srcLocation, &box);\n\n\t\t\tconst uint64_t fence = kick();\n\n\t\t\tconst uint8_t bpp = bimg::getBitsPerPixel(bimg::TextureFormat::Enum(texture.m_textureFormat) );\n\t\t\tuint32_t dstPitch = srcWidth*bpp/8;\n\t\t\tuint32_t pitch = bx::min(srcPitch, dstPitch);\n\t\t\tm_asyncReadbacks[m_asyncReadbackCount++] = { readback, (uint8_t*)_data, total, srcPitch, dstPitch, pitch, srcHeight, fence, 0 };\n\t\t}")
opents_patch_bgfx(d3d12 async_rb_destroy
    "\t\tvoid destroyTexture(TextureHandle _handle) override\n\t\t{\n\t\t\tm_textures[_handle.idx].destroy();\n\t\t}"
    "\t\tvoid destroyTexture(TextureHandle _handle) override\n\t\t{\n\t\t\tif (0 != m_asyncReadbackCount) { drainAsyncReadbacks(true, false); }\n\t\t\tm_textures[_handle.idx].destroy();\n\t\t}")
opents_patch_bgfx(d3d12 async_rb_reset
    "\t\tvoid preReset()\n\t\t{\n\t\t\tfinishAll();\n"
    "\t\tvoid preReset()\n\t\t{\n\t\t\tfinishAll();\n\t\t\tdrainAsyncReadbacks(true, false);\n\t\t\treleaseReadbackPool();\n\t\t\tuploadRelease();\n\t\t\ttargetRelease();\n")
opents_patch_bgfx(d3d12 async_rb_submit
    "\t\tm_backBufferColorFence[m_backBufferColorIdx] = kick();\n\t\tm_cmd.m_pipelineStatsSum.reset();"
    "\t\tm_backBufferColorFence[m_backBufferColorIdx] = kick();\n\t\ts_renderFrameNum = _render->m_frameNum + 1;\n\t\tdrainAsyncReadbacks(false, true);\n\t\tm_cmd.m_pipelineStatsSum.reset();")
get_target_property(_bgfx_sources bgfx SOURCES)
foreach(_renderer d3d11 d3d12)
    # Rewritten only when the text differs, so a reconfigure does not rebuild bgfx.
    set(_file "${_bgfx_patched}/renderer_${_renderer}.cpp")
    file(WRITE "${_file}.tmp" "${_${_renderer}}")
    configure_file("${_file}.tmp" "${_file}" COPYONLY)
    list(FIND _bgfx_sources "${_bgfx_src}/renderer_${_renderer}.cpp" _at)
    if(_at EQUAL -1)
        message(FATAL_ERROR "bgfx target has no ${_bgfx_src}/renderer_${_renderer}.cpp; it cannot be patched.")
    endif()
    list(REMOVE_AT _bgfx_sources ${_at})
    list(APPEND _bgfx_sources "${_file}")
endforeach()
set_target_properties(bgfx PROPERTIES SOURCES "${_bgfx_sources}")
target_include_directories(bgfx PRIVATE "${_bgfx_src}")
# A picture's uniforms: the buffer grew by one megabyte at a time and was copied whole each time, dozens of times over in the
# first picture of a wide view.
target_compile_definitions(bgfx PRIVATE BGFX_CONFIG_UNIFORM_BUFFER_RESIZE_INCREMENT_SIZE=33554432)

if(OPENTS_EXPERIMENTAL_CLANG_CL AND CMAKE_SIZEOF_VOID_P EQUAL 4)
    # bx treats Clang with the MSVC CRT like a non-x86 compiler and erases
    # __stdcall. Restore it before Windows declarations are parsed.
    foreach(target bx bimg bgfx)
        target_compile_options(${target} PRIVATE
            "$<$<COMPILE_LANGUAGE:CXX>:/FI${PROJECT_SOURCE_DIR}/thirdparty/bx-clang-compat.h>"
        )
    endforeach()

    # The ASTC encoder selects a 64-bit popcount intrinsic when SSE4.2 is enabled,
    # but that intrinsic is unavailable for the Win32 target. Its SSE2 path is portable.
    target_compile_definitions(bimg PRIVATE ASTCENC_POPCNT=0 ASTCENC_SSE=20)
endif()

#
# ---------------------------------------------------------
# LZO (LZO1X compression for saves, maps, and network blocks)
# ---------------------------------------------------------
#
# A vendored copy rather than a submodule; docs/BUILDING.md records why. It holds the three
# LZO1X-1 sources the engine calls and every header they reach.
#
# The library is built here rather than through its own CMakeLists.txt, which asks for
# compatibility with CMake 3.0 and is refused outright by CMake 4, and which also builds
# the test drivers and install rules that the engine does not ship.
file(GLOB LZO_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/lzo/src/*.c")
add_library(lzo STATIC ${LZO_SOURCES})

# LZO reads a generated config.h only when LZO_HAVE_CONFIG_H is defined, and probes the
# target with its own preprocessor tests otherwise. Leaving it undefined keeps the
# vendored tree free of a configure step.
target_include_directories(lzo
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/lzo/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/lzo/src"
)

#
# ---------------------------------------------------------
# Monocypher (keys and encryption of direct links between players)
# ---------------------------------------------------------
#
# Release 4.0.3, without its optional files.
add_library(monocypher STATIC "${CMAKE_CURRENT_SOURCE_DIR}/monocypher/monocypher.c")
target_include_directories(monocypher PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/monocypher")

#
# ---------------------------------------------------------
# libsecp256k1 (signatures of the notes on public servers)
# ---------------------------------------------------------
#
# Release 0.8.0, only the files that the x64 build of the extrakeys and schnorrsig modules reaches.
add_library(secp256k1 STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/secp256k1/src/secp256k1.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/secp256k1/src/precomputed_ecmult.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/secp256k1/src/precomputed_ecmult_gen.c"
)
target_include_directories(secp256k1 SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/secp256k1/include")
target_compile_definitions(secp256k1
    PUBLIC SECP256K1_STATIC
    PRIVATE ENABLE_MODULE_EXTRAKEYS=1 ENABLE_MODULE_SCHNORRSIG=1 ECMULT_WINDOW_SIZE=8 USE_FORCE_WIDEMUL_INT128_STRUCT=1
)
target_compile_options(secp256k1 PRIVATE /wd4146 /wd4244 /wd4267)

#
# ---------------------------------------------------------
# miniupnpc (reading what UPnP routers say about themselves)
# ---------------------------------------------------------
#
# Release 2.3.5, only its XML readers; code/p2pportclient.cpp does the talking.
add_library(miniupnpc STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/miniupnpc/igd_desc_parse.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/miniupnpc/minixml.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/miniupnpc/upnpreplyparse.c"
)
target_include_directories(miniupnpc SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/miniupnpc")
target_compile_definitions(miniupnpc PRIVATE _CRT_SECURE_NO_WARNINGS)

#
# ---------------------------------------------------------
# Zstandard (lossless compression for 3D meshes, TC32 sprites, HDG ground sheets, and cameos)
# ---------------------------------------------------------
#
# Release 1.5.7 (BSD-3-Clause), pure C sources with assembly disabled so MSVC Debug and
# Release build without external assemblers.
file(GLOB ZSTD_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/zstd/common/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/zstd/decompress/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/zstd/compress/*.c"
)
add_library(zstd STATIC ${ZSTD_SOURCES})
target_include_directories(zstd SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/zstd")
target_include_directories(zstd PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/zstd/common"
    "${CMAKE_CURRENT_SOURCE_DIR}/zstd/decompress"
    "${CMAKE_CURRENT_SOURCE_DIR}/zstd/compress"
)
target_compile_definitions(zstd PRIVATE ZSTD_DISABLE_ASM=1 _CRT_SECURE_NO_WARNINGS)
if(MSVC)
    target_compile_options(zstd PRIVATE /wd4100 /wd4127 /wd4244 /wd4267 /wd4324 /wd4334)
endif()
