/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d12.h>

#include "psoahead.h"
#include "bgfxhooks.h"
#include "bgpolicy.h"
#include "cputopo.h"
#include "dbgprint.h"
#include "psocache.h"
#include "psoseed.h"
#include "recordpack.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>


namespace {

constexpr uint32_t RECIPE_KIND = 0x31504552u;	// 'REP1'; another number whenever Recipe changes.
constexpr uint32_t RECIPES_MAX = 2048;
constexpr unsigned ELEMENTS_MAX = 40;

struct Element
{
	char Name[16];
	UINT Index;
	DXGI_FORMAT Format;
	UINT Slot;
	UINT Offset;
	D3D12_INPUT_CLASSIFICATION Class;
	UINT StepRate;
};

// All of a pipeline but its shaders' code. Pixel 0 stands for none; a compute pipeline has only the vertex field.
struct Recipe
{
	uint32_t Id;
	uint32_t Vertex;
	uint32_t Pixel;
	uint32_t Compute;
	uint32_t Unused;		// Sessions since it was last asked for.
	D3D12_BLEND_DESC Blend;
	UINT SampleMask;
	D3D12_RASTERIZER_DESC Raster;
	D3D12_DEPTH_STENCIL_DESC Depth;
	D3D12_PRIMITIVE_TOPOLOGY_TYPE Topology;
	UINT Targets;
	DXGI_FORMAT TargetFormats[8];
	DXGI_FORMAT DepthFormat;
	DXGI_SAMPLE_DESC Samples;
	UINT Elements;
	Element Layout[ELEMENTS_MAX];
};

enum class Stage : uint8_t { Waiting, Queued, Running, Ready, Left };

struct Pipeline
{
	Recipe How;
	Stage At = Stage::Waiting;
	ID3D12PipelineState * Made = nullptr;
	HANDLE Worker = nullptr;
	bool Boosted = false;
};

std::mutex _Mutex;
std::condition_variable _Work;
std::condition_variable _Done;
std::vector<std::thread> _Threads;
std::unordered_map<uint32_t, Pipeline> _Pipelines;		// Never erased from while the threads run, so a pointer to one stays good.
std::unordered_map<uint32_t, std::vector<uint8_t>> _Shaders;
std::deque<uint32_t> _Queue;
ID3D12Device * _Device = nullptr;
ID3D12RootSignature * _Graphics = nullptr;
ID3D12RootSignature * _Compute = nullptr;
PsoDiskCache * _Cache = nullptr;
std::string _File;
unsigned _Running = 0;
unsigned _Asleep = 0;			// Threads that wait in Take_Pipeline.
unsigned _Built = 0;
unsigned _Late = 0;
bool _Open = false;
bool _Learned = false;


void Queue_If_Whole(uint32_t id, Pipeline & pipeline)
{
	if (pipeline.At == Stage::Waiting && _Shaders.contains(pipeline.How.Vertex) && (pipeline.How.Pixel == 0 || _Shaders.contains(pipeline.How.Pixel))) {
		pipeline.At = Stage::Queued;
		_Queue.push_back(id);
		_Work.notify_one();
	}
}


void Add_Recipes(uint8_t const * data, size_t size)
{
	for (Recipe & recipe : RecordPack::Unpack<Recipe>(RECIPE_KIND, data, size, RECIPES_MAX)) {
		if (recipe.Elements > ELEMENTS_MAX || recipe.Targets > 8) {
			continue;
		}
		for (Element & element : recipe.Layout) {
			element.Name[sizeof(element.Name) - 1] = 0;
		}
		recipe.Unused++;
		_Pipelines.try_emplace(recipe.Id, Pipeline{recipe});
	}
}


// Without the lock. The disk cache holds the driver's own form of a pipeline made before, which takes a fraction of the time.
ID3D12PipelineState * Make(Recipe const & how, std::vector<uint8_t> const & vertex, std::vector<uint8_t> const * pixel)
{
	std::vector<uint8_t> blob(_Cache->Read_Size(how.Id));
	if (!blob.empty() && !_Cache->Read(how.Id, blob.data(), (uint32_t)blob.size())) {
		blob.clear();
	}

	ID3D12PipelineState * made = nullptr;
	for (int pass = blob.empty() ? 1 : 0; pass < 2 && made == nullptr; pass++) {
		D3D12_CACHED_PIPELINE_STATE const kept = pass == 0 ? D3D12_CACHED_PIPELINE_STATE{blob.data(), blob.size()} : D3D12_CACHED_PIPELINE_STATE{};
		if (how.Compute != 0) {
			D3D12_COMPUTE_PIPELINE_STATE_DESC desc = {};
			desc.pRootSignature = _Compute;
			desc.CS = {vertex.data(), vertex.size()};
			desc.NodeMask = 1;
			desc.CachedPSO = kept;
			if (FAILED(_Device->CreateComputePipelineState(&desc, IID_PPV_ARGS(&made)))) {
				made = nullptr;
			}
		} else {
			D3D12_INPUT_ELEMENT_DESC layout[ELEMENTS_MAX];
			for (UINT i = 0; i < how.Elements; i++) {
				Element const & e = how.Layout[i];
				layout[i] = {e.Name, e.Index, e.Format, e.Slot, e.Offset, e.Class, e.StepRate};
			}
			D3D12_GRAPHICS_PIPELINE_STATE_DESC desc = {};
			desc.pRootSignature = _Graphics;
			desc.VS = {vertex.data(), vertex.size()};
			if (pixel != nullptr) {
				desc.PS = {pixel->data(), pixel->size()};
			}
			desc.BlendState = how.Blend;
			desc.SampleMask = how.SampleMask;
			desc.RasterizerState = how.Raster;
			desc.DepthStencilState = how.Depth;
			desc.InputLayout = {how.Elements != 0 ? layout : nullptr, how.Elements};
			desc.PrimitiveTopologyType = how.Topology;
			desc.NumRenderTargets = how.Targets;
			std::copy_n(how.TargetFormats, 8, desc.RTVFormats);
			desc.DSVFormat = how.DepthFormat;
			desc.SampleDesc = how.Samples;
			desc.CachedPSO = kept;
			if (FAILED(_Device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&made)))) {
				made = nullptr;
			}
		}
		if (made != nullptr && pass == 1) {
			ID3DBlob * fresh = nullptr;
			if (SUCCEEDED(made->GetCachedBlob(&fresh))) {
				_Cache->Write(how.Id, fresh->GetBufferPointer(), (uint32_t)fresh->GetBufferSize());
				fresh->Release();
			}
		}
	}
	return(made);
}


