/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "imagefile.h"

#include <windows.h>
#include <wincodec.h>
#include <propidl.h>

#include <string>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

namespace {

template<typename T> void Release(T *& object)
{
	if (object != nullptr) {
		object->Release();
		object = nullptr;
	}
}


static LONG volatile s_factory_tls_slot = -1;
static LONG volatile s_com_tls_slot = -1;

LONG Ensure_Tls_Slot(LONG volatile & slot_storage)
{
	LONG slot = slot_storage;
	if (slot < 0) {
		DWORD const created = TlsAlloc();
		if (created != TLS_OUT_OF_INDEXES) {
			LONG const prev = InterlockedCompareExchange(&slot_storage, (LONG)created, -1);
			if (prev >= 0) {
				TlsFree(created);
				slot = prev;
			} else {
				slot = (LONG)created;
			}
		}
	}
	return(slot);
}


IWICImagingFactory * Make_Factory(bool & uninit)
{
	LONG const factory_slot = Ensure_Tls_Slot(s_factory_tls_slot);
	LONG const com_slot = Ensure_Tls_Slot(s_com_tls_slot);
	uninit = false;
	IWICImagingFactory * cached = (factory_slot >= 0) ? (IWICImagingFactory *)TlsGetValue((DWORD)factory_slot) : nullptr;
	if (cached != nullptr) {
		cached->AddRef();
		return(cached);
	}
	HRESULT const hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
	if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) {
		return(nullptr);
	}
	bool const com_initialized = SUCCEEDED(hr);
	if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&cached)))) {
		if (com_initialized) {
			CoUninitialize();
		}
		return(nullptr);
	}
	if (factory_slot >= 0 && com_slot >= 0) {
		TlsSetValue((DWORD)factory_slot, cached);
		TlsSetValue((DWORD)com_slot, reinterpret_cast<LPVOID>(static_cast<uintptr_t>(com_initialized ? 1u : 0u)));
		cached->AddRef();
	} else {
		uninit = com_initialized;
	}
	return(cached);
}


std::wstring Wide(char const * text)
{
	int count = MultiByteToWideChar(CP_ACP, 0, text, -1, NULL, 0);
	std::wstring wide(count > 0 ? count : 1, L'\0');
	if (count > 0) MultiByteToWideChar(CP_ACP, 0, text, -1, &wide[0], count);
	return(wide);
}


bool Write_Encoded_Image(char const * path, GUID const & container, int width, int height, uint8_t const * bgr, int stride, int quality, bool set_quality)
{
	if (path == nullptr || bgr == nullptr || width <= 0 || height <= 0 || stride < width * 3) return(false);
	if (static_cast<uint64_t>(stride) * static_cast<uint64_t>(height) > 0xFFFFFFFFull) return(false);

	bool uninit = false;
	IWICImagingFactory * factory = Make_Factory(uninit);
	IWICBitmapEncoder * encoder = nullptr;
	IWICStream * stream = nullptr;
	IWICBitmapFrameEncode * frame = nullptr;
	IPropertyBag2 * props = nullptr;
	bool ok = false;
	bool opened = false;

	if (factory != nullptr
		&& SUCCEEDED(factory->CreateStream(&stream))
		&& (opened = SUCCEEDED(stream->InitializeFromFilename(Wide(path).c_str(), GENERIC_WRITE)))
		&& SUCCEEDED(factory->CreateEncoder(container, NULL, &encoder))
		&& SUCCEEDED(encoder->Initialize(stream, WICBitmapEncoderNoCache))
		&& SUCCEEDED(encoder->CreateNewFrame(&frame, &props))) {

		if (set_quality && props != nullptr) {
			PROPBAG2 option = {};
			wchar_t name[] = L"ImageQuality";
			option.pstrName = name;
			VARIANT value;
			VariantInit(&value);
			value.vt = VT_R4;
			value.fltVal = (float)quality / 100.0f;
			props->Write(1, &option, &value);
		}

		WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
		ok = SUCCEEDED(frame->Initialize(props))
			&& SUCCEEDED(frame->SetSize((UINT)width, (UINT)height))
			&& SUCCEEDED(frame->SetPixelFormat(&format))
			&& IsEqualGUID(format, GUID_WICPixelFormat24bppBGR)
			&& SUCCEEDED(frame->WritePixels((UINT)height, (UINT)stride, (UINT)((uint64_t)stride * (uint64_t)height), const_cast<BYTE *>(bgr)))
			&& SUCCEEDED(frame->Commit())
			&& SUCCEEDED(encoder->Commit());
	}

	Release(props);
	Release(frame);
	Release(encoder);
	Release(stream);
	Release(factory);
	if (uninit) CoUninitialize();
	if (opened && !ok) DeleteFileA(path);
	return(ok);
}

