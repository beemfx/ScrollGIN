// (c) Beem Media. All rights reserved.

#ifndef __IMG_LIB_H__
#define __IMG_LIB_H__

#include "img_lib_types.h"

#ifdef __cplusplus
extern "C" {
#endif // __cplusplus

// Replaces malloc and free for the library. Pass NULL for both to go back to
// them. Returns IMG_FALSE, changing nothing, if only one function is given.
//
// Call this before opening any images, since memory must be freed by the
// allocator that provided it. Not thread safe.
//
// giflib and libjpeg have no allocator hooks, so their temporary memory still
// comes from malloc while an image is loading.
img_bool IMG_FUNC IMG_SetAllocator(IMG_MALLOC_PROC pMalloc, IMG_FREE_PROC pFree);

// Opens an image from the contents of an image file held in memory. The image
// keeps its own copy of everything it needs, so pData is not changed and may be
// freed or reused as soon as this returns.
//
// PNG, BMP, GIF and JPG are recognized by the signature at the start of the
// data; anything else is tried as a TGA. PNG, GIF and JPG are only available if
// the library was built with libpng, giflib and libjpeg. Only the first image of
// an animated GIF is loaded.
//
// Returns NULL if pData is null, nSize is zero, the format is not supported,
// the data is damaged or truncated, or there is not enough memory. Otherwise the
// returned image must be freed with IMG_Delete.
IMG* IMG_FUNC IMG_OpenMemory(img_void* pData, img_dword nSize);

// Opens an image file, as IMG_OpenMemory does. The whole file is read into
// temporary memory and closed before this returns, so the file is not held open.
//
// Returns NULL if the file can't be read, is empty, or is too large for
// ftell (2 GB or more on Windows), or for any reason IMG_OpenMemory would.
// Otherwise the returned image must be freed with IMG_Delete.
IMG* IMG_FUNC IMG_OpenA(const img_char* szFilename);

// IMG_OpenA with a wide character file name. Only available when building with
// the Microsoft runtime.
#if defined(_MSC_VER)
IMG* IMG_FUNC IMG_OpenW(const img_wchar* szFilename);
#endif

// Frees an image. The handle must not be used afterwards. Returns IMG_FALSE if
// lpImage is null.
img_bool IMG_FUNC IMG_Delete(IMG* lpImage);

// Describes an image as it is stored, which may differ from how it was stored in
// its file. Returns IMG_FALSE if either argument is null.
//
// Format is IMGFMT_PALETTE for images with a palette, in which case each pixel
// is an 8 bit index, and PaletteFormat and PaletteBitDepth describe the palette.
// NumPaletteEntries may be more than the number of colors in the file. Images
// without a palette have no palette entries.
img_bool IMG_FUNC IMG_GetDesc(IMG* lpImage, IMG_DESC* lpDescript);

// Copies an image into a buffer you provide, converting it to another pixel
// format and stretching or shrinking it to fit.
//
// Set these members of pDest:
//   nWidth, nHeight: The size of the whole destination image. The source
//     rectangle is scaled to this size.
//   nPitch: Bytes from one row to the next. Zero means rows are packed, and the
//     value used is written back.
//   nFormat: The pixel format to convert to.
//   nOrient: Which corner of the image is at the start of the buffer.
//   rcCopy: The part of the destination to write, measured from the top left.
//     Nothing is written if it is left as zeros. It is clipped to the
//     destination, and the clipped rectangle is written back.
//   pImage: The buffer, at least nPitch*nHeight bytes.
//
// rcSrc is the part of the image to copy, measured from the top left, whatever
// order the rows are stored in. NULL copies the whole image.
//
// IMGFILTER_LINEAR averages pixels when shrinking to half size or less.
// Otherwise, and when stretching, the nearest pixel is used.
//
// nExtra is the alpha value given to colors which have none of their own.
//
// IMGFMT_PALETTE copies palette indices without filtering, and is only allowed
// for images with a palette; get the colors with IMG_GetPalette.
//
// Returns IMG_FALSE if lpImage, pDest or pDest->pImage is null, or the format or
// orientation is not valid.
img_bool IMG_FUNC IMG_CopyBits(IMG* lpImage,
	IMG_DEST_RECT* pDest,
	IMGFILTER Filter,
	IMG_RECT* rcSrc,
	img_byte nExtra);

// Copies the palette of an image into lpDataOut, which must have room for
// NumPaletteEntries*PaletteBitDepth/8 bytes, as given by IMG_GetDesc. The
// entries are in PaletteFormat. Returns IMG_FALSE if the image has no palette or
// either argument is null.
img_bool IMG_FUNC IMG_GetPalette(IMG* lpImage, img_void* lpDataOut);

#ifdef __cplusplus
}
#endif // __cplusplus

#endif // __IMG_LIB_H__
