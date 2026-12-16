// Checks which depth-shape bytes a drawn row is offered when the depth shape covers only part
// of the drawn shape: covered pixels read the depth shape, the rest read zero, and nothing
// outside the depth shape is touched. It reads no game data.

#include "depthrow.h"

#include <cstdio>
#include <vector>

namespace {

int const ZSHAPE_W = 4;
int const ZSHAPE_H = 3;
int const STRIDE = 6;		// Wider than the shape, as a surface's stride may be.

int Failures = 0;

void Check(bool condition, char const * what)
{
	if (!condition) {
		std::printf("FAILED: %s\n", what);
		Failures++;
	}
}


// Depth-shape byte at (x, y) is 10 * (y + 1) + x + 1; the padding of each row is 99.
std::vector<char> Numbered_Z_Shape()
{
	std::vector<char> data(STRIDE * ZSHAPE_H, 99);
	for (int y = 0; y < ZSHAPE_H; y++) {
		for (int x = 0; x < ZSHAPE_W; x++) {
			data[y * STRIDE + x] = (char)(10 * (y + 1) + x + 1);
		}
	}
	return(data);
}


std::vector<char> Row(std::vector<char> const & shape, int x, int y, int width, bool * direct = nullptr)
{
	std::vector<char> scratch;
	char const * row = Depth_Shape_Row(shape.data(), STRIDE, ZSHAPE_W, ZSHAPE_H, x, y, width, scratch);
	if (direct != nullptr) {
		*direct = (row != scratch.data());
	}
	return(std::vector<char>(row, row + width));
}

}	// namespace


int main(void)
{
	std::vector<char> const shape = Numbered_Z_Shape();
	bool direct = false;

	Check(Row(shape, 1, 0, 2, &direct) == std::vector<char>{12, 13} && direct, "a row inside the shape is read in place");
	Check(Row(shape, 0, 2, 4, &direct) == std::vector<char>{31, 32, 33, 34} && direct, "the last whole row is read in place");

	Check(Row(shape, -2, 0, 6, &direct) == std::vector<char>{0, 0, 11, 12, 13, 14} && !direct, "pixels left of the shape read zero");
	Check(Row(shape, 2, 1, 5) == std::vector<char>{23, 24, 0, 0, 0}, "pixels right of the shape read zero, not the row's padding");
	Check(Row(shape, -3, 1, 9) == std::vector<char>{0, 0, 0, 21, 22, 23, 24, 0, 0}, "a row wider than the shape reads zero on both sides");

	Check(Row(shape, 0, -1, 4, &direct) == std::vector<char>(4, 0) && !direct, "a row above the shape reads zero");
	Check(Row(shape, 0, ZSHAPE_H, 4) == std::vector<char>(4, 0), "a row below the shape reads zero");
	Check(Row(shape, ZSHAPE_W, 1, 3) == std::vector<char>(3, 0), "a row wholly right of the shape reads zero");
	Check(Row(shape, -5, 1, 3) == std::vector<char>(3, 0), "a row wholly left of the shape reads zero");

	if (Failures == 0) {
		std::printf("depthrow: all checks passed\n");
	}
	return(Failures == 0 ? 0 : 1);
}