void Work_Loop(void)
{
	// Never apply EcoQoS to PsoAhead: RenderThread can block in Take_Pipeline waiting for an active compile.
	BgThread::Configure_Worker(L"Pipelines ahead", false);
	HANDLE my_handle = nullptr;
	DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &my_handle,
		THREAD_SET_INFORMATION | THREAD_QUERY_INFORMATION, FALSE, 0);
	std::unique_lock lock(_Mutex);
	while (true) {
		_Work.wait(lock, [] { return(!_Open || !_Queue.empty()); });
		if (!_Open) {
			break;
		}
		uint32_t const id = _Queue.front();
		_Queue.pop_front();
		Pipeline & pipeline = _Pipelines.at(id);
		if (pipeline.At == Stage::Queued) {
			pipeline.At = Stage::Running;
			pipeline.Worker = my_handle;
			pipeline.Boosted = false;
			_Running++;
			// Shaders are only ever added, and the map keeps its elements where they are.
			std::vector<uint8_t> const & vertex = _Shaders.at(pipeline.How.Vertex);
			std::vector<uint8_t> const * const pixel = pipeline.How.Pixel != 0 ? &_Shaders.at(pipeline.How.Pixel) : nullptr;
			lock.unlock();
			ID3D12PipelineState * const made = Make(pipeline.How, vertex, pixel);
			lock.lock();
			pipeline.Made = made;
			pipeline.At = made != nullptr ? Stage::Ready : Stage::Left;
			pipeline.Worker = nullptr;
			bool const was_boosted = pipeline.Boosted;
			pipeline.Boosted = false;
			_Running--;
			_Built++;
			if (was_boosted) {
				SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
			}
		}
		_Done.notify_all();
	}
	lock.unlock();
	if (my_handle != nullptr) {
		CloseHandle(my_handle);
	}
}


// Keeps what the threads use without the lock: after a lost device the renderer lets go of its own before Stop.
template <typename T>
void Hold(T * & held, T * given)
{
	if (held == given) {
		return;
	}
	if (given != nullptr) {
		given->AddRef();
	}
	if (held != nullptr) {
		held->Release();
	}
	held = given;
}


