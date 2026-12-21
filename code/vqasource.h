#pragma once

namespace VqaSource {

inline long Open_Result(bool opened)
{
	return opened ? 0L : 1L;
}

inline long Read_Result(long bytes_read, long requested)
{
	return (requested >= 0 && bytes_read == requested) ? 0L : 1L;
}

inline long Seek_Result(int new_position)
{
	return (new_position >= 0) ? 0L : 1L;
}

inline bool Should_Close_On_Failed_Open(bool is_open)
{
	return is_open;
}

}
