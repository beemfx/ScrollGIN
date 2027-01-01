// (c) Beem Media. All rights reserved.

#ifndef __IMG_LIB_TYPES_H__
#define __IMG_LIB_TYPES_H__

#include <stddef.h>

typedef unsigned char img_byte;
typedef unsigned short img_word;
typedef signed short img_short;
typedef unsigned long img_dword;
typedef signed long img_long;
typedef int img_bool;
typedef unsigned int img_uint;
typedef signed int img_int;
typedef void img_void;
typedef char img_char;
typedef wchar_t img_wchar;

// The values of an img_bool.
enum {
	IMG_FALSE = 0,
	IMG_TRUE = 1,
};

// The calling convention of the public functions and the function types. On
// Windows it is fixed, so that a caller built with another default convention
// still matches the library. Elsewhere the platform's normal one is used.
#if defined(_WIN32)
#define IMG_FUNC __cdecl
#else // _WIN32
#define IMG_FUNC
#endif // _WIN32

// An image, as returned by IMG_OpenA, IMG_OpenW or IMG_OpenMemory. Its contents
// are private to the library.
typedef struct IMG IMG;

// The memory functions that can be given to IMG_SetAllocator.
typedef void* (IMG_FUNC* IMG_MALLOC_PROC)(size_t nSize);
typedef void (IMG_FUNC* IMG_FREE_PROC)(void* pMemory);

// The seeking parameters for the seek function.
typedef enum IMGSEEK {
	IMG_SEEK_SET,
	IMG_SEEK_CUR,
	IMG_SEEK_END,
} IMGSEEK;

// The IMGORIENT enumeration describes where the upper-left pixel is located in
// the file.
typedef enum IMGORIENT {
	IMGORIENT_BOTTOMLEFT,
	IMGORIENT_BOTTOMRIGHT,
	IMGORIENT_TOPLEFT,
	IMGORIENT_TOPRIGHT,
} IMGORIENT;

// The IMGFMT enumeration describes the image's pixel format. The channels are
// named from the highest bits of a little endian value to the lowest, so for
// example IMGFMT_R8G8B8 is stored as the bytes blue, green, red.
typedef enum IMGFMT {
	IMGFMT_NONE,
	IMGFMT_PALETTE,
	IMGFMT_X1R5G5B5,
	IMGFMT_R5G6B5,
	IMGFMT_R8G8B8,
	IMGFMT_A8R8G8B8,
	IMGFMT_A8B8G8R8,
	IMGFMT_B8G8R8,
} IMGFMT;

// The IMGFILTER enumeration is used to determine how an image's pixels are
// filtered when calls to IMG_CopyBits involve shrinking and stretching.
typedef enum IMGFILTER {
	IMGFILTER_POINT,
	IMGFILTER_LINEAR,
} IMGFILTER;

// The IMG_RECT structure is used to describe the rectangular area that is being
// copied from on the source image.
typedef struct IMG_RECT {
	img_long left;
	img_long top;
	img_long right;
	img_long bottom;
} IMG_RECT;

// The IMG_DEST_RECT structure describes the destination image's format (size,
// pixel format, and area to be copied to) for the IMG_CopyBits function.
typedef struct IMG_DEST_RECT {
	img_dword nWidth;
	img_dword nHeight;
	img_dword nPitch;
	IMGFMT nFormat;
	IMGORIENT nOrient;
	IMG_RECT rcCopy;
	img_void* pImage;
} IMG_DEST_RECT;

// IMG_DESC is used when retrieving information about the image stored in an
// IMG.
typedef struct IMG_DESC {
	img_word Width;
	img_word Height;
	img_byte BitsPerPixel;
	IMGFMT Format;
	img_word NumPaletteEntries;
	img_byte PaletteBitDepth;
	IMGFMT PaletteFormat;
} IMG_DESC;

#endif // __IMG_LIB_TYPES_H__
