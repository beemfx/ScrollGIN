/* img_gif.c - The functions for loading a GIF into an HIMG.  This uses
	giflib.  Only the first image of an animation is loaded. */
#include "img_private.h"
#include "img_config.h"

#if IMG_HAS_GIF

#include <stdlib.h>
#include <string.h>
#include <gif_lib.h>

/* What giflib needs to read through the img_lib callbacks. */
typedef struct _gif_source{
	img_void* stream;
	IMG_CALLBACKS* lpCB;
}gif_source;

static int gif_read(GifFileType* pGifFile, GifByteType* pBuffer, int nSize)
{
	gif_source* pSource=(gif_source*)pGifFile->UserData;
	return (int)pSource->lpCB->read(pBuffer, 1, (img_uint)nSize, pSource->stream);
}

static HIMG gif_to_image(const GifFileType* pGifFile)
{
	IMAGE_S* pImage=IMG_NULL;
	const SavedImage* pFrame=IMG_NULL;
	const ColorMapObject* pCM=IMG_NULL;

	if(pGifFile->ImageCount<1)
		return IMG_NULL;

	pFrame=&pGifFile->SavedImages[0];
	pCM=pFrame->ImageDesc.ColorMap?pFrame->ImageDesc.ColorMap:pGifFile->SColorMap;
	if(!pCM)
		return IMG_NULL;

	pImage=(IMAGE_S*)img_malloc(sizeof(IMAGE_S));
	if(!pImage)
		return IMG_NULL;

	memset(pImage, 0, sizeof(IMAGE_S));
	pImage->nWidth=(img_word)pFrame->ImageDesc.Width;
	pImage->nHeight=(img_word)pFrame->ImageDesc.Height;
	pImage->nBitDepth=8;
	pImage->nDataFmt=IMGFMT_PALETTE;
	pImage->nOrient=IMGORIENT_TOPLEFT;
	pImage->nPaletteBitDepth=24;
	pImage->nPaletteFmt=IMGFMT_B8G8R8;
	pImage->nPaletteEntries=(img_word)pCM->ColorCount;
	pImage->nPaletteSize=pImage->nPaletteEntries*pImage->nPaletteBitDepth/8;
	pImage->nDataSize=pImage->nWidth*pImage->nHeight*pImage->nBitDepth/8;
	pImage->pImage=img_malloc(pImage->nDataSize);
	pImage->pPalette=img_malloc(pImage->nPaletteSize);

	if(!pImage->pImage || !pImage->pPalette)
	{
		IMG_Delete(pImage);
		return IMG_NULL;
	}

	memcpy(pImage->pPalette, pCM->Colors, pImage->nPaletteSize);
	//giflib has already de-interlaced the image.
	memcpy(pImage->pImage, pFrame->RasterBits, pImage->nDataSize);
	return pImage;
}

HIMG IMG_LoadGIFCallbacks(img_void* stream, IMG_CALLBACKS* lpCB)
{
	gif_source source;
	GifFileType* pGifFile=IMG_NULL;
	HIMG hImage=IMG_NULL;
	int nError=0;

	source.stream=stream;
	source.lpCB=lpCB;

	//Seek to the beginning of the file.
	lpCB->seek(stream, 0, IMG_SEEK_SET);
	pGifFile=DGifOpen(&source, gif_read, &nError);
	if(!pGifFile)
		return IMG_NULL;

	if(DGifSlurp(pGifFile)==GIF_OK)
		hImage=gif_to_image(pGifFile);

	DGifCloseFile(pGifFile, &nError);
	return hImage;
}

#endif /* IMG_HAS_GIF */