bool Decode_Decoder(IWICImagingFactory * factory, IWICBitmapDecoder * decoder, std::vector<uint32_t> & pixels, int & width, int & height)
{
	if (factory == nullptr || decoder == nullptr) return(false);

	IWICBitmapFrameDecode * frame = nullptr;
	IWICFormatConverter * converter = nullptr;
	bool ok = false;

	if (SUCCEEDED(decoder->GetFrame(0, &frame))
		&& SUCCEEDED(factory->CreateFormatConverter(&converter))
		&& SUCCEEDED(converter->Initialize(frame, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, NULL, 0.0, WICBitmapPaletteTypeCustom))) {

		UINT w = 0, h = 0;
		converter->GetSize(&w, &h);
		if (w > 0 && h > 0 && w <= 8192 && h <= 8192) {
			pixels.assign((size_t)w * h, 0xFF000000u);
			if (SUCCEEDED(converter->CopyPixels(NULL, w * 4, (UINT)(pixels.size() * 4), (BYTE *)pixels.data()))) {
				width = (int)w;
				height = (int)h;
				ok = true;
			}
		}
	}

	Release(converter);
	Release(frame);
	return(ok);
}

}


bool Image_Write_Jpeg(char const * path, int width, int height, uint8_t const * bgr, int stride, int quality)
{
	return(Write_Encoded_Image(path, GUID_ContainerFormatJpeg, width, height, bgr, stride, quality, true));
}


bool Image_Write_Png(char const * path, int width, int height, uint8_t const * bgr, int stride)
{
	return(Write_Encoded_Image(path, GUID_ContainerFormatPng, width, height, bgr, stride, 0, false));
}


bool Image_Read(char const * path, std::vector<uint32_t> & pixels, int & width, int & height)
{
	if (path == nullptr) return(false);

	bool uninit = false;
	IWICImagingFactory * factory = Make_Factory(uninit);
	IWICBitmapDecoder * decoder = nullptr;
	bool ok = false;

	if (factory != nullptr
		&& SUCCEEDED(factory->CreateDecoderFromFilename(Wide(path).c_str(), NULL, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder))) {
		ok = Decode_Decoder(factory, decoder, pixels, width, height);
	}

	Release(decoder);
	Release(factory);
	if (uninit) CoUninitialize();
	return(ok);
}


bool Image_Read_Memory(uint8_t const * data, size_t size, std::vector<uint32_t> & pixels, int & width, int & height)
{
	if (data == nullptr || size == 0 || size > 0x7FFFFFFFull) return(false);

	bool uninit = false;
	IWICImagingFactory * factory = Make_Factory(uninit);
	IWICStream * stream = nullptr;
	IWICBitmapDecoder * decoder = nullptr;
	bool ok = false;

	if (factory != nullptr
		&& SUCCEEDED(factory->CreateStream(&stream))
		&& SUCCEEDED(stream->InitializeFromMemory(const_cast<BYTE *>(data), (DWORD)size))
		&& SUCCEEDED(factory->CreateDecoderFromStream(stream, NULL, WICDecodeMetadataCacheOnDemand, &decoder))) {
		ok = Decode_Decoder(factory, decoder, pixels, width, height);
	}

	Release(decoder);
	Release(stream);
	Release(factory);
	if (uninit) CoUninitialize();
	return(ok);
}


ScreenCapLogic::Timestamp Image_Current_Local_Timestamp(void)
{
	SYSTEMTIME st = {};
	GetLocalTime(&st);
	return {
		static_cast<int>(st.wYear),
		static_cast<int>(st.wMonth),
		static_cast<int>(st.wDay),
		static_cast<int>(st.wHour),
		static_cast<int>(st.wMinute),
		static_cast<int>(st.wSecond)
	};
}


void Image_Shutdown_Thread(void)
{
	LONG const factory_slot = s_factory_tls_slot;
	LONG const com_slot = s_com_tls_slot;
	if (factory_slot >= 0) {
		IWICImagingFactory * cached = (IWICImagingFactory *)TlsGetValue((DWORD)factory_slot);
		if (cached != nullptr) {
			TlsSetValue((DWORD)factory_slot, nullptr);
			cached->Release();
		}
	}
	if (com_slot >= 0) {
		uintptr_t const com_initialized = reinterpret_cast<uintptr_t>(TlsGetValue((DWORD)com_slot));
		if (com_initialized != 0) {
			TlsSetValue((DWORD)com_slot, nullptr);
			CoUninitialize();
		}
	}
}