void Shader_Made(ID3D12Device * device, ID3D12RootSignature * graphics, ID3D12RootSignature * compute, uint32_t hash, void const * code, uint32_t size)
{
	if (hash == 0 || code == nullptr || size == 0) {
		return;
	}
	std::lock_guard const lock(_Mutex);
	Hold(_Device, device);
	Hold(_Graphics, graphics);
	Hold(_Compute, compute);
	uint8_t const * const bytes = static_cast<uint8_t const *>(code);
	if (!_Shaders.try_emplace(hash, bytes, bytes + size).second || !_Open) {
		return;
	}
	for (auto & [id, pipeline] : _Pipelines) {
		if (pipeline.How.Vertex == hash || pipeline.How.Pixel == hash) {
			Queue_If_Whole(id, pipeline);
		}
	}
}


bool Describe(Recipe & recipe, uint32_t id, D3D12_GRAPHICS_PIPELINE_STATE_DESC const * desc, uint32_t vertex, uint32_t pixel)
{
	// Zeroed as bytes, so the gaps between the fields pack the same each time.
	std::memset(static_cast<void *>(&recipe), 0, sizeof(recipe));
	recipe.Id = id;
	recipe.Vertex = vertex;
	if (desc == nullptr) {
		recipe.Compute = 1;
		return(true);
	}
	if (desc->InputLayout.NumElements > ELEMENTS_MAX || (pixel == 0 && desc->PS.pShaderBytecode != nullptr)) {
		return(false);
	}
	recipe.Pixel = pixel;
	recipe.Blend = desc->BlendState;
	recipe.SampleMask = desc->SampleMask;
	recipe.Raster = desc->RasterizerState;
	recipe.Depth = desc->DepthStencilState;
	recipe.Topology = desc->PrimitiveTopologyType;
	recipe.Targets = desc->NumRenderTargets;
	std::copy_n(desc->RTVFormats, 8, recipe.TargetFormats);
	recipe.DepthFormat = desc->DSVFormat;
	recipe.Samples = desc->SampleDesc;
	recipe.Elements = desc->InputLayout.NumElements;
	for (UINT i = 0; i < recipe.Elements; i++) {
		D3D12_INPUT_ELEMENT_DESC const & e = desc->InputLayout.pInputElementDescs[i];
		if (std::strlen(e.SemanticName) >= sizeof(Element::Name)) {
			return(false);
		}
		Element & to = recipe.Layout[i];
		std::snprintf(to.Name, sizeof(to.Name), "%s", e.SemanticName);
		to.Index = e.SemanticIndex;
		to.Format = e.Format;
		to.Slot = e.InputSlot;
		to.Offset = e.AlignedByteOffset;
		to.Class = e.InputSlotClass;
		to.StepRate = e.InstanceDataStepRate;
	}
	return(true);
}


// The finished pipeline, or null for the renderer to make it itself.
ID3D12PipelineState * Take_Pipeline(uint32_t id, D3D12_GRAPHICS_PIPELINE_STATE_DESC const * desc, uint32_t vertex, uint32_t pixel)
{
	std::unique_lock lock(_Mutex);
	if (!_Open) {
		return(nullptr);
	}
	auto const at = _Pipelines.find(id);
	if (at == _Pipelines.end()) {
		Recipe recipe;
		if (_Pipelines.size() < RECIPES_MAX && Describe(recipe, id, desc, vertex, pixel)) {
			_Pipelines.try_emplace(id, Pipeline{recipe, Stage::Left});
			_Learned = true;
		}
		_Late++;
		return(nullptr);
	}
	Pipeline & pipeline = at->second;
	_Learned |= pipeline.How.Unused != 0;
	pipeline.How.Unused = 0;
	if (pipeline.At == Stage::Running && pipeline.Worker != nullptr && !pipeline.Boosted) {
		pipeline.Boosted = true;
		SetThreadPriority(pipeline.Worker, THREAD_PRIORITY_NORMAL);
	}
	_Asleep++;
	_Done.wait(lock, [&pipeline] { return(pipeline.At != Stage::Running); });
	if (--_Asleep == 0) {
		_Done.notify_all();
	}
	if (pipeline.At == Stage::Ready && pipeline.Made != nullptr) {
		pipeline.Made->AddRef();
		return(pipeline.Made);
	}
	pipeline.At = Stage::Left;
	_Late++;
	return(nullptr);
}


