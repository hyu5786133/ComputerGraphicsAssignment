// stb_image is a single header library: exactly one translation unit has to
// define STB_IMAGE_IMPLEMENTATION, which is what this file is for (slide 99).
#define STB_IMAGE_IMPLEMENTATION

#pragma warning(push)
#pragma warning(disable : 4244)	// conversion warnings from the library itself
#pragma warning(disable : 4456)
#pragma warning(disable : 4457)
#pragma warning(disable : 4459)
#pragma warning(disable : 4701)
#pragma warning(disable : 4703)

#include "stb_image.h"

#pragma warning(pop)
