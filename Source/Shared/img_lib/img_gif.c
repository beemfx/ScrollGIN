// (c) Beem Media. All rights reserved.

#include "img_private.h"
#include "img_config.h"

#if IMG_HAS_GIF

#include <gif_lib.h>
#include <stdlib.h>
#include <string.h>

// What giflib needs to read through the img_lib callbacks.
typedef struct gif_source{
	img_void* stream;
	IMG_CALLBACKS* lpCB;
}gif_source;

static int gif_read(GifFileType* pGifFile, GifByteType* pBuffer, int nSize)
{
	gif_source* pSource=(gif_source*)pGifFile->UserData;
	return (int)pSource->lpCB->read(pBuffer, 1, (img_uint)nSize, pSource->stream);
}

static IMG* gif_to_image(const GifFileType* pGifFile)
{
	IMG* pImage=NULL;
	const SavedImage* pFrame=NULL;
	const ColorMapObject* pCM=NULL;

	if(pGifFile->ImageCount<1)
		return NULL;

	pFrame=&pGifFile->SavedImages[0];
	pCM=pFrame->ImageDesc.ColorMap?pFrame->ImageDesc.ColorMap:pGifFile->SColorMap;
	if(!pCM)
		return NULL;

	pImage=(IMG*)img_malloc(sizeof(IMG));
	if(!pImage)
		return NULL;

	memset(pImage, 0, sizeof(IMG));
	pImage->nWidth=(img_word)pFrame->ImageDesc.Width;
	pImage->nHeight=(img_word)pFrame->ImageDesc.Height;
	pImage->nBitDepth=8;
	pImage->nDataFmt=IMGFMT_PALETTE;
	pImage->nOrient=IMGORIENT_TOPLEFT;
	pImage->nPaletteBitDepth=24;
	pImage->nPaletteFmt=IMGFMT_B8G8R8;
	// A pixel can have a value past the end of the color map, so there is an
	// entry for every value. Those the file doesn't supply are black.
	pImage->nPaletteEntries=256;
	pImage->nPaletteSize=256*sizeof(GifColorType);
	// giflib rejects images with more than INT_MAX pixels.
	pImage->nDataSize=(img_dword)pImage->nWidth*pImage->nHeight;
	pImage->pImage=img_malloc(pImage->nDataSize);
	pImage->pPalette=img_malloc(pImage->nPaletteSize);

	if(!pImage->pImage || !pImage->pPalette)
	{
		IMG_Delete(pImage);
		return NULL;
	}

	memset(pImage->pPalette, 0, pImage->nPaletteSize);
	memcpy(pImage->pPalette, pCM->Colors,
		(pCM->ColorCount<256?pCM->ColorCount:256)*sizeof(GifColorType));
	// giflib has already de-interlaced the image.
	memcpy(pImage->pImage, pFrame->RasterBits, pImage->nDataSize);
	return pImage;
}

IMG* IMG_LoadGIFCallbacks(img_void* stream, IMG_CALLBACKS* lpCB)
{
	gif_source source;
	GifFileType* pGifFile=NULL;
	IMG* lpImage=NULL;
	int nError=0;

	// Only the first image of an animation is loaded.
	source.stream=stream;
	source.lpCB=lpCB;

	// Seek to the beginning of the file.
	lpCB->seek(stream, 0, IMG_SEEK_SET);
	pGifFile=DGifOpen(&source, gif_read, &nError);
	if(!pGifFile)
		return NULL;

	if(DGifSlurp(pGifFile)==GIF_OK)
		lpImage=gif_to_image(pGifFile);

	DGifCloseFile(pGifFile, &nError);
	return lpImage;
}

#endif // IMG_HAS_GIF
