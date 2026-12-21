#include "always.h"

#include "pngsurface.h"

#include "bsurface.h"
#include "dsurface.h"
#include "imagefallback.h"
#include "wwfile.h"

#include <cstddef>
#include <vector>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#pragma warning(push, 0)
#include "../thirdparty/bgfx.cmake/bimg/3rdparty/stb/stb_image.h"
#pragma warning(pop)

Surface * Read_PNG_Surface(FileClass & file)
{
	if (!file.Is_Available()) {
		return(NULL);
	}

	int const file_size = file.Size();
	if (file_size <= 0 || !ImageFallback::Byte_Size_Valid(static_cast<std::size_t>(file_size))) {
		return(NULL);
	}

	if (!file.Open(FileClass::READ)) {
		return(NULL);
	}

	std::vector<unsigned char> bytes(static_cast<std::size_t>(file_size));
	int const got = file.Read(bytes.data(), file_size);
	file.Close();

	if (got != file_size || !ImageFallback::Has_Png_Signature(bytes.data(), bytes.size())) {
		return(NULL);
	}

	int width = 0;
	int height = 0;
	int channels = 0;
	unsigned char * rgba = stbi_load_from_memory(bytes.data(), file_size, &width, &height, &channels, 4);
	if (rgba == NULL) {
		return(NULL);
	}

	if (!ImageFallback::Dimensions_Valid(width, height)) {
		stbi_image_free(rgba);
		return(NULL);
	}

	BSurface * surface = new BSurface(width, height, 2);
	if (surface == NULL) {
		stbi_image_free(rgba);
		return(NULL);
	}

	unsigned char * dst = static_cast<unsigned char *>(surface->Lock());
	if (dst == NULL) {
		delete surface;
		stbi_image_free(rgba);
		return(NULL);
	}

	int const stride = surface->Stride();
	for (int y = 0; y < height; ++y) {
		unsigned short * row = reinterpret_cast<unsigned short *>(dst + static_cast<std::size_t>(y) * stride);
		unsigned char const * src = rgba + static_cast<std::size_t>(y) * static_cast<std::size_t>(width) * 4u;
		for (int x = 0; x < width; ++x) {
			row[x] = static_cast<unsigned short>(DSurface::Build_Hicolor_Pixel(src[x * 4], src[x * 4 + 1], src[x * 4 + 2]));
		}
	}

	surface->Unlock();
	stbi_image_free(rgba);
	return(surface);
}
