#pragma once

#include <cctype>
#include <cstddef>
#include <string>
#include <string_view>

// Pure PCX-to-PNG replacement classification, bounds validation, and fallback policy (#487).
namespace ImageFallback {

inline constexpr int MAX_IMAGE_DIM = 8192;
inline constexpr std::size_t MAX_PNG_BYTES = 64u * 1024u * 1024u;

enum class CallerKind {
	TitleScreen,
	ScoreScreen,
	MapPreview,
	MenuAnim,
	SurfaceCache16,
	SurfaceCacheIndexed,
	CampaignClickMap,
	WdtClickMap,
	WdtTerritoryMask
};

enum class DataContract {
	VisualPixelsOnly,
	PaletteOutputRequired,
	IndexedSemanticData
};

struct CallerPolicy {
	CallerKind Kind;
	DataContract Contract;
	bool AllowPngReplacement;
};

inline constexpr CallerPolicy Classify_Caller(CallerKind kind)
{
	switch (kind) {
		case CallerKind::TitleScreen:
			return(CallerPolicy{kind, DataContract::VisualPixelsOnly, true});
		case CallerKind::ScoreScreen:
			return(CallerPolicy{kind, DataContract::VisualPixelsOnly, true});
		case CallerKind::MapPreview:
			return(CallerPolicy{kind, DataContract::VisualPixelsOnly, true});
		case CallerKind::MenuAnim:
			return(CallerPolicy{kind, DataContract::VisualPixelsOnly, true});
		case CallerKind::SurfaceCache16:
			return(CallerPolicy{kind, DataContract::VisualPixelsOnly, true});
		case CallerKind::SurfaceCacheIndexed:
			return(CallerPolicy{kind, DataContract::PaletteOutputRequired, false});
		case CallerKind::CampaignClickMap:
			return(CallerPolicy{kind, DataContract::IndexedSemanticData, false});
		case CallerKind::WdtClickMap:
			return(CallerPolicy{kind, DataContract::IndexedSemanticData, false});
		case CallerKind::WdtTerritoryMask:
			return(CallerPolicy{kind, DataContract::IndexedSemanticData, false});
	}
	return(CallerPolicy{kind, DataContract::IndexedSemanticData, false});
}

inline bool Dimensions_Valid(int width, int height)
{
	return(width > 0 && height > 0 && width <= MAX_IMAGE_DIM && height <= MAX_IMAGE_DIM);
}

inline bool Byte_Size_Valid(std::size_t bytes)
{
	return(bytes >= 8u && bytes <= MAX_PNG_BYTES);
}

inline bool Has_Png_Signature(unsigned char const * data, std::size_t size)
{
	if (data == nullptr || size < 8u) {
		return(false);
	}
	static constexpr unsigned char SIG[8] = {0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au};
	for (std::size_t i = 0; i < 8u; ++i) {
		if (data[i] != SIG[i]) {
			return(false);
		}
	}
	return(true);
}

inline std::string Derive_Png_Name(std::string_view pcx_name)
{
	if (pcx_name.size() < 4u) {
		return(std::string());
	}
	std::string_view const tail = pcx_name.substr(pcx_name.size() - 4u);
	if (tail[0] != '.' ||
		std::tolower(static_cast<unsigned char>(tail[1])) != 'p' ||
		std::tolower(static_cast<unsigned char>(tail[2])) != 'c' ||
		std::tolower(static_cast<unsigned char>(tail[3])) != 'x') {
		return(std::string());
	}
	std::string out(pcx_name.substr(0, pcx_name.size() - 4u));
	out += ".png";
	return(out);
}

template<class LoadPngFn, class LoadPcxFn>
inline auto Resolve_Image(CallerKind kind, std::string_view requested_name, LoadPngFn && load_png, LoadPcxFn && load_pcx)
{
	CallerPolicy const policy = Classify_Caller(kind);
	if (policy.AllowPngReplacement) {
		std::string const png_name = Derive_Png_Name(requested_name);
		if (!png_name.empty()) {
			auto png_result = load_png(png_name);
			if (png_result) {
				return(png_result);
			}
		}
	}
	return(load_pcx(requested_name));
}

}