void Write_List(void)
{
	std::vector<Recipe> recipes;
	for (auto const & [id, pipeline] : _Pipelines) {
		recipes.push_back(pipeline.How);
	}
	// Of too many, the ones not asked for in the longest time go. Alike ones side by side pack best.
	std::sort(recipes.begin(), recipes.end(), [](Recipe const & a, Recipe const & b) { return(a.Unused != b.Unused ? a.Unused < b.Unused : a.Id < b.Id); });
	recipes.resize(std::min<size_t>(recipes.size(), RECIPES_MAX / 2));
	std::sort(recipes.begin(), recipes.end(), [](Recipe const & a, Recipe const & b) { return(a.Vertex != b.Vertex ? a.Vertex < b.Vertex : a.Id < b.Id); });
	std::vector<uint8_t> const packed = RecordPack::Pack(RECIPE_KIND, recipes);

	std::string const fresh = _File + ".new";
	FILE * const file = std::fopen(fresh.c_str(), "wb");
	if (file == nullptr) {
		return;
	}
	bool const whole = std::fwrite(packed.data(), 1, packed.size(), file) == packed.size();
	if (std::fclose(file) == 0 && whole) {
		MoveFileExA(fresh.c_str(), _File.c_str(), MOVEFILE_REPLACE_EXISTING);
	} else {
		DeleteFileA(fresh.c_str());
	}
}


void Read_List(void)
{
	FILE * const file = std::fopen(_File.c_str(), "rb");
	if (file == nullptr) {
		return;
	}
	std::vector<uint8_t> packed(sizeof(Recipe) * (RECIPES_MAX / 2));
	packed.resize(std::fread(packed.data(), 1, packed.size(), file));
	std::fclose(file);
	Add_Recipes(packed.data(), packed.size());
}

} // namespace


void PsoAhead::Attach(void)
{
	g_bgfxHooks.Shader_Made = Shader_Made;
	g_bgfxHooks.Take_Pipeline = Take_Pipeline;
}


void PsoAhead::Start(PsoDiskCache & cache, std::string const & folder)
{
	std::lock_guard const lock(_Mutex);
	if (_Open || !cache.Is_Initialized()) {
		return;
	}
	_Cache = &cache;
	_File = folder + "\\pipelines.lst";
	_Pipelines.clear();
	_Learned = false;
	_Built = 0;
	_Late = 0;
	_Open = true;
	Read_List();
	Add_Recipes(PSO_SEED, sizeof(PSO_SEED));
	for (auto & [id, pipeline] : _Pipelines) {
		Queue_If_Whole(id, pipeline);
	}
	unsigned const threads = static_cast<unsigned>(std::max(1, CpuTopo::Current().PsoAheadWorkers));
	for (unsigned i = 0; i < threads; i++) {
		_Threads.emplace_back(Work_Loop);
	}
	DebugString("Renderer: %u pipelines known, %u threads make them ahead\n", (unsigned)_Pipelines.size(), threads);
}


void PsoAhead::Stop(void)
{
	{
		std::lock_guard const lock(_Mutex);
		if (_Open && _Learned) {
			Write_List();
		}
		if (_Open) {
			DebugString("Renderer: %u pipelines made ahead, %u by the picture that needed them\n", _Built, _Late);
		}
		_Open = false;
	}
	_Work.notify_all();
	_Done.notify_all();
	for (std::thread & thread : _Threads) {
		thread.join();
	}
	_Threads.clear();

	std::unique_lock lock(_Mutex);
	_Done.wait(lock, [] { return(_Asleep == 0); });
	for (auto & [id, pipeline] : _Pipelines) {
		if (pipeline.Made != nullptr) {
			pipeline.Made->Release();
		}
	}
	_Pipelines.clear();
	_Queue.clear();
	_Shaders.clear();
	Hold<ID3D12Device>(_Device, nullptr);
	Hold<ID3D12RootSignature>(_Graphics, nullptr);
	Hold<ID3D12RootSignature>(_Compute, nullptr);
}


void PsoAhead::Finish(int most_ms)
{
	std::unique_lock lock(_Mutex);
	_Done.wait_for(lock, std::chrono::milliseconds(most_ms), [] { return(!_Open || (_Queue.empty() && _Running == 0)); });
}
