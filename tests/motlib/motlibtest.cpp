/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The size rules of a voxel motion file and the name rule of an artwork file.

#include "always.h"

#include "motlib.h"
#include "artfile.h"
#include "wwfile.h"

#include "voxel.hh"

#include <algorithm>
#include <climits>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


class MemoryFile : public FileClass
{
	public:
		explicit MemoryFile(std::vector<char> bytes) : Bytes(std::move(bytes)), Position(0), Opened(false) {}

		char const * File_Name(void) const override { return("memory.hva"); }
		char const * Set_Name(char const * filename) override { return(filename); }
		int Create(void) override { return(0); }
		int Delete(void) override { return(0); }
		bool Is_Available(int) override { return(true); }
		bool Is_Open(void) const override { return(Opened); }
		int Open(char const *, int rights) override { return(Open(rights)); }

		int Open(int) override
		{
			Opened = true;
			Position = 0;
			return(1);
		}

		int Read(void * buffer, int size) override
		{
			int const count = std::max(0, std::min(size, Size() - Position));
			if (count > 0) {
				std::memcpy(buffer, Bytes.data() + Position, count);
				Position += count;
			}
			return(count);
		}

		int Seek(int pos, int dir) override
		{
			int const base = (dir == SEEK_SET) ? 0 : (dir == SEEK_END) ? Size() : Position;
			Position = std::max(0, std::min(base + pos, Size()));
			return(Position);
		}

		int Size(void) override { return(static_cast<int>(Bytes.size())); }
		int Write(void const *, int) override { return(0); }
		void Close(void) override { Opened = false; }
		void Error(int, int, char const *) override {}

	private:
		std::vector<char> Bytes;
		int Position;
		bool Opened;
};


std::size_t const MATRIX_BYTES = 12 * sizeof(float);


std::size_t Full_Length(int layers, int frames)
{
	return(sizeof(VoxelAnimFileHeaderStruct) + layers * (MAX_VOXEL_NAME_LENGTH + frames * MATRIX_BYTES));
}


// A file of the given length whose header states the given counts.
std::vector<char> Motion_File(int layers, int frames, std::size_t length)
{
	std::vector<char> bytes(length, 0);
	VoxelAnimFileHeaderStruct header = {};
	header.FrameCount = frames;
	header.LayerCount = layers;
	if (length > 0) {
		std::memcpy(bytes.data(), &header, std::min(length, sizeof(header)));
	}
	return(bytes);
}


// Each matrix carries its own layer and frame in its X translation.
std::vector<char> Numbered_File(int layers, int frames)
{
	std::vector<char> bytes = Motion_File(layers, frames, Full_Length(layers, frames));
	char * matrix = bytes.data() + sizeof(VoxelAnimFileHeaderStruct) + layers * MAX_VOXEL_NAME_LENGTH;
	for (int frame = 0; frame < frames; frame++) {
		for (int layer = 0; layer < layers; layer++) {
			float values[12] = {};
			values[3] = static_cast<float>(1 + layer + 10 * frame);
			std::memcpy(matrix, values, sizeof(values));
			matrix += sizeof(values);
		}
	}
	return(bytes);
}


bool Is_Unmoved(Matrix3D const & matrix)
{
	return(matrix[0].X == 1.0f && matrix[1].Y == 1.0f && matrix[2].Z == 1.0f && matrix[0].W == 0.0f && matrix[1].W == 0.0f && matrix[2].W == 0.0f);
}


bool Loads(std::vector<char> bytes)
{
	MemoryFile file(std::move(bytes));
	MotionLibrary library(file);
	return(!library.Load_Failed() && library.Get_Layer_Count() > 0 && library.Get_Frame_Count() > 0);
}


bool Refused(std::vector<char> bytes)
{
	MemoryFile file(std::move(bytes));
	MotionLibrary library(file);
	return(library.Load_Failed() && library.Get_Layer_Count() == 0 && library.Get_Frame_Count() == 0 && Is_Unmoved(library.Get_Layer_Matrix(0, 0)) && !file.Is_Open());
}

}


int main()
{
	{
		MemoryFile file(Numbered_File(2, 3));
		MotionLibrary library(file);
		Check(!library.Load_Failed() && library.Get_Layer_Count() == 2 && library.Get_Frame_Count() == 3, "a whole file loads with its counts");
		Check(library.Get_Layer_Matrix(1, 0)[0].W == 2.0f && library.Get_Layer_Matrix(0, 2)[0].W == 21.0f, "a matrix is found by layer and frame");
		Check(library.Get_Layer_Matrix(1, 4)[0].W == 12.0f, "frames repeat");
		Check(Is_Unmoved(library.Get_Layer_Matrix(2, 2)) && Is_Unmoved(library.Get_Layer_Matrix(7, 0)), "past the last matrix a layer is not moved");

		MemoryFile short_file(Motion_File(2, 3, Full_Length(2, 3) - 1));
		Check(!library.Read_File(short_file) && library.Get_Layer_Count() == 0 && Is_Unmoved(library.Get_Layer_Matrix(0, 0)), "a failed reload holds nothing");
	}

	Check(Loads(Motion_File(1, 1, Full_Length(1, 1))), "one layer and one frame is enough");
	Check(Loads(Motion_File(2, 3, Full_Length(2, 3) + 5)), "bytes past the last matrix are allowed");
	Check(Refused(Motion_File(2, 3, Full_Length(2, 3) - 1)), "a file one byte short is refused");
	Check(Refused(Motion_File(0, 1, Full_Length(1, 1))) && Refused(Motion_File(1, 0, Full_Length(1, 1))), "a count of zero is refused");
	Check(Refused(Motion_File(-1, 1, Full_Length(1, 1))) && Refused(Motion_File(1, -1, Full_Length(1, 1))), "a negative count is refused");
	Check(Refused(Motion_File(INT_MAX, INT_MAX, Full_Length(1, 1))), "the largest counts are refused");
	Check(Refused(Motion_File(1, 1, sizeof(VoxelAnimFileHeaderStruct) - 1)) && Refused(std::vector<char>()), "an incomplete header is refused");

	char const * const bare = "name.shp";
	Check(ArtFileClass::Art_Name(bare) == bare, "a bare artwork name is kept");
	Check(*ArtFileClass::Art_Name("folder\\name.shp") == '\0' && *ArtFileClass::Art_Name("folder/name.shp") == '\0', "an artwork name with a folder names no file");
	Check(*ArtFileClass::Art_Name("c:name.shp") == '\0' && *ArtFileClass::Art_Name(nullptr) == '\0', "a drive or no name at all names no file");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
